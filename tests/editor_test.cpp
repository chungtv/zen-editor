// Drives a real (never shown) editor control: load, highlight, save.
#include <filesystem>

#include <catch_amalgamated.hpp>
#include <wx/init.h>
#include <wx/wx.h>

#include "app/MainFrame.h"
#include "editor/EditorView.h"
#include "search/TextSearch.h"

using namespace zen;
using namespace std::string_literals;
namespace fs = std::filesystem;

namespace {

struct Sample { const char* file; const char* id; const char* text; };

const Sample kSamples[] = {
    {"a.c", "c", "// c\nint main(void) { return 0; }\n"},
    {"a.cs", "csharp", "public class A { string s = \"x\"; }\n"},
    {"a.java", "java", "public class A { int x = 1; }\n"},
    {"a.js", "javascript", "const a = 'x'; // c\n"},
    {"a.ts", "typescript", "interface A { b: string }\n"},
    {"a.py", "python", "def f():\n    return 'x'\n"},
    {"a.go", "go", "package main\nfunc main() {}\n"},
    {"a.rs", "rust", "fn main() { let x = 1; }\n"},
    {"a.php", "php", "<?php echo 'x'; // c\n"},
    {"a.rb", "ruby", "def f\n  'x'\nend\n"},
    {"a.swift", "swift", "let a = \"x\"\n"},
    {"a.kt", "kotlin", "fun main() { val a = 1 }\n"},
    {"a.sql", "sql", "SELECT 1 FROM t -- c\n"},
    {"a.html", "html", "<p class=\"a\">x</p>\n"},
    {"a.css", "css", "p { color: red; }\n"},
    {"a.xml", "xml", "<a b=\"1\">x</a>\n"},
    {"a.json", "json", "{\"a\": 1}\n"},
    {"a.yaml", "yaml", "a: 1 # c\n"},
    {"a.toml", "toml", "[t]\na = 1\n"},
    {"a.ini", "ini", "[s]\nk=v\n"},
    {"a.sh", "shell", "echo \"x\" # c\n"},
    {"a.ps1", "powershell", "$a = \"x\" # c\n"},
    {"a.bat", "batch", "@echo off\nrem c\n"},
    {"Dockerfile", "dockerfile", "FROM alpine # c\n"},
    {"Makefile", "makefile", "# c\nall:\n\techo\n"},
    {"a.md", "markdown", "# title\n\n**b**\n"},
    {"a.tex", "latex", "\\section{A} % c\n"},
    {"a.diff", "diff", "--- a\n+++ b\n@@ -1 +1 @@\n-a\n+b\n"},
};

struct Fixture {
    fs::path dir = fs::temp_directory_path() / "zeneditor-editor-test";
    wxFrame* frame = new wxFrame(nullptr, wxID_ANY, "test");
    EditorView* editor = new EditorView(frame, 1);
    Fixture() { fs::create_directories(dir); }
    ~Fixture() { frame->Destroy(); std::error_code ec; fs::remove_all(dir, ec); }

    wxString write(const char* name, const std::string& bytes)
    {
        REQUIRE(writeFile(dir / name, bytes).empty());
        return wxString::FromUTF8((dir / name).string().c_str());
    }
    std::string read(const char* name)
    {
        std::string bytes;
        REQUIRE(readFile(dir / name, bytes).empty());
        return bytes;
    }
};

} // namespace

TEST_CASE("every language is detected and highlighted")
{
    Fixture f;
    for (const auto& s : kSamples) {
        INFO(s.file);
        wxString error;
        REQUIRE(f.editor->load(f.write(s.file, s.text), error));
        CHECK(std::string(f.editor->language().id) == s.id);
        f.editor->Colourise(0, -1);
        bool styled = false;
        for (int i = 0; i < f.editor->GetLength(); ++i) styled = styled || f.editor->GetStyleAt(i) != 0;
        CHECK(styled);
    }
}

TEST_CASE("open and save without edits keeps the exact bytes")
{
    Fixture f;
    const std::string cases[] = {
        "a\r\nb\r\n", "no newline at end", "mixed\r\nends\n", "\xEF\xBB\xBFwith bom\n",
        "\xFF\xFE" "a\0\r\0\n\0"s, "caf\xE9\n", ""};
    for (const auto& bytes : cases) {
        const wxString path = f.write("x.txt", bytes);
        wxString error;
        REQUIRE(f.editor->load(path, error));
        CHECK_FALSE(f.editor->isModified());
        REQUIRE(f.editor->save(path, error));
        CHECK(f.read("x.txt") == bytes);
    }
}

TEST_CASE("edit, convert line endings, then save")
{
    Fixture f;
    const wxString path = f.write("x.txt", "a\r\nb\r\n");
    wxString error;
    REQUIRE(f.editor->load(path, error));
    CHECK(f.editor->eol() == Eol::CrLf);
    f.editor->AppendText("c");
    CHECK(f.editor->isModified());
    f.editor->setEol(Eol::Lf);
    REQUIRE(f.editor->save(path, error));
    CHECK(f.read("x.txt") == "a\nb\nc");
    CHECK_FALSE(f.editor->isModified());
}

TEST_CASE("large files drop highlighting and small ones get it back")
{
    Fixture f;
    std::string big;
    while (big.size() <= EditorView::kLargeFile) big += "SELECT 1 FROM t;\n";
    wxString error;
    REQUIRE(f.editor->load(f.write("big.sql", big), error));
    CHECK(f.editor->isLarge());
    CHECK(static_cast<std::size_t>(f.editor->GetLength()) == big.size());
    REQUIRE(f.editor->load(f.write("small.sql", "SELECT 1\n"), error));
    CHECK_FALSE(f.editor->isLarge());
    f.editor->Colourise(0, -1);
    CHECK(f.editor->GetStyleAt(0) != 0);
}

TEST_CASE("session brings back tabs, splits, pins and unsaved text")
{
    Fixture f;
    const wxString data = wxString::FromUTF8((f.dir / "session").string().c_str());
    const wxString a = f.write("a.sql", "SELECT 1\r\n");
    const wxString b = f.write("b.py", "x = 1\n");
    const wxString c = f.write("c.txt", "disk\n");

    auto* first = new MainFrame(data);
    first->SetSize(900, 600);
    first->openFile(a);
    first->openFile(b);
    first->openFile(c);
    first->editorAt(2)->AppendText("unsaved");
    first->tabs().SetSelection(1);
    first->split(wxRIGHT);
    first->setPinned(0, true);
    // A never saved tab with text.
    first->tabs().SetSelection(0);
    first->openFile(wxString::FromUTF8((f.dir / "ghost.md").string().c_str()));
    first->editorAt(3)->AppendText(wxString::FromUTF8("# nháp"));
    REQUIRE(first->saveSession());
    const std::size_t panes = first->tabs().GetPagePosition(1).tabCtrl !=
                              first->tabs().GetPagePosition(0).tabCtrl;
    CHECK(panes == 1);
    delete first; // as if the app had been killed

    auto* second = new MainFrame(data);
    REQUIRE(second->tabs().GetPageCount() == 4);
    CHECK(second->editorAt(2)->isModified());
    CHECK(second->editorAt(2)->textView() == "disk\nunsaved");
    CHECK_FALSE(second->editorAt(0)->isModified());
    CHECK(second->editorAt(0)->eol() == Eol::CrLf);
    CHECK(second->editorAt(3)->textView() == "# nháp");
    CHECK(second->tabs().GetPageKind(0) == wxAuiTabKind::Pinned);
    CHECK(second->tabs().GetPagePosition(1).tabCtrl != second->tabs().GetPagePosition(0).tabCtrl);
    CHECK(f.read("c.txt") == "disk\n"); // the file itself was never touched

    // Undo returns to the version on disk, and saving removes the backup.
    second->editorAt(2)->Undo();
    CHECK(second->editorAt(2)->textView() == "disk\n");
    CHECK_FALSE(second->editorAt(2)->isModified());
    second->editorAt(3)->Undo(); // back to empty, so nothing left to keep
    REQUIRE(second->saveSession());
    int backups = 0;
    for (const auto& entry : fs::directory_iterator(f.dir / "session"))
        backups += entry.path().extension() == ".bak";
    CHECK(backups == 0);
    delete second;
}

TEST_CASE("find and replace in the editor")
{
    Fixture f;
    EditorView& e = *f.editor;
    e.SetText("ma_kh = 1; MA_KH = 2; ma_khach = 3;");
    CHECK(findNext(e, {"ma_kh"}, true) == Found::Yes);
    CHECK(e.GetSelectionStart() == 0);
    CHECK(findNext(e, {"ma_kh"}, true) == Found::Yes);
    CHECK(e.GetSelectionStart() == 11);
    CHECK(findNext(e, {"ma_kh"}, false) == Found::Yes);
    CHECK(e.GetSelectionStart() == 0);
    CHECK(findNext(e, {"ma_kh"}, false) == Found::Wrapped);
    CHECK(findNext(e, {"khong co"}, true) == Found::No);
    CHECK(findNext(e, {"(", false, false, true}, true) == Found::BadPattern);

    CHECK(replaceAll(e, {"ma_kh", false, true}, "id") == 2);
    CHECK(e.GetText() == "id = 1; id = 2; ma_khach = 3;");
    e.Undo();
    CHECK(e.GetText() == "ma_kh = 1; MA_KH = 2; ma_khach = 3;");

    CHECK(replaceAll(e, {"(ma)_(kh)", true, false, true}, "\\2_\\1") == 2);
    CHECK(e.GetText() == "kh_ma = 1; MA_KH = 2; kh_maach = 3;");

    e.SetText("a\nb");
    CHECK(replaceAll(e, {"^", false, false, true}, "> ") == 2);
    CHECK(e.GetText() == "> a\n> b");
}

TEST_CASE("files changed elsewhere are picked up, folders open in the tree")
{
    Fixture f;
    const wxString path = f.write("log.txt", "one\n");
    auto* frame = new MainFrame;
    frame->openFile(path);
    frame->openFile(wxString::FromUTF8(f.dir.string().c_str()));
    CHECK_FALSE(frame->folder().empty());
    f.write("log.txt", "one\ntwo\n");
    frame->checkDisk();
    CHECK(frame->editorAt(0)->textView() == "one\ntwo\n");
    CHECK_FALSE(frame->editorAt(0)->isModified());
    delete frame;
}

int main(int argc, char* argv[])
{
    wxApp::SetInstance(new wxApp);
    if (!wxEntryStart(argc, argv)) return 1;
    const int result = Catch::Session().run(argc, argv);
    wxEntryCleanup();
    return result;
}
