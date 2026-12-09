#include "TestPch.hpp"

#include <VelyraAppFramework/Widgets/InputHistory.hpp>

using namespace Velyra::App::Widgets;

namespace {

    std::vector<std::string> texts(const InputHistory& history) {
        std::vector<std::string> result;
        for (const auto& entry: history.entries) {
            result.push_back(entry.text);
        }
        return result;
    }

    InputHistory historyOf(std::vector<InputHistoryEntry> entries) {
        InputHistory history;
        history.entries = std::move(entries);
        return history;
    }

}

TEST(TestInputHistory, CountsUsesAndSortsMostUsedFirst) {
    InputHistory history;
    history.record("/a", 1);
    history.record("/b", 2);
    history.record("/b", 3);

    ASSERT_EQ(history.entries.size(), 2u);
    EXPECT_EQ(history.entries[0].text, "/b");
    EXPECT_EQ(history.entries[0].uses, 2);
    EXPECT_EQ(history.entries[0].lastUsed, 3);
    EXPECT_EQ(history.entries[1].text, "/a");
}

TEST(TestInputHistory, IgnoresEmptyTextAndDisabledHistory) {
    InputHistory history;
    history.record("", 1);
    EXPECT_TRUE(history.entries.empty());

    history.limit = 0;
    history.record("/a", 1);
    EXPECT_TRUE(history.entries.empty());
}

TEST(TestInputHistory, NewTextReplacesLeastUsedWhenFull) {
    InputHistory history;
    history.limit = 2;
    history.record("/a", 1);
    history.record("/a", 2);
    history.record("/b", 3);
    history.record("/c", 4);

    EXPECT_EQ(texts(history), (std::vector<std::string>{"/a", "/c"}));
}

TEST(TestInputHistory, SetLimitDropsOldestOnTieAndClamps) {
    InputHistory history = historyOf({{"/many", 3, 2}, {"/new", 1, 5}, {"/old", 1, 1}});
    history.setLimit(2);
    EXPECT_EQ(texts(history), (std::vector<std::string>{"/many", "/new"}));

    history.setLimit(-5);
    EXPECT_EQ(history.limit, 0);
    EXPECT_TRUE(history.entries.empty());

    history.setLimit(InputHistory::MAX_LIMIT + 1);
    EXPECT_EQ(history.limit, InputHistory::MAX_LIMIT);
}

TEST(TestInputHistory, SuggestsPrefixThenWordsThenInOrder) {
    const InputHistory history = historyOf({
        {"/compressors/1/status", 1, 1},
        {"/dryer/compressor/load", 5, 1},
        {"/Compressors/2/pressure", 2, 1},
        {"/fan/speed", 9, 1},
    });

    EXPECT_EQ(history.suggest("/comp", 10),
              (std::vector<std::string>{"/Compressors/2/pressure", "/compressors/1/status", "/dryer/compressor/load"}));
    EXPECT_EQ(history.suggest("status 1", 10), (std::vector<std::string>{"/compressors/1/status"}));
    EXPECT_EQ(history.suggest("cmp1st", 10), (std::vector<std::string>{"/compressors/1/status"}));
    EXPECT_TRUE(history.suggest("xyz", 10).empty());
}

TEST(TestInputHistory, EmptyQuerySuggestsMostUsedAndSkipsExactMatch) {
    const InputHistory history = historyOf({{"/b", 3, 1}, {"/c", 2, 1}, {"/a", 1, 1}});
    EXPECT_EQ(history.suggest("", 2), (std::vector<std::string>{"/b", "/c"}));
    EXPECT_TRUE(history.suggest("/a", 10).empty());
}

TEST(TestInputHistory, RoundTripsThroughJson) {
    InputHistory history;
    history.limit = 7;
    history.record("/a", 42);

    InputHistory loaded;
    loaded.fromJson(history.toJson());
    EXPECT_EQ(loaded.limit, 7);
    ASSERT_EQ(loaded.entries.size(), 1u);
    EXPECT_EQ(loaded.entries[0].text, "/a");
    EXPECT_EQ(loaded.entries[0].lastUsed, 42);

    InputHistory empty;
    empty.fromJson(nlohmann::json::object());
    EXPECT_EQ(empty.limit, 20);
}
