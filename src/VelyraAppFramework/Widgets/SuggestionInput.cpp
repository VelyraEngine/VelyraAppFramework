#include <Pch.hpp>

#include <VelyraAppFramework/Widgets/SuggestionInput.hpp>

namespace Velyra::App::Widgets {

    namespace {
        constexpr const char* SUGGESTIONS_POPUP = "##suggestions";
    }

    SuggestionInput::SuggestionInput(std::string label, std::string hint, SuggestFunction suggest,
                                     const std::size_t maxSuggestions):
    m_Label(std::move(label)),
    m_Hint(std::move(hint)),
    m_Suggest(std::move(suggest)),
    m_MaxSuggestions(maxSuggestions) {
    }

    SuggestionInputResult SuggestionInput::draw(std::string& text, const ImGuiInputTextFlags extraFlags) {
        SuggestionInputResult result;
        ImGui::PushID(m_Label.c_str());

        const ImGuiInputTextFlags flags = extraFlags | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackCompletion;
        result.edited = ImGui::InputTextWithHint(m_Label.c_str(), m_Hint.c_str(), &text, flags, &SuggestionInput::inputCallback, this);
        const bool active = ImGui::IsItemActive();
        const ImVec2 inputMin = ImGui::GetItemRectMin();
        const ImVec2 inputMax = ImGui::GetItemRectMax();
        if (result.edited || (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
            m_Hidden = false;
        }

        // Enter ends the edit, so the text can be set directly
        const bool enterPressed = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
        if (ImGui::IsItemDeactivated() && enterPressed) {
            if (m_Selected >= 0 && m_Selected < static_cast<int>(m_Suggestions.size())) {
                text = m_Suggestions[static_cast<std::size_t>(m_Selected)];
                result.edited = true;
            }
            result.submitted = true;
            // An app that focuses the input again after a submit (to keep typing) should not get the dropdown back
            m_Hidden = true;
        }

        const bool popupOpen = ImGui::IsPopupOpen(SUGGESTIONS_POPUP);
        if (active || popupOpen) {
            // Suggestions are queried every frame, the source can change while typing
            if (text != m_SuggestionsQuery) {
                m_SuggestionsQuery = text;
                m_Selected = -1;
            }
            m_Suggestions = m_Suggest ? m_Suggest(text, m_MaxSuggestions) : std::vector<std::string>{};
            if (m_Selected >= static_cast<int>(m_Suggestions.size())) {
                m_Selected = -1;
            }
        }

        if (drawSuggestions(text, active, inputMin, inputMax)) {
            result.edited = true;
            result.submitted = true;
        }
        ImGui::PopID();
        return result;
    }

    bool SuggestionInput::drawSuggestions(std::string& text, const bool inputActive, const ImVec2& inputMin,
                                          const ImVec2& inputMax) {
        if (inputActive && !m_Hidden && !m_Suggestions.empty()) {
            ImGui::OpenPopup(SUGGESTIONS_POPUP, ImGuiPopupFlags_NoReopen);
        }

        ImGui::SetNextWindowPos(ImVec2(inputMin.x, inputMax.y));
        ImGui::SetNextWindowSizeConstraints(ImVec2(inputMax.x - inputMin.x, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
        // The popup must not take the focus, typing goes on in the input
        constexpr ImGuiWindowFlags popupFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove
                | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize
                | ImGuiWindowFlags_NoFocusOnAppearing;
        if (!ImGui::BeginPopup(SUGGESTIONS_POPUP, popupFlags)) {
            return false;
        }

        bool taken = false;
        for (std::size_t i = 0; i < m_Suggestions.size(); ++i) {
            const std::string& suggestion = m_Suggestions[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(suggestion.c_str(), static_cast<int>(i) == m_Selected)) {
                text = suggestion;
                taken = true;
            }
            ImGui::PopID();
        }

        // A click on a suggestion ends the edit and focuses the popup until the click is released
        if (taken || m_Hidden || m_Suggestions.empty() || (!inputActive && !ImGui::IsWindowFocused())) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return taken;
    }

    int SuggestionInput::inputCallback(ImGuiInputTextCallbackData* data) {
        auto& self = *static_cast<SuggestionInput*>(data->UserData);
        const int count = static_cast<int>(self.m_Suggestions.size());
        if (count == 0) {
            return 0;
        }

        if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
            self.m_Hidden = false;
            if (data->EventKey == ImGuiKey_DownArrow) {
                self.m_Selected = (self.m_Selected + 1) % count;
            }
            else if (data->EventKey == ImGuiKey_UpArrow) {
                self.m_Selected = self.m_Selected <= 0 ? count - 1 : self.m_Selected - 1;
            }
        }
        else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
            const int index = self.m_Selected >= 0 ? self.m_Selected : 0;
            const std::string& suggestion = self.m_Suggestions[static_cast<std::size_t>(index)];
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, suggestion.c_str());
        }
        return 0;
    }

}
