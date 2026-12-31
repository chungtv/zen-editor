#include "update/Release.h"
#include "preview/CsvTable.h"
#include <filesystem>
#include <fstream>

#include <catch_amalgamated.hpp>

#include "document/Encoding.h"
#include "document/FileIO.h"
#include "editor/LanguageRegistry.h"
#include "preview/LatexRender.h"
#include "preview/MarkdownRender.h"
#include "search/FolderSearch.h"
#include "workspace/Session.h"

using namespace zen;
using namespace std::string_literals;
namespace fs = std::filesystem;

namespace {

// Detect, decode and encode again: the bytes must not change.
void roundTrip(const std::string& bytes, Encoding expected, bool bom)
{
    const Detection d = detect(bytes);
    CHECK(d.format.encoding == expected);
    CHECK(d.format.bom == bom);
    const auto again = encode(decode(bytes, d.format.encoding), d.format);
    REQUIRE(again);
    CHECK(*again == bytes);
}

struct TempDir {
    fs::path path = fs::temp_directory_path() / ("zeneditor-test-" + std::to_string(std::rand()));
    TempDir() { fs::create_directories(path); }
    ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
};

} // namespace

TEST_CASE("encodings survive a round trip")
{
    roundTrip("plain\r\ntext\n", Encoding::Utf8, false);
    roundTrip("Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t", Encoding::Utf8, false);
    roundTrip("\xEF\xBB\xBFxin chao", Encoding::Utf8, true);
    roundTrip("\xFF\xFE" "a\0\n\0\x3D\xD8\x00\xDE"s, Encoding::Utf16Le, true);
    roundTrip("\xFE\xFF\0a\0b"s, Encoding::Utf16Be, true);
    roundTrip("a\0b\0c\0\n\0"s, Encoding::Utf16Le, false);
    roundTrip("caf\xE9 \x93q\x94 \x81", Encoding::Cp1252, false);
}

TEST_CASE("every single byte survives the legacy code pages")
{
    std::string all;
    for (int i = 1; i < 256; ++i) all += static_cast<char>(i);
    for (Encoding e : {Encoding::Cp1252, Encoding::Cp1258}) {
        const auto again = encode(decode(all, e), {e, false});
        REQUIRE(again);
        CHECK(*again == all);
    }
}

TEST_CASE("Vietnamese typed as precomposed letters saves as Windows-1258")
{
    const std::string text = "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t"; // Tiếng Việt
    const auto bytes = encode(text, {Encoding::Cp1258, false});
    REQUIRE(bytes);
    CHECK(*bytes == "Ti\xEA\xECng Vi\xEA\xF2t");
}

TEST_CASE("unrepresentable characters are reported with their line")
{
    std::size_t line = 0;
    CHECK_FALSE(encode("ok\n\xE4\xB8\xAD", {Encoding::Cp1252, false}, &line));
    CHECK(line == 2);
}

TEST_CASE("binary files and line endings")
{
    CHECK(detect("MZ\0\x01\x02\0\0\x05"s).binary);
    CHECK_FALSE(detect("").binary);
    CHECK(detectEol("a\r\nb\r\n", Eol::Lf) == Eol::CrLf);
    CHECK(detectEol("a\nb\n", Eol::CrLf) == Eol::Lf);
    CHECK(detectEol("a\rb", Eol::Lf) == Eol::Cr);
    CHECK(detectEol("abc", Eol::CrLf) == Eol::CrLf);
}

TEST_CASE("saving keeps permissions and follows symlinks")
{
    TempDir dir;
    const fs::path file = dir.path / "script.sh";
    REQUIRE(writeFile(file, "one").empty());
    fs::permissions(file, fs::perms::owner_all | fs::perms::group_exec);
    const auto before = fs::status(file).permissions();

    REQUIRE(writeFile(file, "two").empty());
    std::string bytes;
    REQUIRE(readFile(file, bytes).empty());
    CHECK(bytes == "two");
    CHECK(fs::status(file).permissions() == before);

#ifndef _WIN32
    const fs::path link = dir.path / "link.sh";
    fs::create_symlink(file, link);
    REQUIRE(writeFile(link, "three").empty());
    CHECK(fs::is_symlink(link));
    REQUIRE(readFile(file, bytes).empty());
    CHECK(bytes == "three");

    fs::permissions(file, fs::perms::owner_read);
    CHECK_FALSE(writeFile(file, "four").empty());
    fs::permissions(file, fs::perms::owner_all);
#endif
    CHECK(std::distance(fs::directory_iterator(dir.path), {}) <= 2); // no temp files left
}

TEST_CASE("language detection")
{
    auto id = [](const char* name, const char* first = "") {
        return std::string(detectLanguage(name, first).id);
    };
    CHECK(id("Main.CS") == "csharp");
    CHECK(id("a.min.js") == "javascript");
    CHECK(id("README.md") == "markdown");
    CHECK(id("paper.tex") == "latex");
    CHECK(id("Dockerfile") == "dockerfile");
    CHECK(id("Dockerfile.prod") == "dockerfile");
    CHECK(id(".env.local") == "ini");
    CHECK(id("Makefile") == "makefile");
    CHECK(id("run", "#!/usr/bin/env python3") == "python");
    CHECK(id("run", "#!/bin/bash -e") == "shell");
    CHECK(id("run", "#!/usr/bin/env -S node --trace") == "javascript");
    CHECK(id("data", "<?xml version=\"1.0\"?>") == "xml");
    CHECK(id("unknown.zzz") == "text");
}

TEST_CASE("session survives serialisation")
{
    Session s;
    SessionTab t;
    t.path = "/tmp/odd\nname\\n.sql";
    t.backup = "1.bak";
    t.format = {Encoding::Utf16Le, true};
    t.eol = Eol::CrLf;
    t.language = "sql";
    t.caret = 7;
    t.stamp = {-5, 9, true};
    s.tabs = {t, SessionTab{}};
    s.panes = {{5, 0, 0, 0, 100000, 0, 1, {1, 0}, {1}}};
    s.selected = 1;
    s.folder = "/tmp/project";
    s.preview = true;

    const auto back = parseSession(serialize(s));
    REQUIRE(back);
    CHECK(serialize(*back) == serialize(s));
    CHECK(back->tabs[0].path == t.path);
    CHECK_FALSE(parseSession("garbage"));
}

TEST_CASE("panes are renumbered when a tab cannot be restored")
{
    std::vector<SessionPane> panes = {{0, 0, 0, 0, 0, 0, 2, {0, 1, 2}, {1, 2}}};
    remapPanes(panes, {0, -1, 1});
    CHECK(panes[0].pages == std::vector<int>{0, 1});
    CHECK(panes[0].pinned == std::vector<int>{1});
    CHECK(panes[0].active == 1);
}

TEST_CASE("search matching")
{
    auto match = [](const char* needle, const char* line, bool matchCase, bool word, bool regex) {
        return Matcher({needle, matchCase, word, regex}).matches(line);
    };
    CHECK(match("select", "SELECT 1", false, false, false));
    CHECK_FALSE(match("select", "SELECT 1", true, false, false));
    CHECK(match("\xC4\x91\xC6\xB0\xE1\xBB\x9Dng", "\xC4\x90\xC6\xAF\xE1\xBB\x9CNG PH\xE1\xBB\x90", false, false, false)); // đường / ĐƯỜNG
    CHECK_FALSE(match("cat", "concat(x)", false, true, false));
    CHECK(match("cat", "concat cat", false, true, false));
    CHECK(match("ma_[a-z]+", "where ma_kh = 1", false, false, true));
    CHECK_FALSE(Matcher({"(", false, false, true}).valid());
    CHECK_FALSE(Matcher({"", false, false, false}).valid());
}

TEST_CASE("search walks a folder and skips what it should")
{
    TempDir dir;
    fs::create_directories(dir.path / "src");
    fs::create_directories(dir.path / "node_modules");
    fs::create_directories(dir.path / ".git");
    REQUIRE(writeFile(dir.path / "src" / "a.txt", "one\r\nneedle here\r\n").empty());
    REQUIRE(writeFile(dir.path / "node_modules" / "b.txt", "needle\n").empty());
    REQUIRE(writeFile(dir.path / ".git" / "c.txt", "needle\n").empty());
    REQUIRE(writeFile(dir.path / "bin.dat", "needle\0\0\0"s).empty());
    REQUIRE(writeFile(dir.path / "utf16.txt", "\xFF\xFE" "n\0e\0e\0d\0l\0e\0"s).empty());

    std::atomic<bool> cancel{false};
    const SearchResult r = searchFolder(dir.path, {"needle"}, cancel);
    REQUIRE(r.matches.size() == 2);
    CHECK(r.filesSearched == 2);
    for (const auto& m : r.matches)
        CHECK(m.line == (m.path.filename() == "a.txt" ? 2 : 1));
    CHECK(searchFolder(dir.path, {"needle"}, cancel, 1).truncated);
}

TEST_CASE("markdown keeps raw HTML inert and marks up math")
{
    const std::string html = renderMarkdown("# T\n\n<script>x()</script>\n\n$a^2$ and $$b$$\n\n| a |\n|---|\n| 1 |\n");
    CHECK(html.find("<h1>T</h1>") != std::string::npos);
    CHECK(html.find("<script>") == std::string::npos);
    CHECK(html.find("<x-equation>a^2</x-equation>") != std::string::npos);
    CHECK(html.find("<x-equation type=\"display\">") != std::string::npos);
    CHECK(html.find("<table>") != std::string::npos);
}

TEST_CASE("markdown images are embedded only from local files")
{
    std::vector<std::string> asked;
    const std::string html = renderMarkdown(
        "![a](pic%20one.png) ![b](https://example.com/x.png)",
        [&](const std::string& path) { asked.push_back(path); return std::string("data:image/png;base64,AA=="); });
    CHECK(asked == std::vector<std::string>{"pic one.png"});
    CHECK(html.find("data:image/png") != std::string::npos);
    CHECK(base64("Man") == "TWFu");
    CHECK(base64("Ma") == "TWE=");
}

TEST_CASE("latex: structure, text and math")
{
    const std::string html = renderLatex(R"tex(\documentclass{article}
\usepackage[utf8]{vietnam}
\newcommand{\R}{\mathbb{R}}
\title{Bao cao}
\begin{document}
\maketitle
\section{Mo dau} % ghi chu
\textbf{Dam} 50\% va $x \in \R$.

\subsection*{Phu}
\begin{itemize}\item mot \begin{enumerate}\item hai\end{enumerate}\item ba\end{itemize}
\begin{align}a &= b \\ c &= d \label{eq}\end{align}
\begin{tabular}{|l|r|}\hline A & B \\ \multicolumn{2}{c}{C} \\ \hline\end{tabular}
\end{document}
)tex");
    auto has = [&](const char* part) { return html.find(part) != std::string::npos; };
    CHECK(has("<h1>Bao cao</h1>"));
    CHECK(has("<h2>1&emsp;Mo dau</h2>"));
    CHECK(has("<h3>Phu</h3>"));
    CHECK(has("<b>Dam</b> 50% va"));
    CHECK(has(R"(<x-equation>\def\R{\mathbb{R}}x \in \R</x-equation>)"));
    CHECK(has(R"(\begin{aligned}a &amp;= b)"));
    CHECK_FALSE(has(R"(\label)"));
    CHECK(has("<ul><li> mot <ol><li> hai"));
    CHECK(has("<td>A</td><td>B</td>"));
    CHECK(has(R"(<td colspan="2">C</td>)"));
    CHECK_FALSE(has("usepackage"));
    CHECK_FALSE(has("ghi chu"));
    CHECK_FALSE(has("vietnam"));
}

TEST_CASE("latex: the source cannot inject HTML or unsafe links")
{
    const std::string html = renderLatex(R"tex(<script>x()</script> \href{javascript:alert(1)}{a} \url{https://a.com/?q="><b>}
\begin{verbatim}
<img src=x> % giu nguyen
\end{verbatim}
$</x-equation><script>$)tex");
    CHECK(html.find("<script") == std::string::npos);
    CHECK(html.find("javascript:") == std::string::npos);
    CHECK(html.find("\"><b>") == std::string::npos);
    CHECK(html.find("&lt;img src=x&gt; % giu nguyen") != std::string::npos);
}

TEST_CASE("latex: broken or hostile input ends")
{
    CHECK_NOTHROW(renderLatex(R"(\newcommand{\a}{\a\a}\a \begin{itemize} $ \[ {{{ \verb)"));
    std::string deep;
    for (int i = 0; i < 5000; ++i) deep += R"(\textbf{)";
    CHECK_NOTHROW(renderLatex(deep));
}

TEST_CASE("the language of pasted text is guessed from its content")
{
    const std::pair<const char*, const char*> samples[] = {
        {"latex", "\\documentclass{article}\n\\begin{document}\nA\n\\end{document}\n"},
        {"latex", "\\section{Mo dau}\nVoi $x$ ta co $\\frac{1}{x}$.\n"},
        {"sql", "SELECT ma_kh, ten_kh\nFROM dmkh\nWHERE status = '1'\n"},
        {"sql", "create procedure dbo.sp_test as\nbegin\n  select 1\nend\n"},
        {"json", "{\n  \"name\": \"a\",\n  \"n\": 1\n}\n"},
        {"python", "import os\n\ndef main():\n    print(os.name)\n"},
        {"javascript", "const a = require('a');\nconsole.log(a);\n"},
        {"typescript", "export interface User {\n  id: number;\n}\nconst u: User = { id: 1 };\n"},
        {"csharp", "using System;\nnamespace A\n{\n    public class B { }\n}\n"},
        {"java", "import java.util.*;\npublic class A {\n  public static void main(String[] a) {}\n}\n"},
        {"cpp", "#include <vector>\nint main() { std::vector<int> v; }\n"},
        {"go", "package main\n\nfunc main() {\n  x := 1\n}\n"},
        {"rust", "fn main() {\n    let mut x = 1;\n    println!(\"{}\", x);\n}\n"},
        {"php", "<?php\necho 'a';\n"},
        {"shell", "#!/bin/bash\necho hi\n"},
        {"html", "<div class=\"a\">\n  <p>x</p>\n</div>\n"},
        {"xml", "<?xml version=\"1.0\"?>\n<a/>\n"},
        {"css", ".a {\n  color: red;\n  margin: 0;\n}\n"},
        {"yaml", "name: build\non:\n  push:\n    branches: main\n"},
        {"markdown", "# Tieu de\n\nXem [day](https://a.vn) va **dam**.\n"},
        {"dockerfile", "FROM alpine:3\nRUN apk add git\n"},
        {"powershell", "$files = Get-ChildItem -Path .\nWrite-Host $files\n"},
        {"batch", "@echo off\nset A=1\n"},
        {"ini", "[server]\nhost = 10.0.0.1\nport = 80\n"},
        {"diff", "--- a/x\n+++ b/x\n@@ -1 +1 @@\n-a\n+b\n"},
        {"text", "Xin chao anh, em gui bao cao thang 12.\nAnh xem giup em nhe.\n"},
        {"text", "Please select the file from the list and update it.\n"},
    };
    for (const auto& [id, content] : samples) {
        INFO(content);
        CHECK(std::string(guessLanguage(content).id) == id);
    }
    CHECK(std::string(guessLanguage(std::string(100000, 'a')).id) == "text");
}

TEST_CASE("release versions are compared as numbers")
{
    CHECK(zen::isNewerVersion("0.10.0", "0.9.1"));
    CHECK(zen::isNewerVersion("1.0", "0.9.9"));
    CHECK_FALSE(zen::isNewerVersion("0.2.0", "0.2.0"));
    CHECK_FALSE(zen::isNewerVersion("0.2", "0.2.0"));
    CHECK_FALSE(zen::isNewerVersion("abc", "0.2.0"));
    CHECK_FALSE(zen::isNewerVersion("0.3.", "0.2.0"));
}

TEST_CASE("a release manifest gives the installer of one platform")
{
    const std::string hash(64, 'a');
    const std::string manifest = "version=0.3.0\r\nwindows_url=https://x/w.exe\nwindows_sha256=" + hash +
                                 "\n\n- one\n- two\n";
    const auto release = zen::parseRelease(manifest, "windows");
    REQUIRE(release);
    CHECK(release->version == "0.3.0");
    CHECK(release->url == "https://x/w.exe");
    CHECK(release->sha256 == hash);
    CHECK(release->notes == "- one\n- two\n");
    CHECK_FALSE(zen::parseRelease(manifest, "macos"));
    CHECK_FALSE(zen::parseRelease("<html>Not Found</html>", "windows"));
}

TEST_CASE("sha256 of a file")
{
    const auto file = std::filesystem::temp_directory_path() / "zen-sha256-test";
    auto digest = [&](const std::string& content) {
        std::ofstream(file, std::ios::binary) << content;
        return zen::sha256OfFile(file);
    };
    CHECK(digest("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(digest("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    // Spans several reads and needs an extra padding block.
    CHECK(digest(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::filesystem::remove(file);
    CHECK(zen::sha256OfFile(file).empty());
}

TEST_CASE("csv: quoted cells, line numbers and blank lines")
{
    const zen::CsvTable table("name,note\r\n\"a, b\",\"say \"\"hi\"\"\nagain\"\r\n\r\nc,,extra\n", ',');
    REQUIRE(table.rows() == 3);
    CHECK(table.columns() == 3);
    CHECK(table.row(0) == std::vector<std::string>{"name", "note"});
    CHECK(table.row(1) == std::vector<std::string>{"a, b", "say \"hi\"\nagain"});
    CHECK(table.row(2) == std::vector<std::string>{"c", "", "extra"});
    CHECK(table.line(1) == 1);
    CHECK(table.line(2) == 4); // the quoted line end and the blank line count
    CHECK(zen::CsvTable("", ',').rows() == 0);
    CHECK(zen::CsvTable("a\rb\r", ',').line(1) == 1);
    CHECK(zen::CsvTable("\"open,1\n2", ',').rows() == 1);
    // A quote in the middle of a cell is only a character.
    CHECK(zen::CsvTable("5\" pipe,x\n", ',').row(0) == std::vector<std::string>{"5\" pipe", "x"});
}

TEST_CASE("csv: the separator is detected")
{
    CHECK(zen::detectDelimiter("a,b,c\n1,2,3\n") == ',');
    CHECK(zen::detectDelimiter("a;b\n1,5;2,7\n3,1;4\n") == ';');
    CHECK(zen::detectDelimiter("a\tb\n1\t2\n") == '\t');
    CHECK(zen::detectDelimiter("a|b|c\n1|2|3\n") == '|');
    CHECK(zen::detectDelimiter("\"x;y;z\",b\n1,2\n") == ',');
    CHECK(zen::detectDelimiter("one column\nonly\n") == ',');
    CHECK(std::string(zen::detectLanguage("data.CSV", "").id) == "csv");
    CHECK(std::string(zen::detectLanguage("data.tsv", "").id) == "csv");
}

TEST_CASE("pdf files are recognised by how they start, and get a file address")
{
    const auto file = std::filesystem::temp_directory_path() / "zeneditor-core-test.bin";
    REQUIRE(zen::writeFile(file, "%PDF-1.7\n").empty());
    CHECK(zen::isPdfFile(file));
    REQUIRE(zen::writeFile(file, "%PDF").empty());
    CHECK_FALSE(zen::isPdfFile(file));
    std::filesystem::remove(file);
    CHECK_FALSE(zen::isPdfFile(file));

    CHECK(zen::fileUrl("C:\\T\xC3\xA0i li\xE1\xBB\x87u\\a#1.pdf") ==
          "file:///C:/T%C3%A0i%20li%E1%BB%87u/a%231.pdf");
    CHECK(zen::fileUrl("\\\\server\\share\\50%.pdf") == "file://server/share/50%25.pdf");
    CHECK(zen::fileUrl("/tmp/a b?.pdf") == "file:///tmp/a%20b%3F.pdf");
}

TEST_CASE("visual basic files, and the two meanings of .cls")
{
    CHECK(std::string(zen::detectLanguage("Form1.FRM", "VERSION 5.00").id) == "vb");
    CHECK(std::string(zen::detectLanguage("Program.vb", "").id) == "vbnet");
    CHECK(std::string(zen::detectLanguage("Sheet1.cls", "VERSION 1.0 CLASS").id) == "vb");
    CHECK(std::string(zen::detectLanguage("mau.cls", "\\NeedsTeXFormat{LaTeX2e}").id) == "latex");
}
