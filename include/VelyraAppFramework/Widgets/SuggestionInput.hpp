#pragma once

#include <VelyraCore/ImGui/ImGui.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Velyra::App::Widgets {

    struct SuggestionInputResult {
        bool edited = false; // The text changed, by typing or by taking a suggestion
        bool submitted = false; // Enter was pressed or a suggestion was clicked
    };

    /**
     * @brief Text field with a dropdown of suggestions while it is edited, e.g. from an InputHistory. Up/Down pick a
     *        suggestion, Tab takes it (or the first one), Enter takes the picked one and submits, a click on one takes
     *        it and submits.
     */
    class SuggestionInput {
    public:
        /**
         * @brief Returns at most maxCount suggestions for the text typed so far, best first
         */
        using SuggestFunction = std::function<std::vector<std::string>(std::string_view query, std::size_t maxCount)>;

        SuggestionInput(std::string label, std::string hint, SuggestFunction suggest, std::size_t maxSuggestions = 10);

        /**
         * @param extraFlags Added to the input text flags, e.g. ImGuiInputTextFlags_AutoSelectAll
         */
        SuggestionInputResult draw(std::string& text, ImGuiInputTextFlags extraFlags = ImGuiInputTextFlags_None);

    private:
        bool drawSuggestions(std::string& text, bool inputActive, const ImVec2& inputMin, const ImVec2& inputMax);

        static int inputCallback(ImGuiInputTextCallbackData* data);

    private:
        const std::string m_Label;
        const std::string m_Hint;
        const SuggestFunction m_Suggest;
        const std::size_t m_MaxSuggestions;

        std::vector<std::string> m_Suggestions;
        std::string m_SuggestionsQuery;
        int m_Selected{-1}; // Picked with Up/Down, -1 if none
        bool m_Hidden{false}; // Dropdown closed by a submit, until the text is edited again
    };

}
