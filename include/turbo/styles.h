#ifndef TURBO_STYLES_H
#define TURBO_STYLES_H

#define Uses_TColorAttr
#include <tvision/tv.h>
#include <turbo/scintilla.h>

namespace turbo {

struct Language
{
    TStringView lineComment {};
    TStringView blockCommentOpen {};
    TStringView blockCommentClose {};

    constexpr bool hasLineComments() const
    {
        return !lineComment.empty();
    }

    constexpr bool hasBlockComments() const
    {
        return !blockCommentOpen.empty() && !blockCommentClose.empty();
    }

    static const Language
        CPP,
        Makefile,
        Asm,
        JavaScript,
        Rust,
        Python,
        Bash,
        Diff,
        JSON,
        HTML,
        XML,
        VB,
        Perl,
        Batch,
        LaTex,
        Lua,
        Ada,
        Lisp,
        Ruby,
        Tcl,
        VBScript,
        MATLAB,
        CSS,
        YAML,
        Erlang,
        Smalltalk,
        Markdown,
        Properties,
        CSharp,
        Basic,
        Pascal,
        SQL,
        Go,
        PHP;
};

enum TextStyle : uchar
{
    sNormal,
    sSelection,
    sWhitespace,
    sCtrlChar,
    sLineNums,
    sKeyword1,
    sKeyword2,
    sMisc,
    sPreprocessor,
    sOperator,
    sComment,
    sStringLiteral,
    sCharLiteral,
    sNumberLiteral,
    sEscapeSequence,
    sError,
    sBraceMatch,
    sReplaceHighlight,
    sDiagError,
    sDiagWarning,
    sDiagInfo,
    TextStyleCount,
};

using ColorScheme = TColorAttr[TextStyleCount];

// Returns a color attribute such that:
// * The foreground is taken from 'from' if it is not default, and from 'into' otherwise.
// * The background is taken from 'from' if it is not default, and from 'into' otherwise.
// * The style is taken from 'from'.
TColorAttr coalesce(TColorAttr from, TColorAttr into);

inline TColorAttr normalize(const ColorScheme &scheme, TextStyle index)
{
    return coalesce(scheme[index], scheme[sNormal]);
}

extern const ColorScheme schemeDefault;
extern const ColorScheme schemeLightPlus;
extern const ColorScheme schemeEmacs;
extern const ColorScheme schemeTurboCpp;

// The 16 colors of the IBM PC (CGA/EGA/VGA text mode), as used by Borland's
// Turbo C++, in their exact RGB values. 'cgaColor' converts a BIOS color
// attribute (background in the high nibble) into a 24-bit color attribute,
// so that it looks the same whatever the terminal's palette.
namespace cga {

constexpr uint32_t palette[16] =
{
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

constexpr TColorRGB color(uchar index) { return TColorRGB(palette[index & 0xF]); }
constexpr TColorAttr attr(uchar biosAttr) { return {color(biosAttr), color(biosAttr >> 4)}; }

} // namespace cga

struct LexerSettings
{
    struct StyleMapping { uchar id; TextStyle style; };
    struct KeywordMapping { uchar id; const char *keywords; };
    struct PropertyMapping { const char *name, *value; };

    int id;
    TSpan<const StyleMapping> styles;
    TSpan<const KeywordMapping> keywords;
    TSpan<const PropertyMapping> properties;
};

const Language *detectFileLanguage(const char *filePath);
const LexerSettings *findBuiltInLexer(const Language *language);

} // namespace turbo

#endif
