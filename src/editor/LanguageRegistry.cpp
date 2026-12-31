#include "editor/LanguageRegistry.h"

#include <cctype>

namespace zen {
namespace {

std::string lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool hasWord(std::string_view list, std::string_view word)
{
    if (word.empty()) return false;
    for (std::size_t pos = 0; pos < list.size();) {
        auto end = list.find(' ', pos);
        if (end == std::string_view::npos) end = list.size();
        if (list.substr(pos, end - pos) == word) return true;
        pos = end + 1;
    }
    return false;
}

// "#!/usr/bin/env -S python3.12 -u" -> "python"
std::string interpreterOf(std::string_view line)
{
    if (!line.starts_with("#!")) return {};
    line.remove_prefix(2);
    bool env = false;
    while (!line.empty()) {
        const auto start = line.find_first_not_of(" \t\r\n");
        if (start == std::string_view::npos) break;
        line.remove_prefix(start);
        const auto end = line.find_first_of(" \t\r\n");
        std::string_view word = line.substr(0, end);
        line.remove_prefix(word.size());
        if (const auto slash = word.rfind('/'); slash != std::string_view::npos)
            word.remove_prefix(slash + 1);
        if (!env && word == "env") { env = true; continue; }
        if (env && word.starts_with("-")) continue;
        std::string name(word);
        // Drop a version suffix such as 3.12.
        while (!name.empty() && (std::isdigit(static_cast<unsigned char>(name.back())) || name.back() == '.'))
            name.pop_back();
        return name;
    }
    return {};
}

// The VB lexer compares in lower case, whatever the source uses.
constexpr const char* kVbWords =
    "addressof alias and as attribute byref byval call case class const declare dim do each else elseif "
    "empty end enum erase error event exit explicit false for friend function get global gosub goto if "
    "implements in is let lib like loop me mod module new next not nothing null on option optional or "
    "paramarray preserve private property public raiseevent redim resume return select set static step "
    "stop sub then to true type typeof until wend while with withevents xor";
constexpr const char* kVbTypes =
    "boolean byte collection currency date decimal double integer long longlong longptr object single "
    "string variant";
constexpr const char* kVbNetWords =
    "addhandler addressof alias and andalso as async await byref byval call case catch class const "
    "continue declare default delegate dim directcast do each else elseif end enum erase error event "
    "exit false finally for friend function get gettype global goto handles if implements imports in "
    "inherits interface is isnot iterator let lib like loop me mod module mustinherit mustoverride "
    "mybase myclass namespace narrowing new next not nothing notinheritable notoverridable of on "
    "operator option optional or orelse overloads overridable overrides paramarray partial preserve "
    "private property protected public raiseevent readonly redim removehandler resume return select set "
    "shadows shared static step stop structure sub synclock then throw to true try trycast typeof until "
    "using when while widening with withevents writeonly xor yield";
constexpr const char* kVbNetTypes =
    "boolean byte char date decimal double integer long object sbyte short single string uinteger ulong ushort";

} // namespace

const std::vector<Language>& languages()
{
    static const std::vector<Language> all = {
        {"text", "Plain Text", Lexer::None, "txt text", "", "",
         {}},
        {"c", "C", Lexer::Cpp, "c h", "", "",
         {{0, "alignas alignof asm auto bool break case catch char char8_t char16_t char32_t class co_await co_return co_yield concept const consteval constexpr constinit const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable namespace new noexcept nullptr operator private protected public register reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while"}}},
        {"cpp", "C++", Lexer::Cpp, "cpp cc cxx hpp hh hxx inl ipp mm m", "", "",
         {{0, "alignas alignof asm auto bool break case catch char char8_t char16_t char32_t class co_await co_return co_yield concept const consteval constexpr constinit const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable namespace new noexcept nullptr operator private protected public register reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while"}}},
        {"csharp", "C#", Lexer::Cpp, "cs csx", "", "",
         {{0, "abstract as async await base bool break byte case catch char checked class const continue decimal default delegate do double else enum event explicit extern false finally fixed float for foreach goto if implicit in init int interface internal is lock long namespace new null object operator out override params partial private protected public readonly record ref return sbyte sealed short sizeof stackalloc static string struct switch this throw true try typeof uint ulong unchecked unsafe ushort using var virtual void volatile when where while yield"}}},
        {"vb", "VB", Lexer::Vb, "bas frm ctl cls vbp vbs dsr pag", "", "",
         {{0, kVbWords}, {1, kVbTypes}}},
        {"vbnet", "VB.NET", Lexer::Vb, "vb", "", "",
         {{0, kVbNetWords}, {1, kVbNetTypes}}},
        {"vba", "VBA", Lexer::Vb, "vba", "", "",
         {{0, kVbWords}, {1, kVbTypes}}},
        {"java", "Java", Lexer::Cpp, "java", "", "",
         {{0, "abstract assert boolean break byte case catch char class const continue default do double else enum extends false final finally float for goto if implements import instanceof int interface long native new null package permits private protected public record return sealed short static strictfp super switch synchronized this throw throws transient true try var void volatile while yield"}}},
        {"javascript", "JavaScript", Lexer::Cpp, "js mjs cjs jsx", "", "node nodejs bun deno",
         {{0, "abstract any as async await boolean break case catch class const continue debugger declare default delete do else enum export extends false finally for from function get if implements import in infer instanceof interface keyof let module namespace never new null number object of private protected public readonly return satisfies set static string super switch symbol this throw true try type typeof undefined unknown var void while with yield"}}},
        {"typescript", "TypeScript", Lexer::Cpp, "ts tsx mts cts", "", "ts-node tsx",
         {{0, "abstract any as async await boolean break case catch class const continue debugger declare default delete do else enum export extends false finally for from function get if implements import in infer instanceof interface keyof let module namespace never new null number object of private protected public readonly return satisfies set static string super switch symbol this throw true try type typeof undefined unknown var void while with yield"}}},
        {"python", "Python", Lexer::Python, "py pyw pyi", "sconstruct", "python python2 python3",
         {{0, "False None True and as assert async await break case class continue def del elif else except finally for from global if import in is lambda match nonlocal not or pass raise return try while with yield"}}},
        {"go", "Go", Lexer::Cpp, "go", "", "",
         {{0, "break case chan const continue default defer else fallthrough for func go goto if import interface map package range return select struct switch type var true false nil iota"},
          {1, "any bool byte comparable complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 uint32 uint64 uintptr"}}},
        {"rust", "Rust", Lexer::Rust, "rs", "", "",
         {{0, "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod move mut pub ref return self Self static struct super trait true type unsafe use where while"},
          {1, "bool char f32 f64 i8 i16 i32 i64 i128 isize str u8 u16 u32 u64 u128 usize Box Option Result String Vec Some None Ok Err"}}},
        {"php", "PHP", Lexer::Html, "php phtml php5 php7", "", "php",
         {{4, "abstract and array as break callable case catch class clone const continue declare default do echo else elseif empty enum extends false final finally fn for foreach function global goto if implements include include_once instanceof interface isset list match namespace new null or print private protected public readonly require require_once return static switch throw trait true try unset use var while xor yield"}}},
        {"ruby", "Ruby", Lexer::Ruby, "rb rake gemspec", "gemfile rakefile podfile", "ruby",
         {{0, "BEGIN END alias and begin break case class def defined do else elsif end ensure false for if in module next nil not or redo rescue retry return self super then true undef unless until when while yield"}}},
        {"swift", "Swift", Lexer::Cpp, "swift", "", "swift",
         {{0, "actor any as associatedtype async await break case catch class continue default defer deinit do else enum extension fallthrough false fileprivate for func guard if import in init inout internal is let nil open operator private protocol public repeat rethrows return self static struct subscript super switch throw throws true try typealias var where while"}}},
        {"kotlin", "Kotlin", Lexer::Cpp, "kt kts", "", "",
         {{0, "abstract actual annotation as break by catch class companion const constructor continue crossinline data do else enum expect external false final finally for fun if import in infix init inline inner interface internal is lateinit noinline null object open operator out override package private protected public reified return sealed super suspend tailrec this throw true try typealias val var vararg when where while"}}},
        {"sql", "SQL", Lexer::Sql, "sql ddl dml prc trg", "", "",
         {{0, "add all alter and any as asc begin between by cascade case catch check close column commit constraint create cross cursor database deallocate declare default delete desc distinct drop else end exec execute exists fetch for foreign from full function go grant group having identity if in index inner insert intersect into is join key left like limit merge not null of off offset on open option or order outer over partition primary print procedure references replace return returns revoke right rollback rows select set table then throw top tran transaction trigger truncate try union unique update use values view when where while with"},
          {1, "bigint binary bit blob boolean char date datetime datetime2 datetimeoffset decimal double float image int integer money nchar ntext numeric nvarchar real serial smalldatetime smallint smallmoney sql_variant text time timestamp tinyint uniqueidentifier uuid varbinary varchar xml"}}},
        {"html", "HTML", Lexer::Html, "html htm xhtml vue svelte cshtml aspx ascx jsp", "", "",
         {{1, "abstract any as async await boolean break case catch class const continue debugger declare default delete do else enum export extends false finally for from function get if implements import in infer instanceof interface keyof let module namespace never new null number object of private protected public readonly return satisfies set static string super switch symbol this throw true try type typeof undefined unknown var void while with yield"}}},
        {"css", "CSS", Lexer::Css, "css scss less", "", "",
         {}},
        {"xml", "XML", Lexer::Xml, "xml xsd xsl xslt svg plist csproj vbproj vcxproj props targets config resx nuspec xaml wxs", "", "",
         {}},
        {"json", "JSON", Lexer::Json, "json jsonc json5 ipynb map webmanifest", ".babelrc .eslintrc composer.lock", "",
         {}},
        {"yaml", "YAML", Lexer::Yaml, "yml yaml", ".clang-format", "",
         {}},
        {"toml", "TOML", Lexer::Toml, "toml", "cargo.lock", "",
         {}},
        {"ini", "INI / Config", Lexer::Props, "ini cfg conf properties env inf reg desktop", ".env .editorconfig .gitconfig .npmrc", "",
         {}},
        {"shell", "Shell", Lexer::Bash, "sh bash zsh ksh command", ".bashrc .zshrc .profile .bash_profile .zprofile", "sh bash zsh ksh dash",
         {{0, "alias break case cd continue declare do done echo elif else esac eval exec exit export fi for function if in local printf read readonly return set shift source test then trap typeset unset until while"}}},
        {"powershell", "PowerShell", Lexer::PowerShell, "ps1 psm1 psd1", "", "pwsh",
         {{0, "begin break catch class continue data do dynamicparam else elseif end enum exit filter finally for foreach from function if in param process return switch throw trap try until using while"}}},
        {"batch", "Batch", Lexer::Batch, "bat cmd", "", "",
         {{0, "call cd chdir cls copy del dir do echo else endlocal erase errorlevel exist exit for goto if in md mkdir move not pause popd pushd rd rem ren rmdir set setlocal shift start title type"}}},
        {"dockerfile", "Dockerfile", Lexer::Bash, "dockerfile", "dockerfile containerfile", "",
         {{0, "ADD ARG CMD COPY ENTRYPOINT ENV EXPOSE FROM HEALTHCHECK LABEL MAINTAINER ONBUILD RUN SHELL STOPSIGNAL USER VOLUME WORKDIR AS echo if then else fi for do done"}}},
        {"makefile", "Makefile", Lexer::Makefile, "mk mak", "makefile gnumakefile", "",
         {}},
        {"markdown", "Markdown", Lexer::Markdown, "md markdown mdown mkd mdx", "", "",
         {}},
        {"latex", "LaTeX", Lexer::Latex, "tex sty cls bib ltx", "", "",
         {}},
        {"diff", "Diff", Lexer::Diff, "diff patch", "", "",
         {}},
        {"csv", "CSV", Lexer::None, "csv tsv", "", "",
         {}},
        {"log", "Log", Lexer::Log, "log out err", "", "",
         {}},
    };
    return all;
}

const Language& plainText() { return languages().front(); }

const Language* findLanguage(std::string_view id)
{
    for (const auto& l : languages())
        if (id == l.id) return &l;
    return nullptr;
}

const Language& detectLanguage(std::string_view fileName, std::string_view firstLine)
{
    const std::string name = lower(fileName);
    for (const auto& l : languages())
        if (hasWord(l.filenames, name)) return l;
    if (name.starts_with("dockerfile.")) return *findLanguage("dockerfile");
    if (name.starts_with(".env.")) return *findLanguage("ini");

    if (const auto dot = name.rfind('.'); dot != std::string::npos) {
        const std::string_view ext = std::string_view(name).substr(dot + 1);
        // .cls is both a LaTeX class and a VB class module; the latter says so.
        if (ext == "cls") {
            const std::string start = lower(firstLine.substr(0, 40));
            return *findLanguage(start.starts_with("version 1.0 class") || start.starts_with("attribute vb_")
                                     ? "vb" : "latex");
        }
        for (const auto& l : languages())
            if (hasWord(l.extensions, ext)) return l;
    }

    const std::string interpreter = interpreterOf(firstLine);
    for (const auto& l : languages())
        if (hasWord(l.shebangs, interpreter)) return l;

    const std::string head = lower(firstLine.substr(0, 200));
    if (head.starts_with("<?xml")) return *findLanguage("xml");
    if (head.starts_with("<!doctype html") || head.starts_with("<html")) return *findLanguage("html");
    if (head.starts_with("<?php")) return *findLanguage("php");
    if (head.starts_with("diff --git ")) return *findLanguage("diff");
    return plainText();
}

} // namespace zen
