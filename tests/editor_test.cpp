// Drives a real (never shown) editor control: load, highlight, save.
#include <filesystem>

#include <catch_amalgamated.hpp>
#include <wx/init.h>
#include <wx/wx.h>

#include "app/MainFrame.h"
#include "editor/EditorCommands.h"
#include "editor/EditorView.h"
#include "editor/Theme.h"
#include "preview/CsvPreview.h"
#include "preview/PdfView.h"
#include "search/TextSearch.h"

using namespace zen;
using namespace std::string_literals;
namespace fs = std::filesystem;

namespace {

struct Sample { const char* file; const char* id; const char* text; };

const Sample kSamples[] = {
    {"a.c", "c", "// c\nint main(void) { return 0; }\n"},
    {"a.cs", "csharp", "public class A { string s = \"x\"; }\n"},
    {"a.vb", "vbnet", "Module M\n  Sub Main() ' c\n  End Sub\nEnd Module\n"},
    {"a.bas", "vb", "Dim x As Long ' c\n"},
    {"a.vba", "vba", "Sub A()\n  Range(\"A1\").Value = 1\nEnd Sub\n"},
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

// A minimal PDF with the given number of empty pages.
std::string samplePdf(int pages)
{
    std::string kids;
    for (int i = 0; i < pages; ++i) kids += std::to_string(3 + i) + " 0 R ";
    std::vector<std::string> objects = {"<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(pages) + " >>"};
    for (int i = 0; i < pages; ++i)
        objects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>");
    std::string pdf = "%PDF-1.4\n", table;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        char entry[32];
        std::snprintf(entry, sizeof entry, "%010zu 00000 n \n", pdf.size());
        table += entry;
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const std::size_t start = pdf.size();
    const std::string size = std::to_string(objects.size() + 1);
    return pdf + "xref\n0 " + size + "\n0000000000 65535 f \n" + table + "trailer\n<< /Size " + size +
           " /Root 1 0 R >>\nstartxref\n" + std::to_string(start) + "\n%%EOF\n";
}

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

TEST_CASE("double click beside the tabs opens a new tab")
{
    Fixture f;
    auto* main = new MainFrame();
    const auto before = main->tabs().GetPageCount();
    wxAuiNotebookEvent event(wxEVT_AUINOTEBOOK_BG_DCLICK, main->tabs().GetId());
    event.SetEventObject(&main->tabs());
    main->tabs().ProcessWindowEvent(event);
    CHECK(main->tabs().GetPageCount() == before + 1);
    delete main;
}

TEST_CASE("edit menu: lines, comments, case and bookmarks")
{
    Fixture f;
    EditorView& e = *f.editor;
    e.SetEOLMode(wxSTC_EOL_LF);
    auto set = [&e](const char* text) { e.SetText(wxString::FromUTF8(text)); e.GotoPos(0); };
    auto get = [&e] { return std::string(e.textView()); };

    set("b\na\nb\n\nc\n");
    transformLines(e, LineCommand::SortAscending);
    CHECK(get() == "\na\nb\nb\nc\n");
    transformLines(e, LineCommand::RemoveDuplicates);
    transformLines(e, LineCommand::RemoveEmpty);
    CHECK(get() == "a\nb\nc\n");
    e.SetSelection(e.PositionFromLine(0), e.PositionFromLine(2)); // first two lines only
    transformLines(e, LineCommand::Reverse);
    CHECK(get() == "b\na\nc\n");

    set("\tx  \n    y\t\n");
    transformLines(e, LineCommand::TrimTrailing);
    CHECK(get() == "\tx\n    y\n");
    e.SetTabWidth(4);
    transformLines(e, LineCommand::TabsToSpaces);
    CHECK(get() == "    x\n    y\n");
    transformLines(e, LineCommand::SpacesToTabs);
    CHECK(get() == "\tx\n\ty\n");

    set("  int a;\n\n    int b;\n");
    const Language& cpp = *findLanguage("cpp");
    e.SetSelection(0, e.GetLength());
    CHECK(toggleComment(e, cpp));
    CHECK(get() == "  // int a;\n\n  //   int b;\n");
    CHECK(toggleComment(e, cpp));
    CHECK(get() == "  int a;\n\n    int b;\n");
    set("<p>x</p>");
    CHECK(toggleComment(e, *findLanguage("html")));
    CHECK(get() == "<!-- <p>x</p> -->");
    CHECK(toggleComment(e, *findLanguage("html")));
    CHECK(get() == "<p>x</p>");
    CHECK_FALSE(toggleComment(e, plainText()));

    set("xin CHÀO bạn");
    e.SelectAll();
    changeCase(e, CaseCommand::Title);
    CHECK(get() == "Xin Chào Bạn");
    changeCase(e, CaseCommand::Invert);
    CHECK(get() == "xIN cHÀO bẠN");
    changeCase(e, CaseCommand::Upper);
    CHECK(get() == "XIN CHÀO BẠN");

    set("một\nhai\nba");
    joinLines(e);
    CHECK(get() == "một hai\nba");
    set("1\n2\n3\n4");
    toggleBookmark(e, 1);
    toggleBookmark(e, 3);
    gotoBookmark(e, true);
    CHECK(e.GetCurrentLine() == 1);
    gotoBookmark(e, true);
    gotoBookmark(e, true);
    CHECK(e.GetCurrentLine() == 1);
    gotoBookmark(e, false);
    CHECK(e.GetCurrentLine() == 3);
    CHECK(summarize(e).words == 4);
}

TEST_CASE("one zoom level for all tabs, and it is remembered")
{
    auto* first = new MainFrame();
    wxCommandEvent in(wxEVT_MENU, wxID_ZOOM_IN), reset(wxEVT_MENU, wxID_ZOOM_100);
    first->ProcessWindowEvent(reset);
    first->ProcessWindowEvent(in);
    first->ProcessWindowEvent(in);
    CHECK(first->editorAt(0)->GetZoom() == 2);
    wxCommandEvent add(wxEVT_MENU, wxID_NEW);
    first->ProcessWindowEvent(add);
    CHECK(first->editorAt(1)->GetZoom() == 2);
    delete first;

    auto* second = new MainFrame();
    CHECK(second->editorAt(0)->GetZoom() == 2);
    second->ProcessWindowEvent(reset);
    delete second;
}

TEST_CASE("tab settings follow the file, else the user's choice")
{
    editorPrefs().tabWidth = 2;
    editorPrefs().useSpaces = true;
    Fixture f;
    CHECK(f.editor->GetTabWidth() == 2);
    CHECK_FALSE(f.editor->GetUseTabs());
    wxString error;
    REQUIRE(f.editor->load(f.write("t.py", "if x:\n\ty = 1\n"), error));
    CHECK(f.editor->GetUseTabs()); // the file uses tabs
    editorPrefs() = EditorPrefs{};
}

TEST_CASE("pasting into a new tab picks the language, unless one was chosen")
{
    Fixture f;
    EditorView& e = *f.editor;
    auto paste = [&e](const char* text) {
        e.SelectAll();
        e.ReplaceSelection(wxString::FromUTF8(text));
        wxTheApp->ProcessPendingEvents();
    };
    paste("SELECT 1\nFROM dmkh\nWHERE a = 1\n");
    CHECK(std::string(e.language().id) == "sql");
    paste("\\section{A}\n\\begin{itemize}\n\\item b\n\\end{itemize}\n");
    CHECK(std::string(e.language().id) == "latex");
    paste("Imports System\nModule M\n    Sub Main()\n    End Sub\nEnd Module\n");
    CHECK(std::string(e.language().id) == "vbnet");
    paste("Sub A()\n    Dim i As Long\n    ActiveSheet.Cells(1, 1).Value = i\nEnd Sub\n");
    CHECK(std::string(e.language().id) == "vba");
    paste("Private Function Tong(a As Long) As Long\n    Dim s As Long\nEnd Function\n");
    CHECK(std::string(e.language().id) == "vb");
    e.chooseLanguage(plainText());
    paste("SELECT 1\nFROM dmkh\nWHERE a = 1\n");
    CHECK(std::string(e.language().id) == "text");
}

TEST_CASE("a csv tab is previewed as a table that follows the text")
{
    Fixture f;
    auto* frame = new MainFrame();
    frame->openFile(f.write("t.csv", "ma;ten\n1;Hàng A\n2;\"Hàng; B\"\n"));
    frame->showPreview(true);
    CsvPreview* table = frame->csvPreview();
    REQUIRE(table);
    CHECK(table->shownRows() == 2);
    CHECK(table->cell(0, 1) == wxString::FromUTF8("Hàng A"));
    CHECK(table->cell(1, 1) == wxString::FromUTF8("Hàng; B"));
    table->setHeaderRow(false);
    CHECK(table->shownRows() == 3);
    CHECK(table->cell(0, 0) == "ma");
    table->setHeaderRow(true);
    EditorView* editor = frame->editorAt(frame->tabs().GetSelection());
    editor->AppendText("3;x;y\n");
    frame->showPreview(true); // without waiting for the typing delay
    CHECK(table->shownRows() == 3);
    CHECK(table->cell(2, 2) == "y");
    frame->Destroy();
}

TEST_CASE("a pdf is shown read only, can be copied and is never rewritten")
{
    Fixture f;
    const std::string bytes = samplePdf(3);
    const wxString path = f.write("t.pdf", bytes);
    wxString error;
    REQUIRE(f.editor->load(path, error));
    REQUIRE(f.editor->pdf());
    CHECK(f.editor->GetReadOnly());
    CHECK(f.editor->GetLength() == 0);
    CHECK_FALSE(f.editor->isModified());
#ifdef __APPLE__
    CHECK(f.editor->pdf()->pageCount() == 3);
#endif
    f.editor->setFormat({Encoding::Utf8, true}); // ignored: nothing to re-encode
    CHECK_FALSE(f.editor->isModified());
    REQUIRE(f.editor->save(path, error));
    CHECK(f.read("t.pdf") == bytes);
    const wxString copy = wxString::FromUTF8((f.dir / "copy.pdf").string().c_str());
    REQUIRE(f.editor->save(copy, error));
    CHECK(f.read("copy.pdf") == bytes);
    CHECK(f.editor->path() == copy);

    // The same tab goes back to being an editor for a text file.
    REQUIRE(f.editor->load(f.write("t.txt", "a\n"), error));
    CHECK_FALSE(f.editor->pdf());
    CHECK_FALSE(f.editor->GetReadOnly());
}
