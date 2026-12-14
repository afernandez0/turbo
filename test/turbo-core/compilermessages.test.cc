#include <test/test.h>
#include <turbo/compilermessages.h>

#include <set>

namespace turbo
{

static CompilerOutputParser makeParser(std::set<std::string> files)
{
    CompilerOutputParser parser {"/proj"};
    parser.fileExists = [files = std::move(files)] (const std::string &path) {
        return files.count(path) > 0;
    };
    return parser;
}

TEST(CompilerMessages, ShouldParseGccAndClangMessages)
{
    auto parser = makeParser({"/proj/src/a.c", "/proj/a.h", "/usr/include/b.h"});

    auto error = parser.parse("src/a.c:12:5: error: use of undeclared identifier 'x'");
    EXPECT_EQ(error.kind, CompilerMessage::Error);
    EXPECT_EQ(error.path, "/proj/src/a.c");
    EXPECT_EQ(error.line, 12);
    EXPECT_EQ(error.column, 5);
    EXPECT_TRUE(error.isError());

    auto fatal = parser.parse("src/a.c:1:10: fatal error: 'c.h' file not found");
    EXPECT_EQ(fatal.kind, CompilerMessage::Error);

    auto warning = parser.parse("/usr/include/b.h:7: warning: unused variable");
    EXPECT_EQ(warning.kind, CompilerMessage::Warning);
    EXPECT_EQ(warning.path, "/usr/include/b.h");
    EXPECT_EQ(warning.line, 7);
    EXPECT_EQ(warning.column, 0);

    auto note = parser.parse("a.h:3:1: note: declared here");
    EXPECT_EQ(note.kind, CompilerMessage::Note);
    EXPECT_FALSE(note.isError());

    auto included = parser.parse("In file included from a.h:3,");
    EXPECT_EQ(included.kind, CompilerMessage::Note);
    EXPECT_EQ(included.path, "/proj/a.h");
    auto from = parser.parse("                 from src/a.c:1:");
    EXPECT_EQ(from.kind, CompilerMessage::Note);
    EXPECT_EQ(from.path, "/proj/src/a.c");
    EXPECT_EQ(from.line, 1);
}

TEST(CompilerMessages, ShouldParseOtherLanguages)
{
    auto parser = makeParser({"/proj/main.go", "/proj/src/main.rs", "/proj/m.py"});

    auto go = parser.parse("./main.go:4:2: undefined: fmt");
    EXPECT_EQ(go.path, "/proj/main.go");
    EXPECT_EQ(go.line, 4);
    EXPECT_EQ(go.kind, CompilerMessage::Other);
    EXPECT_TRUE(go.isError());

    auto rust = parser.parse("  --> src/main.rs:3:5");
    EXPECT_EQ(rust.path, "/proj/src/main.rs");
    EXPECT_EQ(rust.line, 3);
    EXPECT_EQ(rust.column, 5);

    auto python = parser.parse("  File \"m.py\", line 12, in <module>");
    EXPECT_EQ(python.path, "/proj/m.py");
    EXPECT_EQ(python.line, 12);
}

TEST(CompilerMessages, ShouldIgnoreLinesWithoutLocations)
{
    auto parser = makeParser({"/proj/a.c"});
    for (auto *line : { "make: *** [Makefile:3: all] Error 1",
                        "Started at 12:30:45: building",
                        "a.c:12",
                        "missing.c:3:4: error: no such file",
                        "http://host:8080: refused",
                        "",
                        "1 error generated." })
        EXPECT_FALSE(parser.parse(line).hasLocation()) << line;
}

TEST(CompilerMessages, ShouldFollowMakeDirectories)
{
    auto parser = makeParser({"/proj/sub/x.c", "/proj/x.c"});
    EXPECT_FALSE(parser.parse("make[1]: Entering directory '/proj/sub'").hasLocation());
    EXPECT_EQ(parser.parse("x.c:1:1: error: a").path, "/proj/sub/x.c");
    parser.parse("make[1]: Leaving directory '/proj/sub'");
    EXPECT_EQ(parser.parse("x.c:1:1: error: a").path, "/proj/x.c");
    // More 'Leaving' than 'Entering' lines don't lose the initial directory.
    parser.parse("make: Leaving directory `/proj'");
    EXPECT_EQ(parser.parse("x.c:1:1: error: a").path, "/proj/x.c");
}

TEST(CompilerMessages, ShouldStripTerminalCodes)
{
    EXPECT_EQ(stripTerminalCodes("\x1B[1ma.c:1:2: \x1B[0;1;31merror: \x1B[0mx\r"), "a.c:1:2: error: x");
}

} // namespace turbo
