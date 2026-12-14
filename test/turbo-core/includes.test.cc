#include <test/test.h>
#include <turbo/includes.h>

#include <fstream>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

namespace turbo
{

TEST(Includes, ShouldParseIncludeDirectives)
{
    auto quoted = parseIncludeDirective("#include \"turbo/editor.h\"");
    ASSERT_TRUE(quoted);
    EXPECT_EQ(quoted->name, "turbo/editor.h");
    EXPECT_FALSE(quoted->angled);

    auto angled = parseIncludeDirective("  #  include\t<vector>  // comment");
    ASSERT_TRUE(angled);
    EXPECT_EQ(angled->name, "vector");
    EXPECT_TRUE(angled->angled);

    auto next = parseIncludeDirective("#include_next <stdlib.h>");
    ASSERT_TRUE(next);
    EXPECT_EQ(next->name, "stdlib.h");
    auto import = parseIncludeDirective("#import <Foundation/Foundation.h>");
    ASSERT_TRUE(import);
    EXPECT_EQ(import->name, "Foundation/Foundation.h");

    for (std::string_view notInclude : {
             "int main() {}",
             "// #include <vector>",
             "#define include <x>",
             "#include MACRO_HEADER",
             "#include <unterminated",
             "#include \"\"",
             "#includes <x>",
             "",
         })
        EXPECT_FALSE(parseIncludeDirective(notInclude)) << notInclude;
}

// A temporary directory tree, removed at the end of the test.
struct TempTree
{
    std::string root;

    TempTree()
    {
        char tmpl[] = "/tmp/turbo-includes-XXXXXX";
        root = mkdtemp(tmpl);
    }

    ~TempTree()
    {
        (void) !system(("rm -rf '" + root + "'").c_str());
    }

    std::string file(const std::string &relative)
    {
        std::string path = root + "/" + relative;
        (void) !system(("mkdir -p \"$(dirname '" + path + "')\"").c_str());
        std::ofstream(path) << "// " << relative << "\n";
        return path;
    }
};

TEST(Includes, ShouldFindIncludedFiles)
{
    TempTree t;
    std::string local = t.file("src/local.h");
    std::string both = t.file("src/both.h");
    t.file("include/both.h");
    std::string projectHeader = t.file("include/proj/api.h");
    std::string srcDir = t.root + "/src";
    auto dirs = defaultIncludeDirs(srcDir);

    // Quoted includes look next to the including file first...
    EXPECT_EQ(findIncludeFile({"local.h", false}, srcDir, dirs), local);
    EXPECT_EQ(findIncludeFile({"both.h", false}, srcDir, dirs), both);
    // ...then in the search directories, like angled ones.
    EXPECT_EQ(findIncludeFile({"proj/api.h", false}, srcDir, dirs), projectHeader);
    EXPECT_EQ(findIncludeFile({"proj/api.h", true}, srcDir, dirs), projectHeader);
    // Angled includes don't look next to the including file (here, 'src'
    // is not among the search directories).
    EXPECT_EQ(findIncludeFile({"local.h", true}, srcDir, {t.root + "/include"}), "");
    EXPECT_EQ(findIncludeFile({"missing.h", false}, srcDir, dirs), "");
    // Absolute paths.
    EXPECT_EQ(findIncludeFile({local, false}, "/nowhere", {}), local);
}

TEST(Includes, ShouldListAncestorsBeforeSystemDirs)
{
    auto dirs = defaultIncludeDirs("/a/b/");
    ASSERT_GE(dirs.size(), 6u);
    EXPECT_EQ(dirs[0], "/a/b");
    EXPECT_EQ(dirs[1], "/a/b/include");
    EXPECT_EQ(dirs[2], "/a");
    EXPECT_EQ(dirs[3], "/a/include");
    EXPECT_EQ(dirs[4], "/");
    EXPECT_EQ(dirs[5], "/include");
    EXPECT_EQ(dirs[6], "/usr/local/include");
}

} // namespace turbo
