#include <Pch.hpp>

#include <VelyraAppFramework/Widgets/InputHistory.hpp>
#include <VelyraCore/ImGui/ImGui.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>

namespace Velyra::App::Widgets {

    namespace {

        bool moreUsed(const InputHistoryEntry& a, const InputHistoryEntry& b) {
            if (a.uses != b.uses) {
                return a.uses > b.uses;
            }
            return a.lastUsed > b.lastUsed;
        }

        bool isSpace(const char c) {
            return std::isspace(static_cast<unsigned char>(c)) != 0;
        }

        std::string toLower(const std::string_view text) {
            std::string lower(text);
            std::ranges::transform(lower, lower.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return lower;
        }

        std::vector<std::string_view> splitWords(const std::string_view text) {
            std::vector<std::string_view> words;
            std::size_t i = 0;
            while (i < text.size()) {
                while (i < text.size() && isSpace(text[i])) {
                    ++i;
                }
                const std::size_t start = i;
                while (i < text.size() && !isSpace(text[i])) {
                    ++i;
                }
                if (i > start) {
                    words.push_back(text.substr(start, i - start));
                }
            }
            return words;
        }

        bool containsInOrder(const std::string_view text, const std::string_view characters) {
            std::size_t position = 0;
            for (const char c: characters) {
                if (isSpace(c)) {
                    continue;
                }
                position = text.find(c, position);
                if (position == std::string_view::npos) {
                    return false;
                }
                ++position;
            }
            return true;
        }

        enum class MatchKind {
            Prefix,
            AllWords,
            InOrder,
            None
        };

        MatchKind matchKind(const std::string_view text, const std::string_view query,
                            const std::vector<std::string_view>& words) {
            if (text.starts_with(query)) {
                return MatchKind::Prefix;
            }
            if (!words.empty() && std::ranges::all_of(words, [&](const std::string_view word) { return text.contains(word); })) {
                return MatchKind::AllWords;
            }
            if (containsInOrder(text, query)) {
                return MatchKind::InOrder;
            }
            return MatchKind::None;
        }

    }

    void InputHistory::record(const std::string& text) {
        const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
        record(text, now);
    }

    void InputHistory::record(const std::string& text, const std::int64_t now) {
        if (text.empty() || limit <= 0) {
            return;
        }
        const auto it = std::ranges::find(entries, text, &InputHistoryEntry::text);
        if (it != entries.end()) {
            ++it->uses;
            it->lastUsed = now;
        }
        else {
            entries.push_back({text, 1, now});
        }
        trim(text);
        std::ranges::stable_sort(entries, moreUsed);
    }

    void InputHistory::setLimit(const int newLimit) {
        limit = std::clamp(newLimit, 0, MAX_LIMIT);
        trim();
    }

    void InputHistory::trim(const std::string_view keep) {
        const std::size_t maxSize = static_cast<std::size_t>(std::max(limit, 0));
        while (entries.size() > maxSize) {
            auto weakest = entries.end();
            for (auto it = entries.begin(); it != entries.end(); ++it) {
                if (it->text == keep) {
                    continue;
                }
                if (weakest == entries.end() || moreUsed(*weakest, *it)) {
                    weakest = it;
                }
            }
            if (weakest == entries.end()) {
                break;
            }
            entries.erase(weakest);
        }
    }

    std::vector<std::string> InputHistory::suggest(const std::string_view query, const std::size_t maxCount) const {
        const std::string lowerQuery = toLower(query);
        const std::vector<std::string_view> words = splitWords(lowerQuery);

        struct Match {
            MatchKind kind;
            const InputHistoryEntry* entry;
        };
        std::vector<Match> matches;
        for (const InputHistoryEntry& entry: entries) {
            if (entry.text == query) {
                continue;
            }
            const MatchKind kind = matchKind(toLower(entry.text), lowerQuery, words);
            if (kind != MatchKind::None) {
                matches.push_back({kind, &entry});
            }
        }
        std::ranges::stable_sort(matches, [](const Match& a, const Match& b) {
            if (a.kind != b.kind) {
                return a.kind < b.kind;
            }
            return moreUsed(*a.entry, *b.entry);
        });

        std::vector<std::string> texts;
        for (const Match& match: matches) {
            if (texts.size() >= maxCount) {
                break;
            }
            texts.push_back(match.entry->text);
        }
        return texts;
    }

    bool InputHistory::drawEditor(const char* limitLabel) {
        bool changed = false;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
        int newLimit = limit;
        if (ImGui::InputInt(limitLabel, &newLimit)) {
            setLimit(newLimit);
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(0 disables the history)");

        ImGui::BeginDisabled(entries.empty());
        if (ImGui::SmallButton("Clear history")) {
            entries.clear();
            changed = true;
        }
        ImGui::EndDisabled();

        constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
        if (!entries.empty() && ImGui::BeginTable("##InputHistory", 3, flags)) {
            ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Uses", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("##Remove", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();

            std::optional<std::size_t> removed;
            for (std::size_t i = 0; i < entries.size(); ++i) {
                const InputHistoryEntry& entry = entries[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(entry.text.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", entry.uses);
                ImGui::TableSetColumnIndex(2);
                if (ImGui::SmallButton("Remove")) {
                    removed = i;
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
            if (removed) {
                entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(*removed));
                changed = true;
            }
        }
        return changed;
    }

}
