#pragma once

#include <VelyraAppFramework/LayoutEngine/LayoutDefinitions.hpp>

#include <string>
#include <vector>

namespace Velyra::App {

    enum class NodeType {
        Panel,
        HorizontalSplit, // Children are placed next to each other, from left to right
        VerticalSplit,   // Children are placed below each other, from top to bottom
        TabGroup         // Children are tabs that share the same place, only the selected one is visible
    };

    struct VL_API Node {
        const NodeType type;

        explicit Node(NodeType type_);

        virtual ~Node() = default;
    };

    void defaultDrawFunction();

    struct VL_API Panel{
        // Must be unique within the layout, it is used as the ImGui window name and to identify the panel between
        // frames. Like in ImGui, only the part after "###" identifies the panel, so the text before it may change.
        std::string name;
        DrawFunction drawFunction = defaultDrawFunction;
        bool resizable = true;
        bool collapsible = false;
        float sizeRatio = DONT_CARE; // Relative size ratio compared to other nodes in the same split

        // A layout tree drawn inside this panel instead of drawFunction. With a dockspace, the panel gets a dockspace
        // of its own: its panels can be rearranged inside it, but never leave it. Without a dockspace, the tree is
        // laid out inside the panel. The panels of the tree must have names that are unique within the whole layout.
        SP<Node> content = nullptr;
        // When set, the panel shows a close button (on its tab, or on its title bar) and this is called when the user
        // clicks it. The panel is not removed, it stays until it is left out of the layout tree.
        std::function<void()> onClose = nullptr;
        bool unsaved = false; // Shows a dot on the tab or title bar of the panel
        // Called in the frame the panel, or anything inside its content, gets the focus
        std::function<void()> onFocus = nullptr;
    };

    struct VL_API SplitDesc {
        std::string name{}; // Optional, if empty the index within the parent is used to identify the split between frames
        float sizeRatio = DONT_CARE; // Relative size ratio compared to other nodes in the same split
    };

    template<typename OBJECT>
    DrawFunction bindDraw(OBJECT* object, void(OBJECT::*memberFunction)()) {
        return [object, memberFunction]() {
            (object->*memberFunction)();
        };
    }

    struct VL_API PanelNode: public Node {
        const Panel desc;

        explicit PanelNode(const Panel& desc_);

        ~PanelNode() override = default;
    };

    struct VL_API Split: public Node {
        const SplitDesc desc;
        std::vector<SP<Node>> children;

        template<typename... NODES>
        explicit Split(const NodeType type_, const SplitDesc& desc_, NODES&&... nodes): Node(type_), desc(desc_) {
            children.reserve(sizeof...(NODES));
            (children.push_back(std::forward<NODES>(nodes)), ...);
        }

        ~Split() override = default;
    };

    template<typename T>
    concept LayoutNodeType = std::convertible_to<T, SP<Node>>;

    inline UP<Node> createPanel(const Panel& desc) {
        return createUP<PanelNode>(desc);
    }

    inline SP<Node> createLayout(SP<Node> root) {
        return root;
    }

    template<LayoutNodeType... NODES>
    UP<Node> horizontalSplit(const SplitDesc& desc, NODES&&... nodes) {
        return createUP<Split>(NodeType::HorizontalSplit, desc, std::forward<NODES>(nodes)...);
    }

    template<LayoutNodeType... NODES>
    UP<Node> horizontalSplit(NODES&&... nodes) {
        return horizontalSplit(SplitDesc{}, std::forward<NODES>(nodes)...);
    }

    template<LayoutNodeType... NODES>
    UP<Node> verticalSplit(const SplitDesc& desc, NODES&&... nodes) {
        return createUP<Split>(NodeType::VerticalSplit, desc, std::forward<NODES>(nodes)...);
    }

    template<LayoutNodeType... NODES>
    UP<Node> verticalSplit(NODES&&... nodes) {
        return verticalSplit(SplitDesc{}, std::forward<NODES>(nodes)...);
    }

    /**
     * @brief The children are tabs in one place. With a dockspace, they are docked as tabs in the same dock node and a
     *        child that needs a place is docked next to the child that had the focus most recently. Without a
     *        dockspace, a tab bar is drawn above the selected child. The sizeRatio of the children is not used. With a
     *        dockspace, the children must be panels.
     */
    template<LayoutNodeType... NODES>
    UP<Node> tabGroup(const SplitDesc& desc, NODES&&... nodes) {
        return createUP<Split>(NodeType::TabGroup, desc, std::forward<NODES>(nodes)...);
    }

    /**
     * @brief Tab group with a number of children only known at runtime
     */
    inline UP<Node> tabGroup(const SplitDesc& desc, std::vector<SP<Node>> nodes) {
        auto group = createUP<Split>(NodeType::TabGroup, desc);
        group->children = std::move(nodes);
        return group;
    }

}
