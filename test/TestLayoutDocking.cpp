#include "TestPch.hpp"

#include <VelyraAppFramework/LayoutEngine/LayoutDescription.hpp>
#include <VelyraAppFramework/LayoutEngine/LayoutEngine.hpp>
#include <VelyraCore/ImGui/imgui_internal.h>

using namespace Velyra;
using namespace Velyra::App;

/**
 * @brief Runs ImGui frames without a window or renderer, so the dock layout ImGui calculates can be checked
 */
class TestLayoutDocking: public ::testing::Test {
protected:
    static constexpr float WIDTH = 1000.0f;
    static constexpr float HEIGHT = 800.0f;
    static constexpr float TOLERANCE = 12.0f; // Splitters and borders take a few pixels

    void SetUp() override {
        m_Context = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(WIDTH, HEIGHT);
        io.DeltaTime = 1.0f / 60.0f;
    }

    void TearDown() override {
        ImGui::DestroyContext(m_Context);
    }

    /**
     * @brief Draws the layout for a few frames, docking needs a frame or two before every window has its final rect
     */
    void draw(const SP<Node>& root, const int frames = 3) {
        for (int i = 0; i < frames; i++) {
            ImGui::NewFrame();
            const ImGuiID dockSpaceID = ImGui::DockSpaceOverViewport();
            engine.drawDocked(*root, dockSpaceID);
            ImGui::Render();
        }
    }

    static ImGuiWindow* window(const std::string& name) {
        ImGuiWindow* result = ImGui::FindWindowByName(name.c_str());
        if (result == nullptr) {
            throw std::runtime_error("Window '" + name + "' not found");
        }
        return result;
    }

    static ImRect rect(const std::string& name) {
        const ImGuiWindow* w = window(name);
        return {w->Pos, ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y)};
    }

    static bool isDocked(const std::string& name) {
        return window(name)->DockNode != nullptr && window(name)->DockIsActive;
    }

    static void expectSameRect(const ImRect& a, const ImRect& b) {
        EXPECT_NEAR(a.Min.x, b.Min.x, 1.0f);
        EXPECT_NEAR(a.Min.y, b.Min.y, 1.0f);
        EXPECT_NEAR(a.Max.x, b.Max.x, 1.0f);
        EXPECT_NEAR(a.Max.y, b.Max.y, 1.0f);
    }

    static SP<Node> panel(const std::string& name, const float ratio = DONT_CARE) {
        return createPanel({.name = name, .sizeRatio = ratio});
    }

    ImGuiContext* m_Context = nullptr;
    LayoutEngine engine;
};

TEST_F(TestLayoutDocking, TreeIsBuiltOnFirstFrame) {
    const SP<Node> layout = horizontalSplit(
        panel("A", 0.2f),
        verticalSplit(panel("B", 0.75f), panel("C", 0.25f))
    );
    draw(layout);

    for (const std::string name: {"A", "B", "C"}) {
        EXPECT_TRUE(isDocked(name)) << name;
    }
    EXPECT_NEAR(rect("A").Min.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(rect("A").GetWidth(), 0.2f * WIDTH, TOLERANCE);
    EXPECT_NEAR(rect("B").Min.x, 0.2f * WIDTH, TOLERANCE);
    EXPECT_NEAR(rect("B").GetHeight(), 0.75f * HEIGHT, TOLERANCE);
    EXPECT_NEAR(rect("C").Min.y, 0.75f * HEIGHT, TOLERANCE);
    EXPECT_NEAR(rect("C").Max.x, WIDTH, TOLERANCE);

    // The largest panel holds the central node
    EXPECT_TRUE(window("B")->DockNode->IsCentralNode());
}

TEST_F(TestLayoutDocking, SplitWithMoreThanTwoChildren) {
    const SP<Node> layout = verticalSplit(panel("A", 0.2f), panel("B", 0.5f), panel("C", 0.3f));
    draw(layout);

    EXPECT_NEAR(rect("A").GetHeight(), 0.2f * HEIGHT, TOLERANCE);
    EXPECT_NEAR(rect("B").GetHeight(), 0.5f * HEIGHT, TOLERANCE);
    EXPECT_NEAR(rect("C").GetHeight(), 0.3f * HEIGHT, TOLERANCE);
    EXPECT_LT(rect("A").Min.y, rect("B").Min.y);
    EXPECT_LT(rect("B").Min.y, rect("C").Min.y);
}

TEST_F(TestLayoutDocking, PanelComesBackAtTheSamePlace) {
    draw(horizontalSplit(panel("A", 0.3f), panel("B", 0.7f)));
    const ImRect before = rect("A");

    draw(horizontalSplit(panel("B", 0.7f)));
    EXPECT_NEAR(rect("B").Min.x, 0.0f, TOLERANCE) << "B takes the space A left";

    draw(horizontalSplit(panel("A", 0.3f), panel("B", 0.7f)));
    EXPECT_TRUE(isDocked("A"));
    expectSameRect(rect("A"), before);
}

TEST_F(TestLayoutDocking, NewPanelIsDockedNextToItsSibling) {
    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Log", 0.8f)));
    const ImRect navigator = rect("Navigator");

    draw(horizontalSplit(panel("Navigator", 0.2f), verticalSplit(panel("Log", 0.75f), panel("Matches", 0.25f))));

    EXPECT_TRUE(isDocked("Matches"));
    expectSameRect(rect("Navigator"), navigator);
    EXPECT_NEAR(rect("Matches").Min.x, rect("Log").Min.x, 1.0f);
    EXPECT_NEAR(rect("Matches").Min.y, rect("Log").Max.y, TOLERANCE);
    EXPECT_NEAR(rect("Matches").GetHeight(), 0.25f * HEIGHT, TOLERANCE);
}

TEST_F(TestLayoutDocking, ReplacingDocumentTakesTheCentralNode) {
    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 1", 0.8f)));
    const ImRect document = rect("Document 1");

    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 2", 0.8f)));
    EXPECT_TRUE(isDocked("Document 2"));
    expectSameRect(rect("Document 2"), document);

    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 1", 0.8f)));
    EXPECT_TRUE(isDocked("Document 1"));
    expectSameRect(rect("Document 1"), document);
}

TEST_F(TestLayoutDocking, HiddenPanelStaysDockedWhenItsNodeIsSplit) {
    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 1", 0.8f)));
    const ImRect document = rect("Document 1");

    // Document 2 replaces document 1, then its node is split while document 1 is not submitted
    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 2", 0.8f)));
    draw(horizontalSplit(panel("Navigator", 0.2f), verticalSplit(panel("Document 2", 0.75f), panel("Matches 2", 0.25f))));

    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Document 1", 0.8f)));
    EXPECT_TRUE(isDocked("Document 1"));
    expectSameRect(rect("Document 1"), document);
}

TEST_F(TestLayoutDocking, FloatingPanelIsLeftAlone) {
    const SP<Node> layout = horizontalSplit(panel("A", 0.3f), panel("B", 0.7f));
    draw(layout);

    ImGui::DockContextQueueUndockWindow(m_Context, window("A"));
    draw(layout);
    EXPECT_FALSE(isDocked("A"));

    draw(layout);
    EXPECT_FALSE(isDocked("A")) << "The user made it float, it must not be docked again";
}

TEST_F(TestLayoutDocking, ResetDocksEverythingAgain) {
    const SP<Node> layout = horizontalSplit(panel("A", 0.3f), panel("B", 0.7f));
    draw(layout);
    const ImRect before = rect("A");

    ImGui::DockContextQueueUndockWindow(m_Context, window("A"));
    draw(layout);
    ASSERT_FALSE(isDocked("A"));

    engine.resetResizes();
    draw(layout);
    EXPECT_FALSE(engine.get_m_ResetDockSpace());
    EXPECT_TRUE(isDocked("A"));
    EXPECT_TRUE(isDocked("B"));
    expectSameRect(rect("A"), before);
}

TEST_F(TestLayoutDocking, NullChildrenAreSkipped) {
    draw(horizontalSplit(panel("A", 0.3f), nullptr, panel("B", 0.7f)));

    EXPECT_TRUE(isDocked("A"));
    EXPECT_TRUE(isDocked("B"));
    EXPECT_NEAR(rect("A").GetWidth(), 0.3f * WIDTH, TOLERANCE);
}

TEST_F(TestLayoutDocking, PanelAsRoot) {
    draw(panel("A"));

    EXPECT_TRUE(isDocked("A"));
    EXPECT_NEAR(rect("A").GetWidth(), WIDTH, TOLERANCE);
    EXPECT_NEAR(rect("A").GetHeight(), HEIGHT, TOLERANCE);
}

TEST_F(TestLayoutDocking, NewPanelBeforeItsSibling) {
    draw(horizontalSplit(panel("Log", 0.8f)));
    draw(horizontalSplit(panel("Navigator", 0.2f), panel("Log", 0.8f)));

    EXPECT_TRUE(isDocked("Navigator"));
    EXPECT_NEAR(rect("Navigator").Min.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(rect("Navigator").GetWidth(), 0.2f * WIDTH, TOLERANCE);
    EXPECT_NEAR(rect("Log").Min.x, rect("Navigator").Max.x, TOLERANCE);
}

TEST_F(TestLayoutDocking, PanelIsOnlyDrawnOnceItHasItsSize) {
    // A docked window is hidden on its first frame, it only gets the size of its dock node on the next frame. Content
    // that sizes itself once (e.g. a child with ImGuiChildFlags_ResizeX) would remember the wrong size.
    std::vector<float> widths;
    const SP<Node> layout = horizontalSplit(panel("A", 0.3f), createPanel({
        .name = "B",
        .drawFunction = [&widths] { widths.push_back(ImGui::GetContentRegionAvail().x); },
        .sizeRatio = 0.7f
    }));
    draw(layout, 3);

    ASSERT_FALSE(widths.empty());
    EXPECT_NEAR(widths.front(), widths.back(), 1.0f);
    EXPECT_GT(widths.front(), 0.6f * WIDTH);
}

// Tab groups

static SP<Node> content(const std::string& name, const SP<Node>& tree) {
    return createPanel({.name = name, .content = tree});
}

static ImGuiDockNode* rootNode(ImGuiDockNode* node) {
    return ImGui::DockNodeGetRootNode(node);
}

TEST_F(TestLayoutDocking, TabGroupMembersAreTabsOfOneDockNode) {
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"))));

    ASSERT_TRUE(isDocked("A"));
    ASSERT_TRUE(isDocked("B"));
    EXPECT_EQ(window("A")->DockNode, window("B")->DockNode);
    EXPECT_NEAR(rect("A").Min.x, 0.2f * WIDTH, TOLERANCE);
    EXPECT_NEAR(rect("A").Max.x, WIDTH, TOLERANCE);
}

TEST_F(TestLayoutDocking, NewTabIsDockedNextToTheMostRecentlyFocusedTab) {
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"))));

    // The user drags B to its own node, right of A
    const ImGuiID tabsID = window("A")->DockNode->ID;
    ImGuiID leftID = 0;
    ImGuiID rightID = 0;
    ImGui::DockBuilderSplitNode(tabsID, ImGuiDir_Right, 0.5f, &rightID, &leftID);
    ImGui::DockBuilderDockWindow("A", leftID);
    ImGui::DockBuilderDockWindow("B", rightID);
    ImGui::DockBuilderFinish(tabsID);
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"))));
    ASSERT_NE(window("A")->DockNode, window("B")->DockNode);

    engine.focusPanel("B");
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"))));
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"), panel("C"))));
    EXPECT_EQ(window("C")->DockNode, window("B")->DockNode);

    engine.focusPanel("A");
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"), panel("C"))));
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"), panel("C"), panel("D"))));
    EXPECT_EQ(window("D")->DockNode, window("A")->DockNode);
}

TEST_F(TestLayoutDocking, NewTabIsDockedNextToAFloatingTab) {
    const auto layout = [](const bool withC) {
        return horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("A"), panel("B"), withC ? panel("C") : nullptr));
    };
    draw(layout(false));
    ImGui::DockContextQueueUndockWindow(m_Context, window("A"));
    engine.focusPanel("A");
    draw(layout(false));
    ASSERT_NE(window("A")->DockNode, nullptr) << "A tab always has a dock node, also when floating";
    ASSERT_NE(rootNode(window("A")->DockNode), rootNode(window("B")->DockNode));

    draw(layout(true));
    EXPECT_EQ(window("C")->DockNode, window("A")->DockNode);
}

TEST_F(TestLayoutDocking, FirstTabTakesThePlaceOfTheTabItReplaces) {
    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("Welcome"))));
    const ImRect welcome = rect("Welcome");

    draw(horizontalSplit(panel("Navigator", 0.2f), tabGroup({.name = "Documents", .sizeRatio = 0.8f}, panel("Document"))));
    EXPECT_TRUE(isDocked("Document"));
    expectSameRect(rect("Document"), welcome);
}

TEST_F(TestLayoutDocking, FocusPanelSelectsItsTab) {
    const SP<Node> layout = tabGroup({.name = "Documents"}, panel("A"), panel("B"));
    draw(layout);
    engine.focusPanel("B");
    draw(layout);
    ASSERT_EQ(window("A")->DockNode->VisibleWindow, window("B"));

    engine.focusPanel("A");
    draw(layout);
    EXPECT_EQ(window("A")->DockNode->VisibleWindow, window("A"));
    EXPECT_EQ(ImGui::GetCurrentContext()->NavWindow, window("A"));
}

TEST_F(TestLayoutDocking, OnFocusIsCalledOncePerFocus) {
    int focusA = 0;
    int focusB = 0;
    const SP<Node> layout = horizontalSplit(
        createPanel({.name = "A", .onFocus = [&focusA] { focusA++; }}),
        createPanel({.name = "B", .onFocus = [&focusB] { focusB++; }}));
    draw(layout);
    const int initialA = focusA;

    engine.focusPanel("B");
    draw(layout);
    EXPECT_EQ(focusB, 1);
    draw(layout);
    EXPECT_EQ(focusB, 1) << "Staying focused is not a new focus";

    engine.focusPanel("A");
    draw(layout);
    EXPECT_EQ(focusA, initialA + 1);
}

TEST_F(TestLayoutDocking, UnsavedPanelShowsTheUnsavedFlag) {
    draw(createPanel({.name = "A", .unsaved = true}));
    EXPECT_TRUE(window("A")->Flags & ImGuiWindowFlags_UnsavedDocument);
}

// Panels with content

TEST_F(TestLayoutDocking, ContentIsDockedInADockspaceOfItsOwn) {
    draw(horizontalSplit(panel("Navigator", 0.2f), content("Document", verticalSplit(panel("X", 0.3f), panel("Y", 0.7f)))), 4);

    ASSERT_TRUE(isDocked("Document"));
    ASSERT_TRUE(isDocked("X"));
    ASSERT_TRUE(isDocked("Y"));
    ImGuiDockNode* contentRoot = rootNode(window("X")->DockNode);
    EXPECT_EQ(contentRoot, rootNode(window("Y")->DockNode));
    EXPECT_NE(contentRoot, rootNode(window("Document")->DockNode));
    // The dockspace is hosted by a child window of the panel
    ASSERT_NE(contentRoot->HostWindow, nullptr);
    EXPECT_EQ(contentRoot->HostWindow->ParentWindow, window("Document"));

    const ImRect document = rect("Document");
    EXPECT_GE(rect("X").Min.x, document.Min.x - 1.0f);
    EXPECT_LE(rect("Y").Max.y, document.Max.y + 1.0f);
    EXPECT_LT(rect("X").Max.y, rect("Y").Min.y + TOLERANCE);
    EXPECT_NEAR(rect("X").GetHeight() / (rect("X").GetHeight() + rect("Y").GetHeight()), 0.3f, 0.05f);
}

TEST_F(TestLayoutDocking, ContentPanelsCanOnlyDockInTheirOwnContent) {
    draw(content("Document", horizontalSplit(panel("X"), panel("Y"))), 4);

    const ImGuiWindowClass& windowClass = window("X")->WindowClass;
    EXPECT_NE(windowClass.ClassId, 0u);
    EXPECT_FALSE(windowClass.DockingAllowUnclassed);
    EXPECT_EQ(rootNode(window("X")->DockNode)->WindowClass.ClassId, windowClass.ClassId);
    EXPECT_EQ(window("Document")->WindowClass.ClassId, 0u);
}

TEST_F(TestLayoutDocking, ContentOfAHiddenTabKeepsItsPlace) {
    const SP<Node> layout = tabGroup({.name = "Documents"},
        content("Document 1", horizontalSplit(panel("X1", 0.4f), panel("Y1", 0.6f))),
        content("Document 2", horizontalSplit(panel("X2", 0.4f), panel("Y2", 0.6f))));
    engine.focusPanel("Document 1");
    draw(layout, 6);
    const ImRect x1 = rect("X1");

    engine.focusPanel("Document 2");
    draw(layout, 4);
    ASSERT_EQ(window("Document 1")->DockNode->VisibleWindow, window("Document 2"));

    engine.focusPanel("Document 1");
    draw(layout, 4);
    EXPECT_TRUE(isDocked("X1"));
    expectSameRect(rect("X1"), x1);
}

TEST_F(TestLayoutDocking, ResetDocksTheContentAgain) {
    const SP<Node> layout = content("Document", horizontalSplit(panel("X", 0.4f), panel("Y", 0.6f)));
    draw(layout, 4);
    const ImRect before = rect("X");

    ImGui::DockContextQueueUndockWindow(m_Context, window("X"));
    draw(layout);
    ASSERT_FALSE(isDocked("X"));

    engine.resetResizes();
    draw(layout, 4);
    EXPECT_TRUE(isDocked("X"));
    expectSameRect(rect("X"), before);
}

TEST_F(TestLayoutDocking, NestedEngineIsRemovedWithItsPanel) {
    draw(horizontalSplit(panel("A"), content("Document", panel("X"))), 4);
    EXPECT_EQ(engine.get_m_NestedEngines().size(), 1u);

    draw(horizontalSplit(panel("A")));
    EXPECT_TRUE(engine.get_m_NestedEngines().empty());
}

// Without a dockspace

class TestLayoutFixed: public TestLayoutDocking {
protected:
    void drawFixed(const SP<Node>& root, const int frames = 2) {
        for (int i = 0; i < frames; i++) {
            ImGui::NewFrame();
            engine.draw(*root);
            ImGui::Render();
        }
    }

    static SP<Node> counted(const std::string& name, std::map<std::string, int>& draws) {
        return createPanel({.name = name, .drawFunction = [&draws, name] { draws[name]++; }});
    }
};

TEST_F(TestLayoutFixed, OnlyTheSelectedTabIsDrawn) {
    std::map<std::string, int> draws;
    drawFixed(tabGroup({.name = "Documents"}, counted("A", draws), counted("B", draws)));
    EXPECT_GT(draws["A"], 0);
    EXPECT_EQ(draws["B"], 0);

    // A new tab is selected
    draws.clear();
    drawFixed(tabGroup({.name = "Documents"}, counted("A", draws), counted("B", draws), counted("C", draws)));
    EXPECT_EQ(draws["A"], 0);
    EXPECT_GT(draws["C"], 0);

    // A requested tab is selected
    draws.clear();
    engine.focusPanel("B");
    drawFixed(tabGroup({.name = "Documents"}, counted("A", draws), counted("B", draws), counted("C", draws)), 1);
    EXPECT_GT(draws["B"], 0);
    EXPECT_EQ(draws["C"], 0);

    // When the selected tab is removed, its neighbour is selected
    draws.clear();
    drawFixed(tabGroup({.name = "Documents"}, counted("A", draws), counted("C", draws)));
    EXPECT_GT(draws["C"], 0);
}

TEST_F(TestLayoutFixed, TabBarIsAboveTheSelectedTab) {
    drawFixed(horizontalSplit(panel("Navigator", 0.25f), tabGroup({.name = "Documents", .sizeRatio = 0.75f}, panel("A"))));
    const ImRect a = rect("A");
    EXPECT_NEAR(a.Min.x, 0.25f * WIDTH, 1.0f);
    EXPECT_NEAR(a.Max.x, WIDTH, 1.0f);
    EXPECT_NEAR(a.Min.y, ImGui::GetFrameHeight() + 2.0f * ImGui::GetStyle().WindowPadding.y, 1.0f);
    EXPECT_NEAR(a.Max.y, HEIGHT, 1.0f);
}

TEST_F(TestLayoutFixed, ContentIsDrawnInsideThePanel) {
    std::map<std::string, int> draws;
    drawFixed(horizontalSplit(panel("Navigator", 0.25f), content("Document", verticalSplit(counted("X", draws), counted("Y", draws)))));
    EXPECT_GT(draws["X"], 0);
    EXPECT_GT(draws["Y"], 0);
    EXPECT_EQ(engine.get_m_NestedEngines().size(), 1u);
}

TEST_F(TestLayoutFixed, ContentCanHoldATabGroup) {
    std::map<std::string, int> draws;
    drawFixed(content("Document", tabGroup({.name = "Tabs"}, counted("X", draws), counted("Y", draws))));
    EXPECT_GT(draws["X"], 0);
    EXPECT_EQ(draws["Y"], 0);
}

TEST_F(TestLayoutFixed, TabSelectedByTheUserGetsTheFocus) {
    int focusB = 0;
    std::map<std::string, int> draws;
    const auto layout = [&] {
        return tabGroup({.name = "Documents"}, counted("A", draws), createPanel({.name = "B", .onFocus = [&focusB] { focusB++; }}));
    };
    drawFixed(layout());
    engine.focusPanel("B");
    drawFixed(layout());
    EXPECT_EQ(focusB, 1);
}
