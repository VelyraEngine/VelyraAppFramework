#pragma once

#include <VelyraCore/ImGui/ImGui.hpp>
#include <VelyraAppFramework/Widgets/IPanel.hpp>

namespace Velyra::App::Widgets {

    class Popup: public IPanel {
    public:
        Popup(AppData& appData, const std::string& name, PopupID popupID = generatePopupID());

        ~Popup() override = default;

        void draw();

        /**
         * @brief Opens or closes the popup, onOpen() and onClose() are only called if the state changes.
         */
        void setOpen(bool open);

        /**
         * @brief Draws a green button with default text "Confirm". The valid boolean allows you to control if the
         *        confirm button should be clickable, great when you want to do some input validation.
         * @param confirmButtonLabel
         * @param cancelButtonLabel
         * @param valid
         */
        void drawConfirmationButtons(const std::string& confirmButtonLabel = "Confirm", const std::string& cancelButtonLabel = "Cancel", bool valid = true);

        bool isOpen() const { return m_Open; }

        PopupID getID() const { return m_PopupID; }

    protected:

        /**
         * @brief Size the popup gets every time it opens. It is also re-centered on the main viewport then.
         *        Without this, ImGui auto-fits a modal to its content, so a popup with a lot of content can grow taller
         *        than the main window. With multi-viewports enabled it then moves into its own OS window, which can
         *        end up off-screen while still blocking input to all other windows.
         * @param mainViewportSize Work size of the main viewport.
         * @return Initial size, half the main viewport by default.
         */
        virtual ImVec2 getInitialSize(const ImVec2& mainViewportSize) const {
            return {mainViewportSize.x * 0.5f, mainViewportSize.y * 0.5f};
        }

        /**
         * @brief Called when the popup is closed when the user presses on the X-button in the top right corner.
         */
        virtual void reset() {}

        /**
         * @brief Called when setOpen(open = true) is called.
         */
        virtual void onOpen() {}

        /**
         * @brief Called when setOpen(open = false) is called.
         */
        virtual void onClose() {}

        /**
         * @brief Called when the user presses on the confirm button.
         */
        virtual void onConfirm() {}

        /**
         * @brief Called when the user presses on cancel.
         */
        virtual void onCancel() {}

    private:
        const PopupID m_PopupID;
        const std::string m_ImGuiLabel; // Unique ImGui ID, so popups with the same name do not clash
        bool m_Open = false;
    };

}