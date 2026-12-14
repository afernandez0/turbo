#include <test/test.h>
#include <turbo/fuzzy.h>

namespace turbo
{

TEST(Fuzzy, ShouldMatchCharactersInOrderIgnoringCase)
{
    EXPECT_TRUE(fuzzy::matches("stc", "source/turbo/compiler.cc"));
    EXPECT_TRUE(fuzzy::matches("EDWin", "source/turbo/editwindow.cc"));
    EXPECT_TRUE(fuzzy::matches("", "anything"));
    EXPECT_FALSE(fuzzy::matches("cts", "source/turbo/compiler.cc"));
    EXPECT_FALSE(fuzzy::matches("xyz", "source/turbo/compiler.cc"));
    EXPECT_FALSE(fuzzy::matches("ccc", "a.cc"));
}

TEST(Fuzzy, ShouldReturnTheMatchedPositions)
{
    std::vector<size_t> positions;
    fuzzy::score("app", "src/app.cc", &positions);
    EXPECT_EQ(positions, (std::vector<size_t> {4, 5, 6}));

    // Word starts are preferred to the first occurrence.
    fuzzy::score("ec", "editor/compiler.cc", &positions);
    EXPECT_EQ(positions, (std::vector<size_t> {0, 7}));

    fuzzy::score("A.CC", "a.cc", &positions);
    EXPECT_EQ(positions, (std::vector<size_t> {0, 1, 2, 3}));
}

static std::vector<std::string> ranked(std::string_view query, std::vector<std::string> paths)
{
    std::vector<std::string> out;
    for (auto &r : fuzzy::search(query, paths, 100))
        out.push_back(paths[r.index]);
    return out;
}

TEST(Fuzzy, ShouldRankBetterMatchesFirst)
{
    // Consecutive characters in the file name.
    EXPECT_EQ( ranked("app", {"application/src/main.cc", "src/app.cc", "lib/happy.txt"}),
               (std::vector<std::string> {"src/app.cc", "application/src/main.cc", "lib/happy.txt"}) );
    // Word starts: 'ew' finds 'editwindow' after 'EditWindow' and 'edit_window'.
    auto ew = ranked("ew", {"src/sewer.cc", "src/edit_window.cc", "src/EditWindow.cc"});
    EXPECT_EQ(ew.back(), "src/sewer.cc");
    // Equal scores: shorter first.
    EXPECT_EQ( ranked("main", {"src/main.cc", "main.cc"}),
               (std::vector<std::string> {"main.cc", "src/main.cc"}) );
    // An exact match comes first.
    EXPECT_EQ(ranked("a.cc", {"a/b.cc", "a.cc"}).front(), "a.cc");
}

TEST(Fuzzy, ShouldLimitTheResults)
{
    std::vector<std::string> paths = {"a1", "a2", "a3", "b"};
    EXPECT_EQ(fuzzy::search("a", paths, 2).size(), 2u);
    EXPECT_EQ(fuzzy::search("", paths, 3).size(), 3u);
    EXPECT_EQ(fuzzy::search("", paths, 3)[0].index, 0u);
    EXPECT_TRUE(fuzzy::search("z", paths, 10).empty());
}

} // namespace turbo
