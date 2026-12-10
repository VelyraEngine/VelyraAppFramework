#pragma once

#include <VelyraAppFramework/LayoutEngine/LayoutDescription.hpp>
#include <VelyraUtils/Logging/LoggingFwd.hpp>

#include <VelyraUtils/DevUtils/PrivateMemberGetter.hpp>

#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Velyra::App {

    struct LayoutNode;

    /**
     * @brief Calculates and draws a layout tree. The tree is meant to be submitted every frame, so it can change freely
     *        between frames. The only state kept between frames are the ratios of nodes the user resized, the selected
     *        tab of tab groups and the focus order of panels, these are identified by the path of names from the root
     *        to the node (see NodeID). Panels with content get a layout engine of their own.
     */
    class VL_API LayoutEngine {
    public:
        LayoutEngine();

        ~LayoutEngine();

        /**
         * @brief Calculates the layout of the given tree for the given layout box and draws all its panels. Must be
         *        called between the ImGui begin and end of a frame.
         * @param root The root of the layout tree
         * @param xPos The x position of the layout box, relative to the work area of the main viewport
         * @param yPos The y position of the layout box, relative to the work area of the main viewport
         * @param width The width of the layout box
         * @param height The height of the layout box
         */
        void draw(const Node& root, float xPos, float yPos, float width, float height);

        /**
         * @brief Draws the given layout tree in the work area of the main viewport (the window minus the main menu
         *        bar). Must be called between the ImGui begin and end of a frame.
         */
        void draw(const Node& root);

        /**
         * @brief Draws the panels of the given layout tree as dockable windows in the given dockspace. The tree only
         *        decides the place of a panel the first time it appears, after that the user decides. Panels that
         *        disappear from the tree keep their place, so they come back where they were. Must be called between
         *        the ImGui begin and end of a frame, after the dockspace was submitted.
         * @param root The root of the layout tree
         * @param dockSpaceID The ID returned by ImGui::DockSpace() or ImGui::DockSpaceOverViewport()
         */
        void drawDocked(const Node& root, U32 dockSpaceID);

        /**
         * @brief Only calculates the position and size of every node of the given tree, without drawing. This is done
         *        by draw() as well. The tree does not need to outlive this call.
         */
        void calculate(const Node& root, float xPos, float yPos, float width, float height);

        /**
         * @brief Resizes a panel of the last calculated layout, as if the user dragged one of its borders. Takes effect
         *        on the next calculate() or draw().
         * @param panelName The name of the panel to resize
         * @param deltaWidth The change in width in pixels
         * @param deltaHeight The change in height in pixels
         * @param direction The borders that were dragged, e.g. Left | Bottom
         */
        void resizePanel(std::string_view panelName, float deltaWidth, float deltaHeight, ResizeDirection direction);

        /**
         * @brief Forgets all resizes done by the user, so all nodes go back to the ratios of the layout description.
         *        When drawn docked, the dockspace is cleared and built again from the description on the next frame.
         *        The layouts inside panels with content are reset as well.
         */
        void resetResizes();

        /**
         * @brief Brings the panel with the given name to the front on the next draw: its tab is selected and it gets
         *        the focus, also when it is docked in another OS window. Panels inside the content of a panel can be
         *        focused as well, as long as that panel is visible. The request is kept until the panel was shown, for at
         *        most a few frames (a docked window is hidden on its first frame).
         */
        void focusPanel(std::string_view panelName);

    private:
        enum class DrawMode {
            Fixed,  // Every panel is a window at a fixed place in the main viewport
            Child,  // Every panel is a child window inside the current window
            Docked  // Every panel is a dockable window
        };

        struct NodeState {
            float ratio = DONT_CARE; // Ratio after the user resized the node
            float descRatio = DONT_CARE; // Ratio of the description at the time of resizing, if the description changes, the resize is discarded
        };

        struct PanelState {
            U64 focusStamp = 0; // Higher is focused more recently, 0 when never focused
            bool focused = false;
        };

        struct TabGroupState {
            NodeID selected = 0;
            Size selectedIndex = 0; // To select the neighbour when the selected tab is removed
            bool selectPending = false; // Selected by the engine, the ImGui tab bar did not follow yet
            std::vector<NodeID> members; // The children of the previous frame, to find the new ones
        };

        void calculateChildren(Size nodeIndex);

        void calculateTabGroup(Size nodeIndex);

        void checkDuplicatePanels();

        void distributeRatios(Size firstChild, Size childCount);

        void calculateChildRects(Size nodeIndex);

        void drawNodes();

        void drawPanel(Size nodeIndex);

        void drawChildPanel(Size nodeIndex);

        void drawTabBar(Size nodeIndex);

        void drawDockedIn(const Node& root, U32 dockSpaceID, float width, float height, U32 windowClassID);

        void drawDockedPanel(Size nodeIndex);

        /**
         * @brief Lays out the given tree in the remaining content region of the current window, as child windows
         */
        void drawInChild(const Node& root);

        void drawContent(Size nodeIndex);

        LayoutEngine& nestedEngine(NodeID nodeID);

        void removeUnusedEngines();

        void updateFocus(Size nodeIndex, bool focused);

        bool isFocusRequested(Size nodeIndex) const;

        void beginDraw();

        /**
         * @param nested True for the engine of a panel's content, its parent passes the request again every frame
         */
        void endDraw(bool nested);

        void drawNestedFocus(LayoutEngine& engine);

        bool isTabMember(Size nodeIndex) const;

        float tabBarHeight() const;

        void resizeNode(Size nodeIndex, float deltaPixels, bool horizontal, bool towardsStart);

    private:
        Utils::LogPtr m_Logger;

        // Flattened tree of the last calculate() call, the children of a node are stored contiguously
        std::vector<LayoutNode> m_Nodes;
        std::unordered_map<NodeID, NodeState> m_NodeStates;
        std::unordered_map<NodeID, PanelState> m_PanelStates;
        std::unordered_map<NodeID, TabGroupState> m_TabGroupStates;

        // The engines of the panels with content, by the NodeID of the panel
        std::unordered_map<NodeID, UP<LayoutEngine>> m_NestedEngines;

        // Duplicate panel names are only reported once, not every frame
        std::vector<NodeID> m_PanelNameHashes;
        std::unordered_set<NodeID> m_ReportedDuplicates;
        std::unordered_set<NodeID> m_ReportedTabGroups;

        DrawMode m_Mode = DrawMode::Fixed;
        float m_OriginX = 0.0f; // Screen position of the layout box
        float m_OriginY = 0.0f;
        U32 m_WindowClassID = 0; // Docked inside a panel: only panels of this class may dock in its dockspace
        U64 m_FocusCounter = 0;
        NodeID m_FocusRequest = 0; // Name hash of the panel to focus, 0 if none
        int m_FocusRequestFrames = 0; // Frames left before the request is dropped
        bool m_FocusConsumed = false; // The requested panel was shown during the last draw

        bool m_ResetDockSpace = false;

        VL_GET_PRIVATE_MEMBER(LayoutEngine, m_Nodes)
        VL_GET_PRIVATE_MEMBER(LayoutEngine, m_NodeStates)
        VL_GET_PRIVATE_MEMBER(LayoutEngine, m_NestedEngines)
        VL_GET_PRIVATE_MEMBER(LayoutEngine, m_ReportedDuplicates)
        VL_GET_PRIVATE_MEMBER(LayoutEngine, m_ResetDockSpace)
    };

}
