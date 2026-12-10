#include <Pch.hpp>
#include <LoggerNames.hpp>

#include <VelyraAppFramework/LayoutEngine/LayoutEngine.hpp>
#include "LayoutNode.hpp"
#include "LayoutDocking.hpp"

#include <imgui_internal.h>

#include <ranges>

namespace Velyra::App {

    // A node can never be resized smaller than this ratio of its parent
    constexpr float MIN_RATIO = 0.05f;

    inline NodeID hashCombine(const NodeID seed, const NodeID value) {
        return seed ^ (value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
    }

    /**
     * @brief Named nodes are identified by their name, unnamed splits by their index within the parent. Together with
     *        the ID of the parent, this gives every node an ID that is stable between frames.
     */
    inline NodeID generateNodeID(const NodeID parentID, const NodeID nameHash, const Size index) {
        return hashCombine(parentID, nameHash != 0 ? nameHash : index);
    }

    /**
     * @brief Copies everything needed after calculation from the description into the node
     */
    inline void initNode(LayoutNode& node, const Node& desc) {
        node.desc = &desc;
        node.type = desc.type;
        const std::string& name = desc.type == NodeType::Panel
            ? static_cast<const PanelNode&>(desc).desc.name
            : static_cast<const Split&>(desc).desc.name;
        node.nameHash = name.empty() ? 0 : hashName(name);
        node.descRatio = desc.type == NodeType::Panel
            ? static_cast<const PanelNode&>(desc).desc.sizeRatio
            : static_cast<const Split&>(desc).desc.sizeRatio;
    }

    inline bool PIXEL_EQUAL(const ImVec2& a, const ImVec2& b) {
        constexpr float epsilon = 1.0f; // 1 pixel tolerance
        return (std::abs(a.x - b.x) < epsilon) && (std::abs(a.y - b.y) < epsilon);
    }

    LayoutEngine::LayoutEngine():
    m_Logger(Utils::getLogger(VL_APP_LAYOUT_LOGGER)){

    }

    LayoutEngine::~LayoutEngine() = default;

    void LayoutEngine::draw(const Node& root, const float xPos, const float yPos, const float width, const float height) {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        m_Mode = DrawMode::Fixed;
        m_OriginX = viewport->WorkPos.x;
        m_OriginY = viewport->WorkPos.y;
        beginDraw();
        calculate(root, xPos, yPos, width, height);
        drawNodes();
        endDraw(false);
    }

    void LayoutEngine::draw(const Node& root) {
        // The framebuffer is in physical pixels (larger on HiDPI) and includes the menu bar, so use ImGui's work area.
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        draw(root, 0.0f, 0.0f, viewport->WorkSize.x, viewport->WorkSize.y);
    }

    void LayoutEngine::drawDocked(const Node& root, const U32 dockSpaceID) {
        VL_PRECONDITION(dockSpaceID != 0, "Drawing docked requires a dockspace")

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        beginDraw();
        drawDockedIn(root, dockSpaceID, viewport->WorkSize.x, viewport->WorkSize.y, 0);
        endDraw(false);
    }

    void LayoutEngine::drawDockedIn(const Node& root, const U32 dockSpaceID, const float width, const float height, const U32 windowClassID) {
        m_Mode = DrawMode::Docked;
        m_WindowClassID = windowClassID;
        calculate(root, 0.0f, 0.0f, width, height);

        const bool reset = m_ResetDockSpace;
        if (reset) {
            m_ResetDockSpace = false;
            ImGui::DockBuilderRemoveNode(dockSpaceID);
            ImGui::DockBuilderAddNode(dockSpaceID, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockSpaceID, ImVec2(width, height));
        }
        std::vector<U64> focusStamps(m_Nodes.size(), 0);
        for (Size i = 0; i < m_Nodes.size(); i++) {
            if (const auto it = m_PanelStates.find(m_Nodes[i].id); it != m_PanelStates.end()) {
                focusStamps[i] = it->second.focusStamp;
            }
        }
        dockNewPanels(m_Nodes, dockSpaceID, reset, focusStamps);

        for (Size i = 0; i < m_Nodes.size(); i++) {
            if (m_Nodes[i].type == NodeType::Panel) {
                drawDockedPanel(i);
            }
        }
    }

    void LayoutEngine::drawInChild(const Node& root) {
        m_Mode = DrawMode::Child;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 available = ImGui::GetContentRegionAvail();
        m_OriginX = origin.x;
        m_OriginY = origin.y;
        beginDraw();
        calculate(root, 0.0f, 0.0f, std::max(available.x, 1.0f), std::max(available.y, 1.0f));
        drawNodes();
        endDraw(true);
    }

    void LayoutEngine::calculate(const Node& root, const float xPos, const float yPos, const float width, const float height) {
        m_Nodes.clear();

        LayoutNode& rootNode = m_Nodes.emplace_back();
        initNode(rootNode, root);
        rootNode.id = generateNodeID(0, rootNode.nameHash, 0);
        rootNode.ratio = 1.0f;
        rootNode.position = ImVec2(std::round(xPos), std::round(yPos));
        rootNode.size = ImVec2(std::round(width), std::round(height));

        calculateChildren(0);
        checkDuplicatePanels();
    }

    void LayoutEngine::resizePanel(const std::string_view panelName, const float deltaWidth, const float deltaHeight, const ResizeDirection direction) {
        const NodeID nameHash = hashName(panelName);
        for (Size i = 0; i < m_Nodes.size(); i++) {
            if (m_Nodes[i].type != NodeType::Panel || m_Nodes[i].nameHash != nameHash) {
                continue;
            }
            if (std::fabs(deltaWidth) > 1e-4f && (hasFlag(direction, Left) || hasFlag(direction, Right))) {
                resizeNode(i, deltaWidth, true, hasFlag(direction, Left));
            }
            if (std::fabs(deltaHeight) > 1e-4f && (hasFlag(direction, Top) || hasFlag(direction, Bottom))) {
                resizeNode(i, deltaHeight, false, hasFlag(direction, Top));
            }
            return;
        }
        SPDLOG_LOGGER_ERROR(m_Logger, "Cannot resize panel '{}', it is not part of the current layout", panelName);
    }

    void LayoutEngine::resetResizes() {
        m_NodeStates.clear();
        m_ResetDockSpace = true;
        for (const auto& engine: m_NestedEngines | std::views::values) {
            engine->resetResizes();
        }
    }

    void LayoutEngine::focusPanel(const std::string_view panelName) {
        m_FocusRequest = hashName(panelName);
        m_FocusRequestFrames = 5;
    }

    void LayoutEngine::beginDraw() {
        m_FocusConsumed = false;
    }

    void LayoutEngine::endDraw(const bool nested) {
        removeUnusedEngines();
        if (nested || m_FocusConsumed || --m_FocusRequestFrames <= 0) {
            m_FocusRequest = 0;
        }
    }

    void LayoutEngine::drawNestedFocus(LayoutEngine& engine) {
        if (engine.m_FocusConsumed) {
            m_FocusConsumed = true;
            m_FocusRequest = 0;
        }
    }

    void LayoutEngine::calculateChildren(const Size nodeIndex) {
        if (m_Nodes[nodeIndex].type == NodeType::Panel) {
            return;
        }
        // Careful, m_Nodes can reallocate while adding children, so only access nodes by index from here on
        const Split& split = m_Nodes[nodeIndex].getSplit();
        const NodeID parentID = m_Nodes[nodeIndex].id;
        const Size firstChild = m_Nodes.size();

        for (Size i = 0; i < split.children.size(); i++) {
            // Null children are skipped, this allows to conditionally leave out nodes in the description
            if (split.children[i] == nullptr) {
                continue;
            }
            LayoutNode& child = m_Nodes.emplace_back();
            initNode(child, *split.children[i]);
            child.id = generateNodeID(parentID, child.nameHash, i);
            child.parent = nodeIndex;
            child.ratio = child.descRatio;
            child.visible = m_Nodes[nodeIndex].visible;

            // Use the ratio the user resized to, unless the description itself changed since then
            const auto stateIt = m_NodeStates.find(child.id);
            if (stateIt != m_NodeStates.end() && stateIt->second.descRatio == child.ratio) {
                child.ratio = stateIt->second.ratio;
            }
        }
        m_Nodes[nodeIndex].firstChild = firstChild;
        m_Nodes[nodeIndex].childCount = m_Nodes.size() - firstChild;

        if (m_Nodes[nodeIndex].type == NodeType::TabGroup) {
            calculateTabGroup(nodeIndex);
        }
        else {
            distributeRatios(firstChild, m_Nodes[nodeIndex].childCount);
            calculateChildRects(nodeIndex);
        }

        for (Size i = firstChild; i < firstChild + m_Nodes[nodeIndex].childCount; i++) {
            calculateChildren(i);
        }
    }

    void LayoutEngine::calculateTabGroup(const Size nodeIndex) {
        const LayoutNode& group = m_Nodes[nodeIndex];
        const Size first = group.firstChild;
        const Size count = group.childCount;
        TabGroupState& state = m_TabGroupStates[group.id];

        // Select a requested tab, else the newest tab (like ImGui does when docked), else keep the selection. When the
        // selected tab was removed, its neighbour is selected.
        NodeID requested = 0;
        NodeID newest = 0;
        bool selectedFound = false;
        for (Size i = first; i < first + count; i++) {
            const NodeID id = m_Nodes[i].id;
            if (m_Nodes[i].type == NodeType::Panel && isFocusRequested(i)) {
                requested = id;
            }
            if (std::ranges::find(state.members, id) == state.members.end()) {
                newest = id;
            }
            selectedFound |= id == state.selected;
        }
        const auto select = [&state](const NodeID id) {
            state.selectPending = state.selectPending || id != state.selected;
            state.selected = id;
        };
        if (requested != 0) {
            select(requested);
        }
        else if (newest != 0 && !state.members.empty()) {
            select(newest);
        }
        else if (!selectedFound && count > 0) {
            select(m_Nodes[first + std::min(state.selectedIndex, count - 1)].id);
        }

        state.members.clear();
        const float tabBar = m_Mode == DrawMode::Docked ? 0.0f : tabBarHeight();
        for (Size i = first; i < first + count; i++) {
            LayoutNode& child = m_Nodes[i];
            state.members.push_back(child.id);
            if (child.id == state.selected) {
                state.selectedIndex = i - first;
            }
            child.ratio = 1.0f;
            child.position = ImVec2(group.position.x, group.position.y + tabBar);
            child.size = ImVec2(group.size.x, std::max(group.size.y - tabBar, 0.0f));
            // Docked, ImGui shows and hides the tabs
            child.visible = group.visible && (m_Mode == DrawMode::Docked || child.id == state.selected);

            if (m_Mode == DrawMode::Docked && child.type != NodeType::Panel && m_ReportedTabGroups.insert(group.id).second) {
                SPDLOG_LOGGER_ERROR(m_Logger, "Tab group '{}' has a child that is not a panel, docked tab groups only support panels", group.getSplit().desc.name);
            }
        }
    }

    void LayoutEngine::checkDuplicatePanels() {
        m_PanelNameHashes.clear();
        for (const auto& node : m_Nodes) {
            if (node.type == NodeType::Panel) {
                m_PanelNameHashes.push_back(node.nameHash);
            }
        }
        std::sort(m_PanelNameHashes.begin(), m_PanelNameHashes.end());
        for (Size i = 1; i < m_PanelNameHashes.size(); i++) {
            const NodeID nameHash = m_PanelNameHashes[i];
            if (nameHash != m_PanelNameHashes[i - 1] || !m_ReportedDuplicates.insert(nameHash).second) {
                continue;
            }
            // The description is still valid here, look up the name for the error message
            for (const auto& node : m_Nodes) {
                if (node.type == NodeType::Panel && node.nameHash == nameHash) {
                    SPDLOG_LOGGER_ERROR(m_Logger, "Multiple panels are named '{}', panel names must be unique within a layout", node.getPanel().name);
                    break;
                }
            }
        }
    }

    void LayoutEngine::distributeRatios(const Size firstChild, const Size childCount) {
        if (childCount == 0) {
            return;
        }
        // First, determine how much ratio is known and how many children have an unknown ratio
        float knownRatio = 0.0f;
        Size unknownCount = 0;
        for (Size i = firstChild; i < firstChild + childCount; i++) {
            if (m_Nodes[i].ratio > 0.0f) {
                knownRatio += m_Nodes[i].ratio;
            }
            else {
                unknownCount++;
            }
        }

        // Then distribute the remaining ratio among the unknown children. If nothing remains, the unknown children get
        // the average size of the known ones.
        if (unknownCount > 0) {
            const float remainingRatio = 1.0f - knownRatio;
            const float unknownRatio = remainingRatio > MIN_RATIO
                ? remainingRatio / static_cast<float>(unknownCount)
                : knownRatio / static_cast<float>(childCount - unknownCount);
            for (Size i = firstChild; i < firstChild + childCount; i++) {
                if (m_Nodes[i].ratio <= 0.0f) {
                    m_Nodes[i].ratio = unknownRatio;
                }
            }
        }

        // Finally, normalize so all siblings fill the parent exactly, even when nodes were added or removed
        float totalRatio = 0.0f;
        for (Size i = firstChild; i < firstChild + childCount; i++) {
            totalRatio += m_Nodes[i].ratio;
        }
        for (Size i = firstChild; i < firstChild + childCount; i++) {
            m_Nodes[i].ratio /= totalRatio;
        }
    }

    void LayoutEngine::calculateChildRects(const Size nodeIndex) {
        const LayoutNode& node = m_Nodes[nodeIndex];
        const bool horizontal = node.type == NodeType::HorizontalSplit;
        const float start = horizontal ? node.position.x : node.position.y;
        const float length = horizontal ? node.size.x : node.size.y;

        // Round the edges instead of the sizes, so the children never overlap or leave a gap
        float cumulativeRatio = 0.0f;
        float childStart = start;
        for (Size i = node.firstChild; i < node.firstChild + node.childCount; i++) {
            cumulativeRatio += m_Nodes[i].ratio;
            const bool isLast = (i == node.firstChild + node.childCount - 1);
            const float childEnd = isLast ? start + length : std::round(start + cumulativeRatio * length);

            if (horizontal) {
                m_Nodes[i].position = ImVec2(childStart, node.position.y);
                m_Nodes[i].size = ImVec2(childEnd - childStart, node.size.y);
            }
            else {
                m_Nodes[i].position = ImVec2(node.position.x, childStart);
                m_Nodes[i].size = ImVec2(node.size.x, childEnd - childStart);
            }
            childStart = childEnd;
        }
    }

    void LayoutEngine::drawNodes() {
        for (Size i = 0; i < m_Nodes.size(); i++) {
            const LayoutNode& node = m_Nodes[i];
            if (!node.visible) {
                if (node.type == NodeType::Panel) {
                    updateFocus(i, false);
                }
                continue;
            }
            if (node.type == NodeType::TabGroup) {
                drawTabBar(i);
            }
            else if (node.type == NodeType::Panel) {
                if (m_Mode == DrawMode::Child) {
                    drawChildPanel(i);
                }
                else {
                    drawPanel(i);
                }
            }
        }
    }

    void LayoutEngine::drawPanel(const Size nodeIndex) {
        const LayoutNode& node = m_Nodes[nodeIndex];
        const Panel& panel = node.getPanel();
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::SetNextWindowPos(ImVec2(node.position.x + m_OriginX, node.position.y + m_OriginY), ImGuiCond_Always);
        ImGui::SetNextWindowSize(node.size, ImGuiCond_Always);
        if (isFocusRequested(nodeIndex)) {
            ImGui::SetNextWindowFocus();
            m_FocusConsumed = true;
        }
        ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking;
        if (!panel.resizable) {
            windowFlags |= ImGuiWindowFlags_NoResize;
        }
        if (!panel.collapsible) {
            windowFlags |= ImGuiWindowFlags_NoCollapse;
        }
        if (panel.content != nullptr) {
            windowFlags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        }
        ImGui::Begin(panel.name.c_str(), nullptr, windowFlags);
        const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
        drawContent(nodeIndex);

        // Convert ImGui's absolute window position back into our local layout space, so that comparisons are done in
        // the same coordinate system.
        const ImVec2 newSize = ImGui::GetWindowSize();
        const ImVec2 newPos = ImGui::GetWindowPos();
        const ImVec2 localNewPos = ImVec2(newPos.x - m_OriginX, newPos.y - m_OriginY);
        ImGui::End();
        updateFocus(nodeIndex, focused);

        // Only handle actual resizes
        if (PIXEL_EQUAL(node.size, newSize) && PIXEL_EQUAL(node.position, localNewPos)) {
            return;
        }
        // If the size changed and the position as well, the left/top border was dragged, otherwise the right/bottom one
        const auto deltaSize = ImVec2(newSize.x - node.size.x, newSize.y - node.size.y);
        const auto deltaPos = ImVec2(localNewPos.x - node.position.x, localNewPos.y - node.position.y);
        if (std::fabs(deltaSize.x) > 1e-4f) {
            resizeNode(nodeIndex, deltaSize.x, true, std::fabs(deltaPos.x) > 1e-4f);
        }
        if (std::fabs(deltaSize.y) > 1e-4f) {
            resizeNode(nodeIndex, deltaSize.y, false, std::fabs(deltaPos.y) > 1e-4f);
        }
    }

    void LayoutEngine::drawChildPanel(const Size nodeIndex) {
        // Child windows get their size from the layout every frame, which ImGui does not combine with resizing by the
        // user, so a layout inside a panel follows the ratios of its description.
        const LayoutNode& node = m_Nodes[nodeIndex];
        const Panel& panel = node.getPanel();

        ImGui::SetCursorScreenPos(ImVec2(node.position.x + m_OriginX, node.position.y + m_OriginY));
        if (isFocusRequested(nodeIndex)) {
            ImGui::SetNextWindowFocus();
            m_FocusConsumed = true;
        }
        const ImGuiWindowFlags windowFlags = panel.content != nullptr ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None;
        ImGui::BeginChild(panel.name.c_str(), node.size, ImGuiChildFlags_Borders, windowFlags);
        const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
        drawContent(nodeIndex);
        ImGui::EndChild();
        updateFocus(nodeIndex, focused);
    }

    void LayoutEngine::drawTabBar(const Size nodeIndex) {
        const LayoutNode& group = m_Nodes[nodeIndex];
        const std::string barName = "##TabBar" + std::to_string(group.id);
        if (m_Mode == DrawMode::Fixed) {
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowViewport(viewport->ID);
            ImGui::SetNextWindowPos(ImVec2(group.position.x + m_OriginX, group.position.y + m_OriginY), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(group.size.x, tabBarHeight()), ImGuiCond_Always);
            constexpr ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus;
            ImGui::Begin(barName.c_str(), nullptr, windowFlags);
        }
        else {
            ImGui::SetCursorScreenPos(ImVec2(group.position.x + m_OriginX, group.position.y + m_OriginY));
            ImGui::PushID(barName.c_str());
        }

        TabGroupState& state = m_TabGroupStates[group.id];
        if (ImGui::BeginTabBar("##Tabs")) {
            for (Size i = group.firstChild; i < group.firstChild + group.childCount; i++) {
                const LayoutNode& child = m_Nodes[i];
                const Panel* panel = child.type == NodeType::Panel ? &child.getPanel() : nullptr;
                std::string label = panel != nullptr ? panel->name : child.getSplit().desc.name;
                if (label.empty()) {
                    label = "Tab###" + std::to_string(child.id);
                }
                ImGuiTabItemFlags flags = panel != nullptr && panel->unsaved ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
                if (state.selectPending && child.id == state.selected) {
                    flags |= ImGuiTabItemFlags_SetSelected;
                }
                bool open = true;
                const bool closable = panel != nullptr && panel->onClose;
                if (ImGui::BeginTabItem(label.c_str(), closable ? &open : nullptr, flags)) {
                    if (child.id == state.selected) {
                        state.selectPending = false;
                    }
                    else if (!state.selectPending) {
                        // The user selected another tab, it is shown from the next frame on
                        state.selected = child.id;
                        state.selectedIndex = i - group.firstChild;
                        if (child.type == NodeType::Panel) {
                            updateFocus(i, true);
                        }
                    }
                    ImGui::EndTabItem();
                }
                if (!open) {
                    panel->onClose();
                }
            }
            ImGui::EndTabBar();
        }

        if (m_Mode == DrawMode::Fixed) {
            ImGui::End();
        }
        else {
            ImGui::PopID();
        }
    }

    void LayoutEngine::drawDockedPanel(const Size nodeIndex) {
        // The size and position belong to the dock node, resizable is up to the user
        const LayoutNode& node = m_Nodes[nodeIndex];
        const Panel& panel = node.getPanel();
        const bool tabMember = isTabMember(nodeIndex);
        if (m_WindowClassID != 0 || tabMember) {
            ImGuiWindowClass windowClass;
            windowClass.ClassId = m_WindowClassID;
            // Panels inside the content of a panel can only dock in that content, nothing else can dock there
            windowClass.DockingAllowUnclassed = m_WindowClassID == 0;
            // Tabs always live in a dock node, also when floating, so new tabs can be docked next to them
            windowClass.DockingAlwaysTabBar = tabMember;
            ImGui::SetNextWindowClass(&windowClass);
        }
        if (isFocusRequested(nodeIndex)) {
            ImGui::SetNextWindowFocus();
        }
        ImGuiWindowFlags windowFlags = panel.collapsible ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoCollapse;
        if (panel.unsaved) {
            windowFlags |= ImGuiWindowFlags_UnsavedDocument;
        }
        if (panel.content != nullptr) {
            windowFlags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        }
        bool open = true;
        ImGui::Begin(panel.name.c_str(), panel.onClose ? &open : nullptr, windowFlags);
        const ImGuiWindow* window = ImGui::GetCurrentWindow();
        const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_DockHierarchy);

        // A window that was just docked is hidden for a frame until it has the size of its dock node. Drawing the
        // content then would only show a few pixels wide panel to content that remembers its first size.
        bool visible = !window->Hidden && !window->SkipItems;
        if (visible && isFocusRequested(nodeIndex)) {
            m_FocusConsumed = true;
        }
        ImGuiID contentDockSpaceID = 0;
        ImVec2 contentSize;
        if (panel.content != nullptr) {
            // A window that was docked again (e.g. after a reset) keeps its old size for a frame. The content is only
            // built once the window has the size of its dock node, else its splits get the wrong sizes.
            // A window that will be docked on the next frame is not settled either.
            const bool settled = window->DockIsActive && window->DockNode != nullptr
                ? PIXEL_EQUAL(window->Size, window->DockNode->Size)
                : window->DockId == 0;
            visible = visible && settled;
            contentDockSpaceID = ImGui::GetID("##Content");
            ImGuiWindowClass contentClass;
            contentClass.ClassId = contentDockSpaceID;
            contentClass.DockingAllowUnclassed = false;
            contentSize = ImGui::GetContentRegionAvail();
            // A hidden tab keeps its dockspace alive, else the panels docked in it would float
            ImGui::DockSpace(contentDockSpaceID, ImVec2(0.0f, 0.0f), visible ? ImGuiDockNodeFlags_None : ImGuiDockNodeFlags_KeepAliveOnly, &contentClass);
        }
        else if (!window->Hidden) {
            panel.drawFunction();
        }
        ImGui::End();

        // ImGui does not dock windows that began before the host of the dockspace, so the content comes after it
        if (panel.content != nullptr && visible) {
            LayoutEngine& engine = nestedEngine(node.id);
            engine.m_FocusRequest = m_FocusRequest;
            engine.beginDraw();
            engine.drawDockedIn(*panel.content, contentDockSpaceID, contentSize.x, contentSize.y, contentDockSpaceID);
            engine.endDraw(true);
            drawNestedFocus(engine);
        }
        updateFocus(nodeIndex, focused);
        if (!open) {
            panel.onClose();
        }
    }

    void LayoutEngine::drawContent(const Size nodeIndex) {
        const Panel& panel = m_Nodes[nodeIndex].getPanel();
        if (panel.content == nullptr) {
            panel.drawFunction();
            return;
        }
        LayoutEngine& engine = nestedEngine(m_Nodes[nodeIndex].id);
        engine.m_FocusRequest = m_FocusRequest;
        engine.drawInChild(*panel.content);
        drawNestedFocus(engine);
    }

    LayoutEngine& LayoutEngine::nestedEngine(const NodeID nodeID) {
        UP<LayoutEngine>& engine = m_NestedEngines[nodeID];
        if (engine == nullptr) {
            engine = createUP<LayoutEngine>();
        }
        return *engine;
    }

    void LayoutEngine::removeUnusedEngines() {
        std::unordered_set<NodeID> panels;
        for (const LayoutNode& node: m_Nodes) {
            if (node.type == NodeType::Panel) {
                panels.insert(node.id);
            }
        }
        std::erase_if(m_NestedEngines, [&panels](const auto& entry) { return !panels.contains(entry.first); });
        std::erase_if(m_PanelStates, [&panels](const auto& entry) { return !panels.contains(entry.first); });
    }

    void LayoutEngine::updateFocus(const Size nodeIndex, const bool focused) {
        PanelState& state = m_PanelStates[m_Nodes[nodeIndex].id];
        if (focused && !state.focused) {
            state.focusStamp = ++m_FocusCounter;
            if (const Panel& panel = m_Nodes[nodeIndex].getPanel(); panel.onFocus) {
                panel.onFocus();
            }
        }
        state.focused = focused;
    }

    bool LayoutEngine::isFocusRequested(const Size nodeIndex) const {
        return m_FocusRequest != 0 && m_Nodes[nodeIndex].nameHash == m_FocusRequest;
    }

    bool LayoutEngine::isTabMember(const Size nodeIndex) const {
        const Size parent = m_Nodes[nodeIndex].parent;
        return parent != NO_PARENT && m_Nodes[parent].type == NodeType::TabGroup;
    }

    float LayoutEngine::tabBarHeight() const {
        if (ImGui::GetCurrentContext() == nullptr) {
            return 0.0f;
        }
        const ImGuiStyle& style = ImGui::GetStyle();
        return m_Mode == DrawMode::Child
            ? ImGui::GetFrameHeight() + style.ItemSpacing.y
            : ImGui::GetFrameHeight() + 2.0f * style.WindowPadding.y;
    }

    void LayoutEngine::resizeNode(const Size nodeIndex, const float deltaPixels, const bool horizontal, const bool towardsStart) {
        // Walk up the tree until we find a split along the resize axis that has a sibling on the dragged border
        const NodeType splitType = horizontal ? NodeType::HorizontalSplit : NodeType::VerticalSplit;
        Size childIndex = nodeIndex;
        Size parentIndex = m_Nodes[nodeIndex].parent;
        while (parentIndex != NO_PARENT) {
            const LayoutNode& parent = m_Nodes[parentIndex];
            const Size localIndex = childIndex - parent.firstChild;
            const bool hasNeighbor = towardsStart ? localIndex > 0 : localIndex + 1 < parent.childCount;

            if (parent.type == splitType && hasNeighbor) {
                const Size neighborIndex = towardsStart ? childIndex - 1 : childIndex + 1;
                const float parentLength = horizontal ? parent.size.x : parent.size.y;
                const float deltaRatio = deltaPixels / parentLength;
                const float newChildRatio = m_Nodes[childIndex].ratio + deltaRatio;
                const float newNeighborRatio = m_Nodes[neighborIndex].ratio - deltaRatio;
                if (newChildRatio < MIN_RATIO || newNeighborRatio < MIN_RATIO) {
                    return;
                }
                m_Nodes[childIndex].ratio = newChildRatio;
                m_Nodes[neighborIndex].ratio = newNeighborRatio;

                // Store the ratios of all siblings, so siblings with an unknown ratio do not move either
                for (Size i = parent.firstChild; i < parent.firstChild + parent.childCount; i++) {
                    m_NodeStates[m_Nodes[i].id] = NodeState{m_Nodes[i].ratio, m_Nodes[i].descRatio};
                }
                return;
            }
            childIndex = parentIndex;
            parentIndex = parent.parent;
        }
    }
}
