#define Uses_TPoint
#define Uses_TRect
#include <tvision/tv.h>

#include <test/test.h>
#include <turbo/turbo.h>
#include <turbo/lsp/client.h>
#include <turbo/lsp/docsync.h>
#include <turbo/lsp/hover.h>
#include <turbo/lsp/completion.h>
#include <turbo/lsp/textedit.h>
#include <turbo/lsp/jsonrpc.h>
#include <turbo/lsp/process.h>
#include <turbo/lsp/protocol.h>

#include <chrono>
#include <thread>

namespace turbo {
namespace lsp {

/////////////////////////////////////////////////////////////////////////
// Framing

static std::vector<std::string> feedAll(MessageReader &reader, std::string_view data, bool *ok = nullptr)
{
    std::vector<std::string> messages;
    bool result = reader.feed(data, [&] (std::string body) {
        messages.push_back(std::move(body));
    });
    if (ok)
        *ok = result;
    return messages;
}

TEST(LspFraming, ShouldRoundTripMessages)
{
    MessageReader reader;
    auto messages = feedAll(reader, frameMessage("{\"a\":1}") + frameMessage("") + frameMessage("ñ€😀"));
    std::vector<std::string> expected {"{\"a\":1}", "", "ñ€😀"};
    EXPECT_EQ(messages, expected);
}

TEST(LspFraming, ShouldHandleDataSplitAtAnyPoint)
{
    std::string stream = frameMessage("first") + frameMessage("second message");
    MessageReader reader;
    std::vector<std::string> messages;
    for (char c : stream)
        for (auto &m : feedAll(reader, std::string_view(&c, 1)))
            messages.push_back(m);
    std::vector<std::string> expected {"first", "second message"};
    EXPECT_EQ(messages, expected);
}

TEST(LspFraming, ShouldAcceptOtherHeadersAndAnyCase)
{
    MessageReader reader;
    auto messages = feedAll(reader,
        "content-length: 2\r\nContent-Type: application/vscode-jsonrpc; charset=utf-8\r\n\r\n{}");
    ASSERT_EQ(messages.size(), 1u);
    EXPECT_EQ(messages[0], "{}");
}

TEST(LspFraming, ShouldRejectMalformedHeaders)
{
    for (std::string_view bad : {
             "Content-Length: abc\r\n\r\n",
             "No colon here\r\n\r\n",
             "Content-Type: x\r\n\r\n", // No Content-Length.
         })
    {
        MessageReader reader;
        bool ok = true;
        feedAll(reader, bad, &ok);
        EXPECT_FALSE(ok) << bad;
    }
}

/////////////////////////////////////////////////////////////////////////
// URIs and encodings

TEST(LspProtocol, ShouldConvertPathsToUris)
{
    EXPECT_EQ(pathToUri("/home/user/a.cc"), "file:///home/user/a.cc");
    EXPECT_EQ(pathToUri("/a b/c#d%e"), "file:///a%20b/c%23d%25e");
    EXPECT_EQ(pathToUri("/ñ"), "file:///%C3%B1");
}

TEST(LspProtocol, ShouldConvertUrisToPaths)
{
    EXPECT_EQ(uriToPath("file:///a%20b/c%23d%25e"), "/a b/c#d%e");
    EXPECT_EQ(uriToPath("file:///%c3%b1"), "/ñ");
    EXPECT_EQ(uriToPath("file://localhost/etc/hosts"), "/etc/hosts");
    EXPECT_EQ(uriToPath("file:///incomplete%2"), "/incomplete%2");
    EXPECT_EQ(uriToPath("https://example.com/a"), "");
    for (const char *path : {"/tmp/x y/z.rs", "/ñ/€/😀.py", "/100%/a+b"})
        EXPECT_EQ(uriToPath(pathToUri(path)), path);
}

TEST(LspProtocol, ShouldCountUtf16CodeUnits)
{
    EXPECT_EQ(utf16Length(""), 0u);
    EXPECT_EQ(utf16Length("abc"), 3u);
    EXPECT_EQ(utf16Length("ñ"), 1u);   // 2 bytes.
    EXPECT_EQ(utf16Length("€"), 1u);   // 3 bytes.
    EXPECT_EQ(utf16Length("😀"), 2u);  // 4 bytes: a surrogate pair.
    EXPECT_EQ(utf16Length("a😀b"), 4u);
}

TEST(LspProtocol, ShouldFindUtf8OffsetsOfUtf16Positions)
{
    std::string_view s = "a😀ñb";
    EXPECT_EQ(utf8Offset(s, 0), 0u);
    EXPECT_EQ(utf8Offset(s, 1), 1u);
    EXPECT_EQ(utf8Offset(s, 2), 1u); // Middle of the surrogate pair: not split.
    EXPECT_EQ(utf8Offset(s, 3), 5u);
    EXPECT_EQ(utf8Offset(s, 4), 7u);
    EXPECT_EQ(utf8Offset(s, 5), 8u);
    EXPECT_EQ(utf8Offset(s, 99), 8u); // Clamped.
}

/////////////////////////////////////////////////////////////////////////
// Locations and symbols

TEST(LspProtocol, ShouldParseLocations)
{
    EXPECT_TRUE(parseLocations(nullptr).empty());
    EXPECT_TRUE(parseLocations(json::array()).empty());

    auto single = parseLocations(json::parse(R"j({
        "uri": "file:///a.cc",
        "range": {"start": {"line": 1, "character": 2}, "end": {"line": 1, "character": 5}}
    })j"));
    ASSERT_EQ(single.size(), 1u);
    EXPECT_EQ(single[0].uri, "file:///a.cc");
    EXPECT_EQ(single[0].start.line, 1);
    EXPECT_EQ(single[0].start.character, 2);
    EXPECT_EQ(single[0].end.character, 5);

    // 'LocationLink's prefer the selection range. Invalid items are skipped.
    auto links = parseLocations(json::parse(R"j([
        {"targetUri": "file:///b.rs",
         "targetRange": {"start": {"line": 10, "character": 0}, "end": {"line": 20, "character": 1}},
         "targetSelectionRange": {"start": {"line": 12, "character": 4}, "end": {"line": 12, "character": 8}}},
        {"bogus": true},
        {"uri": "file:///c.py", "range": {"start": {"line": 3, "character": 0}, "end": {"line": 3, "character": 1}}}
    ])j"));
    ASSERT_EQ(links.size(), 2u);
    EXPECT_EQ(links[0].uri, "file:///b.rs");
    EXPECT_EQ(links[0].start.line, 12);
    EXPECT_EQ(links[0].start.character, 4);
    EXPECT_EQ(links[1].uri, "file:///c.py");
}

TEST(LspProtocol, ShouldFlattenDocumentSymbols)
{
    auto symbols = parseSymbols(json::parse(R"j([
        {"name": "ns", "kind": 3,
         "range": {"start": {"line": 0, "character": 0}, "end": {"line": 9, "character": 1}},
         "selectionRange": {"start": {"line": 0, "character": 10}, "end": {"line": 0, "character": 12}},
         "children": [
            {"name": "f", "detail": "void ()", "kind": 12,
             "range": {"start": {"line": 2, "character": 0}, "end": {"line": 4, "character": 1}},
             "selectionRange": {"start": {"line": 2, "character": 5}, "end": {"line": 2, "character": 6}}}
         ]},
        {"name": "g", "kind": 12,
         "range": {"start": {"line": 11, "character": 0}, "end": {"line": 11, "character": 9}}}
    ])j"), "file:///x.cc");
    ASSERT_EQ(symbols.size(), 3u);
    EXPECT_EQ(symbols[0].name, "ns");
    EXPECT_EQ(symbols[0].depth, 0);
    EXPECT_EQ(symbols[0].location.start.character, 10); // 'selectionRange'.
    EXPECT_EQ(symbols[1].name, "f");
    EXPECT_EQ(symbols[1].depth, 1);
    EXPECT_EQ(symbols[1].container, "ns");
    EXPECT_EQ(symbols[1].detail, "void ()");
    EXPECT_EQ(symbols[1].location.uri, "file:///x.cc");
    EXPECT_EQ(symbols[2].name, "g");
    EXPECT_EQ(symbols[2].location.start.line, 11); // No 'selectionRange'.
    EXPECT_STREQ(symbolKindName(symbols[0].kind), "Namespace");
    EXPECT_STREQ(symbolKindName(symbols[1].kind), "Function");
    EXPECT_STREQ(symbolKindName(0), "Symbol");
    EXPECT_STREQ(symbolKindName(99), "Symbol");
}

TEST(LspProtocol, ShouldParseSymbolInformation)
{
    auto symbols = parseSymbols(json::parse(R"j([
        {"name": "Foo", "kind": 5, "containerName": "mod",
         "location": {"uri": "file:///m.rs",
                      "range": {"start": {"line": 7, "character": 4}, "end": {"line": 7, "character": 7}}}},
        {"name": "bar", "kind": 12, "location": {"uri": "file:///n.py"}},
        {"name": "broken", "kind": 12, "location": {}}
    ])j"));
    ASSERT_EQ(symbols.size(), 2u);
    EXPECT_EQ(symbols[0].name, "Foo");
    EXPECT_EQ(symbols[0].container, "mod");
    EXPECT_EQ(symbols[0].location.uri, "file:///m.rs");
    EXPECT_EQ(symbols[0].location.start.line, 7);
    // 'WorkspaceSymbol' without a range.
    EXPECT_EQ(symbols[1].location.uri, "file:///n.py");
    EXPECT_EQ(symbols[1].location.start.line, 0);
}

/////////////////////////////////////////////////////////////////////////
// Hover and signature help

TEST(LspHover, ShouldConvertMarkdownToPlainText)
{
    EXPECT_EQ(markdownToPlain("### function `area`\n\n---\n→ `int`\nParameters:\n- `const Point & p`\n\n---\n```cpp\nint area(const Point &p)\n```"),
              "function area\n\n→ int\nParameters:\n- const Point & p\n\nint area(const Point &p)");
    EXPECT_EQ(markdownToPlain("**Bold** and *emphasis* and a_b and 2 * 3 and `a*b`"),
              "Bold and emphasis and a_b and 2 * 3 and a*b");
    EXPECT_EQ(markdownToPlain("See [the docs](https://example.com) for \\*details\\*."),
              "See the docs for *details*.");
    // Code blocks are kept verbatim, including Markdown-like characters.
    EXPECT_EQ(markdownToPlain("```rust\nfn f(x: *const u8) -> **T\n    # not a header\n```"),
              "fn f(x: *const u8) -> **T\n    # not a header");
    EXPECT_EQ(markdownToPlain("\n\n  \nonly\n\n\n\nlines\n\n"), "only\n\nlines");
    EXPECT_EQ(markdownToPlain(""), "");
}

TEST(LspHover, ShouldParseHoverContents)
{
    EXPECT_EQ(parseHover(nullptr), "");
    EXPECT_EQ(parseHover(json::parse(R"j({"contents": {"kind": "markdown", "value": "**x**: `int`"}})j")), "x: int");
    EXPECT_EQ(parseHover(json::parse(R"j({"contents": {"kind": "plaintext", "value": "a **b**"}})j")), "a **b**");
    // Deprecated 'MarkedString' forms.
    EXPECT_EQ(parseHover(json::parse(R"j({"contents": "*doc*"})j")), "doc");
    EXPECT_EQ(parseHover(json::parse(R"j({"contents": [{"language": "python", "value": "def f(**kw)"}, "", "Docs"]})j")),
              "def f(**kw)\n\nDocs");
}

TEST(LspHover, ShouldParseSignatureHelpWithStringLabels)
{
    auto help = parseSignatureHelp(json::parse(R"j({
        "signatures": [
            {"label": "int f(int a)"},
            {"label": "int f(int a, int b)", "documentation": "Adds.",
             "parameters": [{"label": "int a"}, {"label": "int b", "documentation": {"kind": "markdown", "value": "The `b`."}}]}
        ],
        "activeSignature": 1, "activeParameter": 1
    })j"), PositionEncoding::UTF16);
    ASSERT_TRUE(help);
    EXPECT_EQ(help->label, "int f(int a, int b)");
    EXPECT_EQ(help->label.substr(help->paramStart, help->paramEnd - help->paramStart), "int b");
    EXPECT_EQ(help->documentation, "The b.\n\nAdds.");
    EXPECT_EQ(help->index, 1);
    EXPECT_EQ(help->count, 2);
}

TEST(LspHover, ShouldParseSignatureHelpWithOffsetLabels)
{
    // "f(ñ: i32, 😀: i32)": in UTF-16, 'ñ' is 1 unit and '😀' is 2.
    auto j = json::parse(R"j({
        "signatures": [{"label": "f(ñ: i32, 😀: i32)", "activeParameter": 1,
                        "parameters": [{"label": [2, 8]}, {"label": [10, 17]}]}],
        "activeParameter": 0
    })j");
    auto help = parseSignatureHelp(j, PositionEncoding::UTF16);
    ASSERT_TRUE(help);
    // The signature's own 'activeParameter' wins.
    EXPECT_EQ(help->label.substr(help->paramStart, help->paramEnd - help->paramStart), "😀: i32");
    // The same offsets in UTF-8 are byte offsets.
    j["signatures"][0]["parameters"][1]["label"] = {11, 20};
    help = parseSignatureHelp(j, PositionEncoding::UTF8);
    ASSERT_TRUE(help);
    EXPECT_EQ(help->label.substr(help->paramStart, help->paramEnd - help->paramStart), "😀: i32");
}

TEST(LspHover, ShouldRejectEmptySignatureHelp)
{
    EXPECT_FALSE(parseSignatureHelp(nullptr, PositionEncoding::UTF8));
    EXPECT_FALSE(parseSignatureHelp(json::parse(R"j({"signatures": []})j"), PositionEncoding::UTF8));
    // Out-of-range indices are tolerated.
    auto help = parseSignatureHelp(json::parse(R"j({"signatures": [{"label": "g()", "parameters": []}],
                                                    "activeSignature": 7, "activeParameter": 3})j"),
                                   PositionEncoding::UTF8);
    ASSERT_TRUE(help);
    EXPECT_EQ(help->label, "g()");
    EXPECT_EQ(help->paramStart, help->paramEnd);
}

/////////////////////////////////////////////////////////////////////////
// Positions in a Scintilla document

struct ScintillaDoc
{
    TScintilla &scintilla {createScintilla()};

    ScintillaDoc(std::string_view text)
    {
        call(scintilla, SCI_SETTEXT, 0U, (sptr_t) std::string(text).c_str());
    }

    ~ScintillaDoc()
    {
        destroyScintilla(scintilla);
    }
};

TEST(LspProtocol, ShouldConvertPositionsInBothEncodings)
{
    ScintillaDoc doc {"ab\nx😀y\n"};
    auto &sc = doc.scintilla;
    // Byte offset of 'y' is 3 + 1 + 4 = 8.
    Position utf8 = toLsp(sc, 8, PositionEncoding::UTF8);
    EXPECT_EQ(utf8.line, 1);
    EXPECT_EQ(utf8.character, 5);
    Position utf16 = toLsp(sc, 8, PositionEncoding::UTF16);
    EXPECT_EQ(utf16.line, 1);
    EXPECT_EQ(utf16.character, 3);
    EXPECT_EQ(fromLsp(sc, utf8, PositionEncoding::UTF8), 8);
    EXPECT_EQ(fromLsp(sc, utf16, PositionEncoding::UTF16), 8);
}

TEST(LspProtocol, ShouldClampOutOfRangePositions)
{
    ScintillaDoc doc {"ab\ncd"};
    auto &sc = doc.scintilla;
    EXPECT_EQ(fromLsp(sc, {0, 99}, PositionEncoding::UTF8), 2);  // End of line 0.
    EXPECT_EQ(fromLsp(sc, {0, 99}, PositionEncoding::UTF16), 2);
    EXPECT_EQ(fromLsp(sc, {9, 0}, PositionEncoding::UTF8), 5);   // End of document.
    EXPECT_EQ(fromLsp(sc, {-1, 0}, PositionEncoding::UTF8), 0);
}

/////////////////////////////////////////////////////////////////////////
// Completion and text edits

TEST(LspCompletion, ShouldParseCompletionItems)
{
    auto list = parseCompletion(json::parse(R"j([
        {"label": "area", "kind": 3, "detail": "int (const Point &)", "insertText": "area"},
        {"label": " x", "filterText": "x", "sortText": "1",
         "textEdit": {"range": {"start": {"line": 2, "character": 6}, "end": {"line": 2, "character": 7}}, "newText": "x"}},
        {"label": "push", "insertTextFormat": 2,
         "textEdit": {"insert": {"start": {"line": 1, "character": 2}, "end": {"line": 1, "character": 4}},
                      "replace": {"start": {"line": 1, "character": 2}, "end": {"line": 1, "character": 9}},
                      "newText": "push(${1:value})"},
         "labelDetails": {"detail": "(value)", "description": "Vec<T>"},
         "additionalTextEdits": [{"range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
                                  "newText": "use std::vec::Vec;\n"}],
         "command": {"title": "", "command": "editor.action.triggerParameterHints"}},
        {"kind": 1}
    ])j"));
    EXPECT_FALSE(list.isIncomplete);
    ASSERT_EQ(list.items.size(), 3u); // Items without a label are skipped.
    auto &a = list.items[0];
    EXPECT_EQ(a.label, "area");
    EXPECT_EQ(a.newText, "area");
    EXPECT_EQ(a.filterText, "area");
    EXPECT_EQ(a.sortText, "area");
    EXPECT_FALSE(a.hasRange);
    EXPECT_STREQ(completionKindName(a.kind), "fn");
    auto &x = list.items[1];
    EXPECT_EQ(x.filterText, "x");
    EXPECT_TRUE(x.hasRange);
    EXPECT_EQ(x.rangeStart.character, 6);
    EXPECT_EQ(x.rangeEnd.character, 7);
    auto &push = list.items[2];
    EXPECT_TRUE(push.isSnippet);
    EXPECT_EQ(push.newText, "push(${1:value})");
    EXPECT_EQ(push.rangeEnd.character, 4); // The insert range.
    EXPECT_EQ(push.detail, "(value) Vec<T>");
    ASSERT_EQ(push.additionalEdits.size(), 1u);
    EXPECT_EQ(push.additionalEdits[0].newText, "use std::vec::Vec;\n");
    EXPECT_EQ(push.command, "editor.action.triggerParameterHints");
}

TEST(LspCompletion, ShouldApplyItemDefaults)
{
    auto list = parseCompletion(json::parse(R"j({
        "isIncomplete": true,
        "itemDefaults": {"insertTextFormat": 2,
                         "editRange": {"insert": {"start": {"line": 3, "character": 1}, "end": {"line": 3, "character": 2}},
                                       "replace": {"start": {"line": 3, "character": 1}, "end": {"line": 3, "character": 5}}}},
        "items": [{"label": "foo", "textEditText": "foo($0)"}, {"label": "bar", "insertTextFormat": 1}]
    })j"));
    EXPECT_TRUE(list.isIncomplete);
    ASSERT_EQ(list.items.size(), 2u);
    EXPECT_TRUE(list.items[0].isSnippet);
    EXPECT_EQ(list.items[0].newText, "foo($0)");
    EXPECT_TRUE(list.items[0].hasRange);
    EXPECT_EQ(list.items[0].rangeEnd.character, 2);
    EXPECT_FALSE(list.items[1].isSnippet); // The item's own format wins.
    EXPECT_EQ(list.items[1].newText, "bar");
    EXPECT_TRUE(parseCompletion(nullptr).items.empty());
}

TEST(LspCompletion, ShouldConvertSnippetsToText)
{
    size_t a, b;
    EXPECT_EQ(snippetToText("plain", &a, &b), "plain");
    EXPECT_EQ(a, 5u); EXPECT_EQ(b, 5u); // No tab stops: at the end.
    EXPECT_EQ(snippetToText("f(${1:x}, ${2:y})$0", &a, &b), "f(x, y)");
    EXPECT_EQ(a, 2u); EXPECT_EQ(b, 3u); // '${1:x}' is selected.
    EXPECT_EQ(snippetToText("g($2, $1)", &a, &b), "g(, )");
    EXPECT_EQ(a, 4u); EXPECT_EQ(b, 4u); // '$1' comes first, even if later.
    EXPECT_EQ(snippetToText("h($0)", &a, &b), "h()");
    EXPECT_EQ(a, 2u);
    EXPECT_EQ(snippetToText("${1:outer ${2:inner}} end"), "outer inner end");
    EXPECT_EQ(snippetToText("${1|one,two,three|}!", &a, &b), "one!");
    EXPECT_EQ(a, 0u); EXPECT_EQ(b, 3u);
    EXPECT_EQ(snippetToText("cost: \\$5 \\} ${TM_FILENAME:file} $UNKNOWN."), "cost: $5 } file .");
    EXPECT_EQ(snippetToText("${notvalid"), "${notvalid");
    EXPECT_EQ(snippetToText("ends with $"), "ends with $");
}

TEST(LspCompletion, ShouldRankFuzzyMatches)
{
    EXPECT_EQ(fuzzyScore("xyz", "area"), -1);
    EXPECT_EQ(fuzzyScore("", "anything"), 0);
    EXPECT_GE(fuzzyScore("ar", "area"), 0);
    EXPECT_GE(fuzzyScore("AR", "area"), 0); // Case-insensitive.
    // Prefix > word start > anywhere.
    EXPECT_GT(fuzzyScore("ar", "area"), fuzzyScore("ar", "squareArea"));
    EXPECT_GT(fuzzyScore("sa", "squareArea"), fuzzyScore("sa", "baseball"));
    EXPECT_GT(fuzzyScore("gtv", "getValue"), fuzzyScore("gtv", "gotovalues"));
    // Shorter wins ties.
    EXPECT_GT(fuzzyScore("push", "push"), fuzzyScore("push", "push_back_all"));
}

TEST(LspTextEdit, ShouldApplyEditsAsOneUndoAction)
{
    ScintillaDoc doc {"int a;\nint b;\n"};
    auto &sc = doc.scintilla;
    call(sc, SCI_EMPTYUNDOBUFFER, 0U, 0U);
    // Positions refer to the original text, in any order.
    applyTextEdits(sc, parseTextEdits(json::parse(R"j([
        {"range": {"start": {"line": 1, "character": 4}, "end": {"line": 1, "character": 5}}, "newText": "beta"},
        {"range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}}, "newText": "#include <x>\n"},
        {"range": {"start": {"line": 0, "character": 4}, "end": {"line": 0, "character": 5}}, "newText": "alpha"},
        {"range": {"start": {"line": 2, "character": 0}, "end": {"line": 2, "character": 0}}, "newText": "// end\n"}
    ])j")), PositionEncoding::UTF8);
    EXPECT_EQ(getText(sc), "#include <x>\nint alpha;\nint beta;\n// end\n");
    call(sc, SCI_UNDO, 0U, 0U);
    EXPECT_EQ(getText(sc), "int a;\nint b;\n");
    EXPECT_FALSE(call(sc, SCI_CANUNDO, 0U, 0U));
}

TEST(LspTextEdit, ShouldParseWorkspaceEdits)
{
    auto fromChanges = parseWorkspaceEdit(json::parse(R"j({"changes": {
        "file:///a.cc": [{"range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 1}}, "newText": "x"}],
        "file:///b.cc": []
    }})j"));
    EXPECT_FALSE(fromChanges.hasResourceOperations);
    ASSERT_EQ(fromChanges.documents.size(), 2u);
    EXPECT_EQ(fromChanges.documents[0].uri, "file:///a.cc");
    EXPECT_FALSE(fromChanges.documents[0].version);
    EXPECT_EQ(fromChanges.documents[0].edits.size(), 1u);

    // 'documentChanges' wins over 'changes'.
    auto fromDocumentChanges = parseWorkspaceEdit(json::parse(R"j({
        "changes": {"file:///ignored.cc": []},
        "documentChanges": [
            {"textDocument": {"uri": "file:///a.rs", "version": 7},
             "edits": [{"range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 3}},
                        "newText": "new", "annotationId": "rename"}]},
            {"textDocument": {"uri": "file:///b.rs", "version": null}, "edits": []},
            {"kind": "rename", "oldUri": "file:///c.rs", "newUri": "file:///d.rs"}
        ]
    })j"));
    EXPECT_TRUE(fromDocumentChanges.hasResourceOperations);
    ASSERT_EQ(fromDocumentChanges.documents.size(), 2u);
    EXPECT_EQ(fromDocumentChanges.documents[0].uri, "file:///a.rs");
    EXPECT_EQ(fromDocumentChanges.documents[0].version, 7);
    ASSERT_EQ(fromDocumentChanges.documents[0].edits.size(), 1u);
    EXPECT_EQ(fromDocumentChanges.documents[0].edits[0].newText, "new");
    EXPECT_FALSE(fromDocumentChanges.documents[1].version);

    EXPECT_TRUE(parseWorkspaceEdit(nullptr).documents.empty());
}

/////////////////////////////////////////////////////////////////////////
// Document synchronization

// Applies LSP 'contentChanges' to 'text', as a server would.
static void applyChanges(std::string &text, const json &changes, PositionEncoding enc)
{
    auto offsetOf = [&] (Position p) {
        size_t lineStart = 0;
        for (int i = 0; i < p.line; ++i)
            lineStart = text.find('\n', lineStart) + 1;
        size_t lineEnd = std::min(text.find('\n', lineStart), text.size());
        std::string_view line = std::string_view(text).substr(lineStart, lineEnd - lineStart);
        size_t col = enc == PositionEncoding::UTF8 ? (size_t) p.character : utf8Offset(line, p.character);
        return lineStart + col;
    };
    for (auto &change : changes)
    {
        if (!change.contains("range"))
        {
            text = change["text"];
            continue;
        }
        size_t start = offsetOf(positionFromJson(change["range"]["start"]));
        size_t end = offsetOf(positionFromJson(change["range"]["end"]));
        text.replace(start, end - start, change["text"].get<std::string>());
    }
}

struct SyncedDoc : TScintillaParent
{
    ScintillaDoc doc;
    DocumentSync sync;
    PositionEncoding enc;
    std::string mirror; // What the server would see.

    SyncedDoc(std::string_view text, PositionEncoding aEnc) :
        doc(text),
        enc(aEnc),
        mirror(text)
    {
        setParent(doc.scintilla, this);
    }

    ~SyncedDoc()
    {
        setParent(doc.scintilla, nullptr);
    }

    TPoint getEditorSize() noexcept override { return {80, 25}; }
    void invalidate(TRect) noexcept override {}
    void setVerticalScrollPos(int, int) noexcept override {}
    void setHorizontalScrollPos(int, int) noexcept override {}
    void handleNotification(const SCNotification &scn) override
    {
        sync.handleModification(doc.scintilla, scn, enc);
    }

    // Sends the pending changes to the mirror and checks it is in sync.
    void flush(SyncKind kind = SyncKind::Incremental)
    {
        int version = sync.version;
        applyChanges(mirror, sync.takeChanges(doc.scintilla, kind), enc);
        EXPECT_EQ(sync.version, version + 1);
        EXPECT_FALSE(sync.hasChanges());
        EXPECT_EQ(mirror, getText(doc.scintilla));
    }

    sptr_t operator()(unsigned int msg, uptr_t w = 0, sptr_t l = 0)
    {
        return call(doc.scintilla, msg, w, l);
    }
};

class LspDocSync : public ::testing::TestWithParam<PositionEncoding> {};

TEST_P(LspDocSync, ShouldKeepServerTextInSync)
{
    SyncedDoc d {"line one\nsecond 😀 line\nñ€ third\n", GetParam()};
    // Insertions.
    d(SCI_INSERTTEXT, 0, (sptr_t) "// header\n");
    d(SCI_INSERTTEXT, 18, (sptr_t) "X");
    d.flush();
    // Deletions, including one across lines and multi-byte characters.
    // Like in real editing, they start and end at character boundaries.
    auto pos = [&] (std::string_view s) {
        return (sptr_t) getText(d.doc.scintilla).find(s);
    };
    d(SCI_DELETERANGE, pos("der"), pos("one") - pos("der"));
    d(SCI_DELETERANGE, pos(" line"), pos("€") - pos(" line"));
    d.flush();
    // Replacing the selection (a deletion followed by an insertion).
    d(SCI_SETSEL, 2, 9);
    d(SCI_REPLACESEL, 0, (sptr_t) "€€\n😀");
    d.flush();
    // Undo and redo.
    d(SCI_UNDO);
    d(SCI_UNDO);
    d.flush();
    d(SCI_REDO);
    d.flush();
    // Everything.
    d(SCI_SELECTALL);
    d(SCI_REPLACESEL, 0, (sptr_t) "");
    d(SCI_INSERTTEXT, 0, (sptr_t) "new\ncontent😀");
    d.flush();
}

TEST_P(LspDocSync, ShouldSendFullTextWhenRequested)
{
    SyncedDoc d {"abc", GetParam()};
    d(SCI_INSERTTEXT, 1, (sptr_t) "😀");
    d.flush(SyncKind::Full);
}

INSTANTIATE_TEST_SUITE_P(Encodings, LspDocSync,
                         ::testing::Values(PositionEncoding::UTF8, PositionEncoding::UTF16));

TEST(LspDocSync, ShouldReadSyncKindFromCapabilities)
{
    EXPECT_EQ(getSyncKind(json::object()), SyncKind::None);
    EXPECT_EQ(getSyncKind({{"textDocumentSync", 1}}), SyncKind::Full);
    EXPECT_EQ(getSyncKind({{"textDocumentSync", {{"change", 2}}}}), SyncKind::Incremental);
    EXPECT_EQ(getSyncKind({{"textDocumentSync", {{"openClose", true}}}}), SyncKind::None);
}

/////////////////////////////////////////////////////////////////////////
// Processes and clients

template <class Pred>
static bool waitUntil(Pred &&pred, int timeoutMs = 10000)
{
    using namespace std::chrono;
    auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    while (!pred())
    {
        if (steady_clock::now() > deadline)
            return false;
        std::this_thread::sleep_for(milliseconds(10));
    }
    return true;
}

TEST(LspProcess, ShouldCancelBlockingReads)
{
    std::string error;
    auto p = Process::spawn({"/bin/sh", "-c", "sleep 30"}, "", error);
    ASSERT_TRUE(p) << error;
    ssize_t result = 0;
    std::thread reader([&] {
        char buf[16];
        result = p->readStdout(buf, sizeof(buf));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    auto start = std::chrono::steady_clock::now();
    p->cancelReads();
    reader.join();
    EXPECT_EQ(result, -1);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1));
    p->terminate(500);
    EXPECT_TRUE(p->exited());
}

TEST(LspProcess, ShouldReportMissingExecutables)
{
    std::string error;
    auto p = Process::spawn({"turbo-test-no-such-server"}, "", error);
    EXPECT_FALSE(p);
    EXPECT_NE(error.find("not found"), std::string::npos) << error;
}

static std::string fakeServerPath()
{
    std::string file = __FILE__; // .../test/turbo-core/lsp.test.cc
    auto testDir = file.substr(0, file.rfind('/', file.rfind('/') - 1));
    return testDir + "/lsp/fake-server.py";
}

static std::unique_ptr<Client> startFakeServer(std::vector<std::string> extraArgs = {})
{
    Client::Options opts;
    opts.name = "fake";
    opts.command = {"python3", fakeServerPath()};
    for (auto &arg : extraArgs)
        opts.command.push_back(arg);
    opts.rootPath = "/tmp";
    opts.wakeUp = [] {};
    std::string error;
    auto client = Client::start(std::move(opts), error);
    EXPECT_TRUE(client) << error;
    return client;
}

TEST(LspClient, ShouldCompleteTheWholeLifecycle)
{
    auto client = startFakeServer();
    ASSERT_TRUE(client);
    bool initialized = false;
    bool configOk = false;
    std::vector<std::string> logs;
    json echo, failure;
    client->onInitialized = [&] { initialized = true; };
    client->onLog = [&] (const std::string &line) { logs.push_back(line); };
    client->onNotification = [&] (const std::string &method, const json &params) {
        if (method == "test/configOk")
            configOk = params.value("ok", false);
    };
    // Sent before initialization: they must be queued until then.
    EXPECT_EQ(client->state(), Client::State::Initializing);
    client->request("test/echo", {{"x", 1}}, [&] (const json &result, const json &) { echo = result; });
    client->request("test/fail", json::object(), [&] (const json &, const json &error) { failure = error; });

    ASSERT_TRUE(waitUntil([&] {
        client->processIncoming();
        return initialized && configOk && !echo.is_null() && !failure.is_null();
    }));
    EXPECT_EQ(client->state(), Client::State::Running);
    EXPECT_EQ(client->positionEncoding(), PositionEncoding::UTF8);
    EXPECT_EQ(getSyncKind(client->capabilities()), SyncKind::Incremental);
    EXPECT_EQ(echo.value("x", 0), 1);
    EXPECT_TRUE(echo.value("orderOk", false));
    EXPECT_EQ(failure.value("code", 0), -1);
    EXPECT_TRUE(waitUntil([&] {
        client->processIncoming();
        return std::find(logs.begin(), logs.end(), "fake server ready") != logs.end();
    }));

    auto start = std::chrono::steady_clock::now();
    client->stop(2000);
    EXPECT_EQ(client->state(), Client::State::Exited);
    // The server exits on its own after 'exit', so there is no timeout.
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(1500));
}

TEST(LspClient, ShouldFailPendingRequestsWhenTheServerCrashes)
{
    auto client = startFakeServer({"--crash-after-init"});
    ASSERT_TRUE(client);
    bool exited = false;
    json error;
    client->onExit = [&] { exited = true; };
    client->request("test/hang", json::object(), [&] (const json &, const json &e) { error = e; });
    ASSERT_TRUE(waitUntil([&] {
        client->processIncoming();
        return exited;
    }));
    EXPECT_EQ(client->state(), Client::State::Exited);
    EXPECT_FALSE(error.is_null());
    client->stop(500); // Must not block or crash.
}

} // namespace lsp
} // namespace turbo
