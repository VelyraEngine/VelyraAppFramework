#pragma once

#include <VelyraAppFramework/Settings/Settings.hpp>
#include <VelyraAppFramework/AppInclude.hpp>
#include <VelyraAppFramework/Layer.hpp>
#include <VelyraUtils/Logging/LoggingFwd.hpp>
#include <VelyraCore/Context/Definitions.hpp>
#include <VelyraCore/Window/Window.hpp>

#include <atomic>

namespace Velyra::App {

    class Layer;
    class AppData;

    struct VL_API ApplicationDesc {
        bool useImPlot = false;
        /**
         * @brief Covers the main window with an ImGui dockspace. Layouts are then drawn as dockable windows: the layout
         *        tree only gives the default place of every panel, after that the user can move, tab and undock them.
         */
        bool useDockSpace = false;
        /**
         * @brief The graphics API the app needs. VL_API_BEST means the app works with any API: the API in the
         *        ContextSettings of the settings file is used then, which is VL_API_BEST by default, so the window
         *        picks the best API the platform supports. Any other value overrides the settings file.
         */
        VL_GRAPHICS_API graphicsAPI = VL_API_BEST;
        /**
         * @brief Decorations of the main window, e.g. VL_WINDOW_STYLE_POPUP for a window without title bar (kiosk)
         */
        VL_WINDOW_STYLE windowStyle = VL_WINDOW_STYLE_DEFAULT;
        std::string applicationName;
        SettingsDesc settings;
    };

    class VL_API Application {
    public:
        Application(const ApplicationDesc& appDesc, const ProgramArgs& programArgs);

        ~Application();

        /**
         * @brief Creates the app layer, replacing the current one. The layouts, panels and popups registered by the
         *        current layer are removed, since they usually reference the current layer.
         */
        template<typename T, typename... Args>
        void createAppLayer(Args&&... args) {
            detachAppLayer();
            m_AppLayer = createUP<T>(*m_AppData, std::forward<Args>(args)...);
            m_AppLayer->onAttach();
        }

        void setAppLayer(UP<Layer> layer) {
            detachAppLayer();
            m_AppLayer = std::move(layer);
            m_AppLayer->onAttach();
        }

        AppData& getAppData() const;

        Layer& getAppLayer() const {
            return *m_AppLayer;
        }

        /**
         * @brief Runs the main loop until the window is closed or requestStop() is called.
         */
        void run() const;

        /**
         * @brief Makes run() return after the current frame, e.g. on SIGTERM. Only sets an atomic flag, so it is safe
         *        to call from a signal handler or another thread. A stop requested before run() makes run() return
         *        before the first frame. Layers can also close the window with AppData::getWindow().close().
         */
        void requestStop();

        bool isStopRequested() const;

    private:

        void detachAppLayer();

        void createWindow(const ApplicationDesc& appDesc);

        void createContext(const ApplicationDesc& appDesc) const;

        void createImGuiContext(const ApplicationDesc& appDesc);

        void createAppData(const ProgramArgs& programArgs);

        void processEvents() const;

        void drawActiveLayout(U32 dockSpaceID) const;

        void destroyAppData();

        void destroyImGuiContext();

        void destroyContext();

        void destroyWindow();

    private:
        Utils::LogPtr m_Logger;

        bool m_UseDockSpace = false;
        std::atomic<bool> m_StopRequested = false;
        static_assert(std::atomic<bool>::is_always_lock_free, "requestStop() must be async-signal-safe");
        std::string m_ImGuiIniFile; // ImGui keeps a pointer to the file name, so it must outlive the ImGui context

        Settings m_Settings;
        UP<AppData> m_AppData;
        UP<Layer> m_AppLayer;
        UP<Core::Window> m_Window;
    };

}
