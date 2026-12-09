#pragma once

#include <VelyraUtils/DevUtils/JsonSerializer.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Velyra::App::Widgets {

    struct InputHistoryEntry {
        std::string text;
        int uses = 0;
        std::int64_t lastUsed = 0; // Seconds since epoch

        VL_GENERATE_JSON_SERIALIZER_RELAXED(InputHistoryEntry, text, uses, lastUsed)
    };

    /**
     * @brief Remembers the texts used most in an input (paths, search queries...) and suggests them while typing, see
     *        SuggestionInput. Serializable, so it can be stored in a settings struct.
     */
    struct InputHistory {
        static constexpr int MAX_LIMIT = 500;

        int limit = 20; // Most entries remembered, 0 disables the history
        std::vector<InputHistoryEntry> entries; // Most used first

        /**
         * @brief Counts a use of the text. When the history is full, the least used entry is dropped, the oldest of
         *        those on a tie, so a new text always gets in.
         */
        void record(const std::string& text);

        void record(const std::string& text, std::int64_t now);

        /**
         * @brief Changes the limit (clamped to [0, MAX_LIMIT]) and drops the least used entries that no longer fit
         */
        void setLimit(int newLimit);

        /**
         * @brief Entries that match the query, best first. Case is ignored. Texts starting with the query come first,
         *        then texts containing every word of the query, then texts containing its characters in order ("cmp1st"
         *        matches "/compressors/1/status"). Within a group the most used come first. An empty query gives the
         *        most used texts. The text equal to the query is left out, there is nothing to complete.
         */
        std::vector<std::string> suggest(std::string_view query, std::size_t maxCount) const;

        /**
         * @brief Editor for a settings panel: the limit, the entries with a button to remove each, and a clear button
         * @param limitLabel Label of the limit field
         * @return true if the history changed
         */
        bool drawEditor(const char* limitLabel = "Remembered entries");

        VL_GENERATE_JSON_SERIALIZER_RELAXED(InputHistory, limit, entries)

    private:
        void trim(std::string_view keep = {});
    };

}
