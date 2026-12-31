#include "editor/Theme.h"

#include <utility>
#include <vector>

#include <wx/settings.h>
#include <wx/stc/stc.h>

namespace zen {
namespace {

enum class Token {
    Comment, Keyword, Type, String, Number, Operator, Preproc, Function, Tag,
    Attribute, Variable, Heading, Link, Added, Removed, Error
};
using StyleList = std::vector<std::pair<int, Token>>;

struct Palette {
    unsigned long bg, fg, gutterBg, gutterFg, selection, caretLine, brace;
    unsigned long tokens[16]; // in Token order
};

const Palette kLight = {
    0xFFFFFF, 0x000000, 0xF6F8FA, 0x8C959F, 0xCCE3FF, 0xF3F6F9, 0xD7E8C8,
    {0x6A737D, 0xCF222E, 0x8250DF, 0x0A3069, 0x0550AE, 0x24292F, 0x953800, 0x6639BA,
     0x116329, 0x0550AE, 0x953800, 0x0550AE, 0x0969DA, 0x116329, 0x82071E, 0xCF222E}};

const Palette kDark = {
    0x1E1F22, 0xD4D7DD, 0x232428, 0x6B7078, 0x2F4F75, 0x27292E, 0x3E5A3A,
    {0x7F8C98, 0xFF7B72, 0xD2A8FF, 0xA5D6FF, 0x79C0FF, 0xC9D1D9, 0xFFA657, 0xD2A8FF,
     0x7EE787, 0x79C0FF, 0xFFA657, 0x79C0FF, 0x58A6FF, 0x7EE787, 0xFF9C9C, 0xFF7B72}};

wxColour rgb(unsigned long v) { return wxColour((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); }

const StyleList kCpp = {
    {wxSTC_C_COMMENT, Token::Comment},
    {wxSTC_C_COMMENTLINE, Token::Comment},
    {wxSTC_C_COMMENTDOC, Token::Comment},
    {wxSTC_C_COMMENTLINEDOC, Token::Comment},
    {wxSTC_C_PREPROCESSORCOMMENT, Token::Comment},
    {wxSTC_C_PREPROCESSORCOMMENTDOC, Token::Comment},
    {wxSTC_C_WORD, Token::Keyword},
    {wxSTC_C_WORD2, Token::Type},
    {wxSTC_C_GLOBALCLASS, Token::Type},
    {wxSTC_C_NUMBER, Token::Number},
    {wxSTC_C_UUID, Token::Number},
    {wxSTC_C_USERLITERAL, Token::Number},
    {wxSTC_C_STRING, Token::String},
    {wxSTC_C_CHARACTER, Token::String},
    {wxSTC_C_VERBATIM, Token::String},
    {wxSTC_C_STRINGRAW, Token::String},
    {wxSTC_C_TRIPLEVERBATIM, Token::String},
    {wxSTC_C_HASHQUOTEDSTRING, Token::String},
    {wxSTC_C_REGEX, Token::String},
    {wxSTC_C_ESCAPESEQUENCE, Token::String},
    {wxSTC_C_STRINGEOL, Token::String},
    {wxSTC_C_PREPROCESSOR, Token::Preproc},
    {wxSTC_C_OPERATOR, Token::Operator}};

const StyleList kPython = {
    {wxSTC_P_COMMENTLINE, Token::Comment},
    {wxSTC_P_COMMENTBLOCK, Token::Comment},
    {wxSTC_P_WORD, Token::Keyword},
    {wxSTC_P_WORD2, Token::Type},
    {wxSTC_P_NUMBER, Token::Number},
    {wxSTC_P_STRING, Token::String},
    {wxSTC_P_CHARACTER, Token::String},
    {wxSTC_P_TRIPLE, Token::String},
    {wxSTC_P_TRIPLEDOUBLE, Token::String},
    {wxSTC_P_FSTRING, Token::String},
    {wxSTC_P_FCHARACTER, Token::String},
    {wxSTC_P_FTRIPLE, Token::String},
    {wxSTC_P_FTRIPLEDOUBLE, Token::String},
    {wxSTC_P_STRINGEOL, Token::String},
    {wxSTC_P_CLASSNAME, Token::Function},
    {wxSTC_P_DEFNAME, Token::Function},
    {wxSTC_P_DECORATOR, Token::Preproc},
    {wxSTC_P_OPERATOR, Token::Operator}};

const StyleList kRust = {
    {wxSTC_RUST_COMMENTBLOCK, Token::Comment},
    {wxSTC_RUST_COMMENTLINE, Token::Comment},
    {wxSTC_RUST_COMMENTBLOCKDOC, Token::Comment},
    {wxSTC_RUST_COMMENTLINEDOC, Token::Comment},
    {wxSTC_RUST_WORD, Token::Keyword},
    {wxSTC_RUST_WORD2, Token::Type},
    {wxSTC_RUST_NUMBER, Token::Number},
    {wxSTC_RUST_STRING, Token::String},
    {wxSTC_RUST_STRINGR, Token::String},
    {wxSTC_RUST_CHARACTER, Token::String},
    {wxSTC_RUST_BYTESTRING, Token::String},
    {wxSTC_RUST_BYTESTRINGR, Token::String},
    {wxSTC_RUST_BYTECHARACTER, Token::String},
    {wxSTC_RUST_CSTRING, Token::String},
    {wxSTC_RUST_CSTRINGR, Token::String},
    {wxSTC_RUST_MACRO, Token::Preproc},
    {wxSTC_RUST_LIFETIME, Token::Variable},
    {wxSTC_RUST_OPERATOR, Token::Operator}};

const StyleList kHtml = {
    {wxSTC_H_TAG, Token::Tag},
    {wxSTC_H_TAGEND, Token::Tag},
    {wxSTC_H_TAGUNKNOWN, Token::Tag},
    {wxSTC_H_XMLSTART, Token::Tag},
    {wxSTC_H_XMLEND, Token::Tag},
    {wxSTC_H_ATTRIBUTE, Token::Attribute},
    {wxSTC_H_ATTRIBUTEUNKNOWN, Token::Attribute},
    {wxSTC_H_DOUBLESTRING, Token::String},
    {wxSTC_H_SINGLESTRING, Token::String},
    {wxSTC_HJ_DOUBLESTRING, Token::String},
    {wxSTC_HJ_SINGLESTRING, Token::String},
    {wxSTC_HJ_TEMPLATELITERAL, Token::String},
    {wxSTC_HJ_REGEX, Token::String},
    {wxSTC_HPHP_HSTRING, Token::String},
    {wxSTC_HPHP_SIMPLESTRING, Token::String},
    {wxSTC_H_NUMBER, Token::Number},
    {wxSTC_HJ_NUMBER, Token::Number},
    {wxSTC_HPHP_NUMBER, Token::Number},
    {wxSTC_H_COMMENT, Token::Comment},
    {wxSTC_H_XCCOMMENT, Token::Comment},
    {wxSTC_HJ_COMMENT, Token::Comment},
    {wxSTC_HJ_COMMENTLINE, Token::Comment},
    {wxSTC_HJ_COMMENTDOC, Token::Comment},
    {wxSTC_HPHP_COMMENT, Token::Comment},
    {wxSTC_HPHP_COMMENTLINE, Token::Comment},
    {wxSTC_HJ_KEYWORD, Token::Keyword},
    {wxSTC_HPHP_WORD, Token::Keyword},
    {wxSTC_HPHP_VARIABLE, Token::Variable},
    {wxSTC_HPHP_HSTRING_VARIABLE, Token::Variable},
    {wxSTC_HPHP_COMPLEX_VARIABLE, Token::Variable},
    {wxSTC_H_QUESTION, Token::Preproc},
    {wxSTC_H_ENTITY, Token::Preproc},
    {wxSTC_H_SGML_COMMAND, Token::Preproc},
    {wxSTC_HPHP_OPERATOR, Token::Operator},
    {wxSTC_HJ_SYMBOLS, Token::Operator}};

const StyleList kRuby = {
    {wxSTC_RB_COMMENTLINE, Token::Comment},
    {wxSTC_RB_POD, Token::Comment},
    {wxSTC_RB_WORD, Token::Keyword},
    {wxSTC_RB_WORD_DEMOTED, Token::Keyword},
    {wxSTC_RB_NUMBER, Token::Number},
    {wxSTC_RB_STRING, Token::String},
    {wxSTC_RB_CHARACTER, Token::String},
    {wxSTC_RB_REGEX, Token::String},
    {wxSTC_RB_BACKTICKS, Token::String},
    {wxSTC_RB_STRING_Q, Token::String},
    {wxSTC_RB_STRING_QQ, Token::String},
    {wxSTC_RB_STRING_QX, Token::String},
    {wxSTC_RB_STRING_QR, Token::String},
    {wxSTC_RB_STRING_QW, Token::String},
    {wxSTC_RB_HERE_Q, Token::String},
    {wxSTC_RB_HERE_QQ, Token::String},
    {wxSTC_RB_HERE_QX, Token::String},
    {wxSTC_RB_CLASSNAME, Token::Function},
    {wxSTC_RB_DEFNAME, Token::Function},
    {wxSTC_RB_MODULE_NAME, Token::Function},
    {wxSTC_RB_GLOBAL, Token::Variable},
    {wxSTC_RB_SYMBOL, Token::Variable},
    {wxSTC_RB_INSTANCE_VAR, Token::Variable},
    {wxSTC_RB_CLASS_VAR, Token::Variable},
    {wxSTC_RB_OPERATOR, Token::Operator}};

const StyleList kSql = {
    {wxSTC_SQL_COMMENT, Token::Comment},
    {wxSTC_SQL_COMMENTLINE, Token::Comment},
    {wxSTC_SQL_COMMENTDOC, Token::Comment},
    {wxSTC_SQL_COMMENTLINEDOC, Token::Comment},
    {wxSTC_SQL_WORD, Token::Keyword},
    {wxSTC_SQL_WORD2, Token::Type},
    {wxSTC_SQL_NUMBER, Token::Number},
    {wxSTC_SQL_STRING, Token::String},
    {wxSTC_SQL_CHARACTER, Token::String},
    {wxSTC_SQL_OPERATOR, Token::Operator}};

const StyleList kCss = {
    {wxSTC_CSS_COMMENT, Token::Comment},
    {wxSTC_CSS_TAG, Token::Tag},
    {wxSTC_CSS_CLASS, Token::Type},
    {wxSTC_CSS_ID, Token::Type},
    {wxSTC_CSS_PSEUDOCLASS, Token::Type},
    {wxSTC_CSS_PSEUDOELEMENT, Token::Type},
    {wxSTC_CSS_IDENTIFIER, Token::Attribute},
    {wxSTC_CSS_IDENTIFIER2, Token::Attribute},
    {wxSTC_CSS_IDENTIFIER3, Token::Attribute},
    {wxSTC_CSS_UNKNOWN_IDENTIFIER, Token::Attribute},
    {wxSTC_CSS_DOUBLESTRING, Token::String},
    {wxSTC_CSS_SINGLESTRING, Token::String},
    {wxSTC_CSS_VALUE, Token::Number},
    {wxSTC_CSS_DIRECTIVE, Token::Preproc},
    {wxSTC_CSS_IMPORTANT, Token::Preproc},
    {wxSTC_CSS_GROUP_RULE, Token::Preproc},
    {wxSTC_CSS_VARIABLE, Token::Variable},
    {wxSTC_CSS_OPERATOR, Token::Operator}};

const StyleList kJson = {
    {wxSTC_JSON_LINECOMMENT, Token::Comment},
    {wxSTC_JSON_BLOCKCOMMENT, Token::Comment},
    {wxSTC_JSON_PROPERTYNAME, Token::Attribute},
    {wxSTC_JSON_STRING, Token::String},
    {wxSTC_JSON_STRINGEOL, Token::String},
    {wxSTC_JSON_URI, Token::String},
    {wxSTC_JSON_ESCAPESEQUENCE, Token::String},
    {wxSTC_JSON_NUMBER, Token::Number},
    {wxSTC_JSON_KEYWORD, Token::Keyword},
    {wxSTC_JSON_LDKEYWORD, Token::Keyword},
    {wxSTC_JSON_OPERATOR, Token::Operator},
    {wxSTC_JSON_ERROR, Token::Error}};

const StyleList kYaml = {
    {wxSTC_YAML_COMMENT, Token::Comment},
    {wxSTC_YAML_IDENTIFIER, Token::Attribute},
    {wxSTC_YAML_KEYWORD, Token::Keyword},
    {wxSTC_YAML_DOCUMENT, Token::Keyword},
    {wxSTC_YAML_NUMBER, Token::Number},
    {wxSTC_YAML_REFERENCE, Token::Variable},
    {wxSTC_YAML_TEXT, Token::String},
    {wxSTC_YAML_ERROR, Token::Error},
    {wxSTC_YAML_OPERATOR, Token::Operator}};

const StyleList kToml = {
    {wxSTC_TOML_COMMENT, Token::Comment},
    {wxSTC_TOML_TABLE, Token::Tag},
    {wxSTC_TOML_KEY, Token::Attribute},
    {wxSTC_TOML_KEYWORD, Token::Keyword},
    {wxSTC_TOML_NUMBER, Token::Number},
    {wxSTC_TOML_DATETIME, Token::Number},
    {wxSTC_TOML_STRING_SQ, Token::String},
    {wxSTC_TOML_STRING_DQ, Token::String},
    {wxSTC_TOML_TRIPLE_STRING_SQ, Token::String},
    {wxSTC_TOML_TRIPLE_STRING_DQ, Token::String},
    {wxSTC_TOML_ESCAPECHAR, Token::String},
    {wxSTC_TOML_OPERATOR, Token::Operator}};

const StyleList kProps = {
    {wxSTC_PROPS_COMMENT, Token::Comment},
    {wxSTC_PROPS_SECTION, Token::Tag},
    {wxSTC_PROPS_KEY, Token::Attribute},
    {wxSTC_PROPS_ASSIGNMENT, Token::Operator},
    {wxSTC_PROPS_DEFVAL, Token::String}};

const StyleList kBash = {
    {wxSTC_SH_COMMENTLINE, Token::Comment},
    {wxSTC_SH_WORD, Token::Keyword},
    {wxSTC_SH_NUMBER, Token::Number},
    {wxSTC_SH_STRING, Token::String},
    {wxSTC_SH_CHARACTER, Token::String},
    {wxSTC_SH_BACKTICKS, Token::String},
    {wxSTC_SH_HERE_Q, Token::String},
    {wxSTC_SH_SCALAR, Token::Variable},
    {wxSTC_SH_PARAM, Token::Variable},
    {wxSTC_SH_OPERATOR, Token::Operator}};

const StyleList kPowerShell = {
    {wxSTC_POWERSHELL_COMMENT, Token::Comment},
    {wxSTC_POWERSHELL_COMMENTSTREAM, Token::Comment},
    {wxSTC_POWERSHELL_COMMENTDOCKEYWORD, Token::Comment},
    {wxSTC_POWERSHELL_KEYWORD, Token::Keyword},
    {wxSTC_POWERSHELL_CMDLET, Token::Function},
    {wxSTC_POWERSHELL_ALIAS, Token::Function},
    {wxSTC_POWERSHELL_FUNCTION, Token::Function},
    {wxSTC_POWERSHELL_NUMBER, Token::Number},
    {wxSTC_POWERSHELL_STRING, Token::String},
    {wxSTC_POWERSHELL_CHARACTER, Token::String},
    {wxSTC_POWERSHELL_HERE_STRING, Token::String},
    {wxSTC_POWERSHELL_HERE_CHARACTER, Token::String},
    {wxSTC_POWERSHELL_VARIABLE, Token::Variable},
    {wxSTC_POWERSHELL_OPERATOR, Token::Operator}};

const StyleList kBatch = {
    {wxSTC_BAT_COMMENT, Token::Comment},
    {wxSTC_BAT_WORD, Token::Keyword},
    {wxSTC_BAT_COMMAND, Token::Function},
    {wxSTC_BAT_LABEL, Token::Tag},
    {wxSTC_BAT_HIDE, Token::Preproc},
    {wxSTC_BAT_OPERATOR, Token::Operator}};

const StyleList kMarkdown = {
    {wxSTC_MARKDOWN_HEADER1, Token::Heading},
    {wxSTC_MARKDOWN_HEADER2, Token::Heading},
    {wxSTC_MARKDOWN_HEADER3, Token::Heading},
    {wxSTC_MARKDOWN_HEADER4, Token::Heading},
    {wxSTC_MARKDOWN_HEADER5, Token::Heading},
    {wxSTC_MARKDOWN_HEADER6, Token::Heading},
    {wxSTC_MARKDOWN_STRONG1, Token::Keyword},
    {wxSTC_MARKDOWN_STRONG2, Token::Keyword},
    {wxSTC_MARKDOWN_EM1, Token::Variable},
    {wxSTC_MARKDOWN_EM2, Token::Variable},
    {wxSTC_MARKDOWN_CODE, Token::String},
    {wxSTC_MARKDOWN_CODE2, Token::String},
    {wxSTC_MARKDOWN_CODEBK, Token::String},
    {wxSTC_MARKDOWN_LINK, Token::Link},
    {wxSTC_MARKDOWN_BLOCKQUOTE, Token::Comment},
    {wxSTC_MARKDOWN_STRIKEOUT, Token::Comment},
    {wxSTC_MARKDOWN_HRULE, Token::Comment},
    {wxSTC_MARKDOWN_ULIST_ITEM, Token::Preproc},
    {wxSTC_MARKDOWN_OLIST_ITEM, Token::Preproc},
    {wxSTC_MARKDOWN_PRECHAR, Token::Preproc}};

const StyleList kLatex = {
    {wxSTC_L_COMMAND, Token::Keyword},
    {wxSTC_L_SHORTCMD, Token::Keyword},
    {wxSTC_L_TAG, Token::Tag},
    {wxSTC_L_TAG2, Token::Tag},
    {wxSTC_L_MATH, Token::String},
    {wxSTC_L_MATH2, Token::String},
    {wxSTC_L_VERBATIM, Token::String},
    {wxSTC_L_COMMENT, Token::Comment},
    {wxSTC_L_COMMENT2, Token::Comment},
    {wxSTC_L_CMDOPT, Token::Attribute},
    {wxSTC_L_SPECIAL, Token::Preproc},
    {wxSTC_L_ERROR, Token::Error}};

const StyleList kDiff = {
    {wxSTC_DIFF_COMMENT, Token::Comment},
    {wxSTC_DIFF_COMMAND, Token::Comment},
    {wxSTC_DIFF_HEADER, Token::Heading},
    {wxSTC_DIFF_POSITION, Token::Preproc},
    {wxSTC_DIFF_DELETED, Token::Removed},
    {wxSTC_DIFF_REMOVED_PATCH_ADD, Token::Removed},
    {wxSTC_DIFF_PATCH_DELETE, Token::Removed},
    {wxSTC_DIFF_ADDED, Token::Added},
    {wxSTC_DIFF_PATCH_ADD, Token::Added},
    {wxSTC_DIFF_CHANGED, Token::Variable}};

const StyleList kLog = {
    {wxSTC_ERR_PYTHON, Token::Error},
    {wxSTC_ERR_GCC, Token::Error},
    {wxSTC_ERR_MS, Token::Error},
    {wxSTC_ERR_BORLAND, Token::Error},
    {wxSTC_ERR_PERL, Token::Error},
    {wxSTC_ERR_NET, Token::Error},
    {wxSTC_ERR_LUA, Token::Error},
    {wxSTC_ERR_PHP, Token::Error},
    {wxSTC_ERR_JAVA_STACK, Token::Error},
    {wxSTC_ERR_ELF, Token::Error},
    {wxSTC_ERR_DIFF_DELETION, Token::Removed},
    {wxSTC_ERR_DIFF_ADDITION, Token::Added},
    {wxSTC_ERR_CMD, Token::Comment}};

const StyleList kMakefile = {
    {wxSTC_MAKE_COMMENT, Token::Comment},
    {wxSTC_MAKE_PREPROCESSOR, Token::Preproc},
    {wxSTC_MAKE_IDENTIFIER, Token::Variable},
    {wxSTC_MAKE_TARGET, Token::Tag},
    {wxSTC_MAKE_OPERATOR, Token::Operator}};

const StyleList kVb = {
    {wxSTC_B_COMMENT, Token::Comment},
    {wxSTC_B_KEYWORD, Token::Keyword},
    {wxSTC_B_KEYWORD2, Token::Type},
    {wxSTC_B_NUMBER, Token::Number},
    {wxSTC_B_DATE, Token::Number},
    {wxSTC_B_STRING, Token::String},
    {wxSTC_B_STRINGEOL, Token::String},
    {wxSTC_B_PREPROCESSOR, Token::Preproc},
    {wxSTC_B_OPERATOR, Token::Operator}};

const StyleList& stylesFor(Lexer lexer)
{
    static const StyleList none;
    switch (lexer) {
    case Lexer::None: return none;
    case Lexer::Cpp: return kCpp;
    case Lexer::Python: return kPython;
    case Lexer::Rust: return kRust;
    case Lexer::Html: return kHtml;
    case Lexer::Ruby: return kRuby;
    case Lexer::Sql: return kSql;
    case Lexer::Css: return kCss;
    case Lexer::Json: return kJson;
    case Lexer::Yaml: return kYaml;
    case Lexer::Toml: return kToml;
    case Lexer::Props: return kProps;
    case Lexer::Bash: return kBash;
    case Lexer::PowerShell: return kPowerShell;
    case Lexer::Batch: return kBatch;
    case Lexer::Markdown: return kMarkdown;
    case Lexer::Latex: return kLatex;
    case Lexer::Diff: return kDiff;
    case Lexer::Log: return kLog;
    case Lexer::Makefile: return kMakefile;
    case Lexer::Vb: return kVb;
    case Lexer::Xml: return kHtml;
    }
    return none;
}

} // namespace

int scintillaLexer(Lexer lexer)
{
    switch (lexer) {
    case Lexer::None: return wxSTC_LEX_NULL;
    case Lexer::Cpp: return wxSTC_LEX_CPP;
    case Lexer::Python: return wxSTC_LEX_PYTHON;
    case Lexer::Rust: return wxSTC_LEX_RUST;
    case Lexer::Html: return wxSTC_LEX_HTML;
    case Lexer::Xml: return wxSTC_LEX_XML;
    case Lexer::Ruby: return wxSTC_LEX_RUBY;
    case Lexer::Sql: return wxSTC_LEX_SQL;
    case Lexer::Css: return wxSTC_LEX_CSS;
    case Lexer::Json: return wxSTC_LEX_JSON;
    case Lexer::Yaml: return wxSTC_LEX_YAML;
    case Lexer::Toml: return wxSTC_LEX_TOML;
    case Lexer::Props: return wxSTC_LEX_PROPERTIES;
    case Lexer::Bash: return wxSTC_LEX_BASH;
    case Lexer::PowerShell: return wxSTC_LEX_POWERSHELL;
    case Lexer::Batch: return wxSTC_LEX_BATCH;
    case Lexer::Markdown: return wxSTC_LEX_MARKDOWN;
    case Lexer::Latex: return wxSTC_LEX_LATEX;
    case Lexer::Diff: return wxSTC_LEX_DIFF;
    case Lexer::Log: return wxSTC_LEX_ERRORLIST;
    case Lexer::Makefile: return wxSTC_LEX_MAKEFILE;
    case Lexer::Vb: return wxSTC_LEX_VB;
    }
    return wxSTC_LEX_NULL;
}

EditorPrefs& editorPrefs()
{
    static EditorPrefs prefs;
    return prefs;
}

const char* defaultFontFace()
{
#ifdef __WXMSW__
    return "Consolas";
#else
    return "Menlo";
#endif
}

int defaultFontSize()
{
#ifdef __WXMSW__
    return 11;
#else
    return 13;
#endif
}

void applyTheme(wxStyledTextCtrl& editor, Lexer lexer, bool dark)
{
    const Palette& p = dark ? kDark : kLight;
    const EditorPrefs& prefs = editorPrefs();
    const wxString face = prefs.font.empty() ? wxString(defaultFontFace()) : wxString::FromUTF8(prefs.font.c_str());
    const int size = prefs.fontSize > 0 ? prefs.fontSize : defaultFontSize();
    const wxFont font(wxFontInfo(size).Family(wxFONTFAMILY_TELETYPE).FaceName(face));
    editor.StyleSetFont(wxSTC_STYLE_DEFAULT, font);
    editor.StyleSetForeground(wxSTC_STYLE_DEFAULT, rgb(p.fg));
    editor.StyleSetBackground(wxSTC_STYLE_DEFAULT, rgb(p.bg));
    editor.StyleClearAll();

    editor.StyleSetForeground(wxSTC_STYLE_LINENUMBER, rgb(p.gutterFg));
    editor.StyleSetBackground(wxSTC_STYLE_LINENUMBER, rgb(p.gutterBg));
    editor.StyleSetBackground(wxSTC_STYLE_BRACELIGHT, rgb(p.brace));
    editor.StyleSetForeground(wxSTC_STYLE_BRACEBAD, rgb(p.tokens[static_cast<int>(Token::Error)]));
    editor.SetCaretForeground(rgb(p.fg));
    editor.SetSelBackground(true, rgb(p.selection));
    editor.SetAdditionalSelBackground(rgb(p.selection));
    editor.SetCaretLineVisible(true);
    editor.SetCaretLineBackground(rgb(p.caretLine));
    editor.SetFoldMarginColour(true, rgb(p.gutterBg));
    editor.SetFoldMarginHiColour(true, rgb(p.gutterBg));
    for (int marker = wxSTC_MARKNUM_FOLDEREND; marker <= wxSTC_MARKNUM_FOLDEROPEN; ++marker) {
        editor.MarkerSetForeground(marker, rgb(p.gutterBg));
        editor.MarkerSetBackground(marker, rgb(p.gutterFg));
    }

    for (const auto& [style, token] : stylesFor(lexer)) {
        editor.StyleSetForeground(style, rgb(p.tokens[static_cast<int>(token)]));
        if (token == Token::Heading || (lexer == Lexer::Markdown && token == Token::Keyword))
            editor.StyleSetBold(style, true);
        if (token == Token::Comment) editor.StyleSetItalic(style, true);
    }
}

} // namespace zen
