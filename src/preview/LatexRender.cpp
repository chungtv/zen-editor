#include "preview/LatexRender.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <vector>

namespace zen {
namespace {

constexpr int kMaxDepth = 60;

struct Macro {
    int args = 0;
    std::string body;
};

struct State {
    std::map<std::string, Macro> macros; // from \newcommand
    std::string mathDefinitions;         // the same, handed to the math renderer
    std::string title, author, date;
    int section = 0, subsection = 0, subsubsection = 0, chapter = 0;
    int depth = 0, expansions = 0;
};

std::string escape(std::string_view s)
{
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

bool isLetter(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

// Removes comments, keeping verbatim blocks and escaped percent signs.
std::string stripComments(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    bool verbatim = false;
    for (std::size_t pos = 0; pos < s.size();) {
        auto end = s.find('\n', pos);
        if (end == std::string_view::npos) end = s.size();
        std::string_view line = s.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        bool comment = false;
        if (!verbatim) {
            for (std::size_t i = 0; i < line.size(); ++i) {
                if (line[i] == '\\') ++i;
                else if (line[i] == '%') {
                    line = line.substr(0, i);
                    comment = true;
                    break;
                }
            }
        }
        for (const char* env : {"verbatim", "lstlisting", "minted"}) {
            if (line.find(std::string("\\begin{") + env) != std::string_view::npos) verbatim = true;
            if (line.find(std::string("\\end{") + env) != std::string_view::npos) verbatim = false;
        }
        // A line holding only a comment must not end the paragraph.
        if (!(comment && line.find_first_not_of(" \t") == std::string_view::npos)) {
            out += line;
            out += '\n';
        }
        pos = end + 1;
    }
    return out;
}

void skipSpace(std::string_view s, std::size_t& i)
{
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n')) ++i;
}

// Reads "{...}" (or "[...]") after optional blanks. Without one, returns false.
bool readDelimited(std::string_view s, std::size_t& i, char open, char close, std::string_view& out)
{
    std::size_t p = i;
    skipSpace(s, p);
    if (p >= s.size() || s[p] != open) return false;
    int depth = 0;
    for (std::size_t q = p; q < s.size(); ++q) {
        if (s[q] == '\\') { ++q; continue; }
        if (s[q] == '{') ++depth;
        else if (s[q] == '}') --depth;
        if (s[q] == close && ((close == '}' && depth == 0) || (close != '}' && depth <= 0 && q > p))) {
            out = s.substr(p + 1, q - p - 1);
            i = q + 1;
            return true;
        }
    }
    out = s.substr(p + 1); // unbalanced: take the rest
    i = s.size();
    return true;
}

std::string_view group(std::string_view s, std::size_t& i)
{
    std::string_view out;
    if (readDelimited(s, i, '{', '}', out)) return out;
    skipSpace(s, i);
    if (i >= s.size()) return {};
    const std::size_t start = i++;
    if (s[start] == '\\')
        while (i < s.size() && isLetter(s[i])) ++i;
    else
        while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return s.substr(start, i - start);
}

std::string_view optional(std::string_view s, std::size_t& i)
{
    std::string_view out;
    readDelimited(s, i, '[', ']', out);
    return out;
}

// The text up to the matching \end{name}; "i" ends up behind it.
std::string_view environmentBody(std::string_view s, std::size_t& i, const std::string& name)
{
    const std::string open = "\\begin{" + name + "}", close = "\\end{" + name + "}";
    int depth = 1;
    std::size_t p = i;
    while (true) {
        const auto end = s.find(close, p);
        if (end == std::string_view::npos) {
            const auto body = s.substr(std::min(i, s.size()));
            i = s.size();
            return body;
        }
        const auto nested = s.find(open, p);
        if (nested != std::string_view::npos && nested < end) {
            ++depth;
            p = nested + open.size();
            continue;
        }
        p = end + close.size();
        if (--depth == 0) {
            const auto body = s.substr(i, end - i);
            i = p;
            return body;
        }
    }
}

void equation(std::string& out, const State& st, std::string_view tex, bool display)
{
    out += display ? "<x-equation type=\"display\">" : "<x-equation>";
    out += escape(st.mathDefinitions);
    // Labels mean nothing to the math renderer.
    std::string body(tex);
    for (auto p = body.find("\\label{"); p != std::string::npos; p = body.find("\\label{", p)) {
        const auto q = body.find('}', p);
        body.erase(p, q == std::string::npos ? std::string::npos : q - p + 1);
    }
    out += escape(body);
    out += "</x-equation>";
}

void render(std::string_view s, State& st, std::string& out);

std::string rendered(std::string_view s, State& st)
{
    std::string out;
    render(s, st, out);
    return out;
}

void wrap(std::string& out, State& st, std::string_view inner, const char* open, const char* close)
{
    out += open;
    render(inner, st, out);
    out += close;
}

// Splits at top level on "&" or "\\", skipping braces and nested environments.
std::vector<std::string_view> split(std::string_view s, bool rows)
{
    std::vector<std::string_view> parts;
    int braces = 0, envs = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\') {
            if (s.substr(i).starts_with("\\begin{")) ++envs;
            if (s.substr(i).starts_with("\\end{")) --envs;
            if (rows && braces == 0 && envs == 0 && i + 1 < s.size() && s[i + 1] == '\\') {
                parts.push_back(s.substr(start, i - start));
                start = i + 2;
            }
            ++i;
        } else if (s[i] == '{') {
            ++braces;
        } else if (s[i] == '}') {
            --braces;
        } else if (!rows && s[i] == '&' && braces == 0 && envs == 0) {
            parts.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    parts.push_back(s.substr(std::min(start, s.size())));
    return parts;
}

// Removes each occurrence of a command, with its {argument} when it has one.
void erase(std::string& text, std::string_view command, bool argument)
{
    for (auto p = text.find(command); p != std::string::npos; p = text.find(command, p)) {
        std::size_t length = command.size();
        if (argument) {
            const auto q = text.find('}', p);
            length = q == std::string::npos ? std::string::npos : q - p + 1;
        }
        text.erase(p, length);
    }
}

void table(std::string_view body, State& st, std::string& out)
{
    out += "<table>";
    for (std::string_view row : split(body, true)) {
        std::size_t i = 0;
        optional(row, i); // row spacing such as \\[2pt]
        std::string cleaned(row.substr(i));
        for (const char* rule : {"\\hline", "\\toprule", "\\midrule", "\\bottomrule"}) erase(cleaned, rule, false);
        for (const char* rule : {"\\cline", "\\cmidrule"}) erase(cleaned, rule, true);
        if (cleaned.find_first_not_of(" \t\n") == std::string::npos) continue;
        out += "<tr>";
        for (std::string_view cell : split(cleaned, false)) {
            // Blank lines around a cell must not become paragraph breaks.
            const auto first = cell.find_first_not_of(" \t\n");
            cell = first == std::string_view::npos
                       ? std::string_view()
                       : cell.substr(first, cell.find_last_not_of(" \t\n") - first + 1);
            std::size_t p = 0;
            if (cell.substr(p).starts_with("\\multicolumn")) {
                p += 12;
                const std::string span(group(cell, p));
                group(cell, p); // column specification
                const std::string_view text = group(cell, p);
                out += "<td colspan=\"" + std::to_string(std::max(1, std::atoi(span.c_str()))) + "\">";
                render(text, st, out);
                out += "</td>";
            } else {
                wrap(out, st, cell, "<td>", "</td>");
            }
        }
        out += "</tr>";
    }
    out += "</table>";
}

void list(std::string_view body, State& st, std::string& out, const char* tag)
{
    out += std::string("<") + tag + ">";
    // Find each \item at this level; nested lists keep theirs.
    std::vector<std::size_t> items;
    int envs = 0;
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i] != '\\') continue;
        const auto rest = body.substr(i);
        if (rest.starts_with("\\begin{")) ++envs;
        else if (rest.starts_with("\\end{")) --envs;
        else if (envs == 0 && rest.starts_with("\\item") && (rest.size() == 5 || !isLetter(rest[5])))
            items.push_back(i);
        ++i;
    }
    for (std::size_t k = 0; k < items.size(); ++k) {
        const std::size_t start = items[k] + 5;
        const std::size_t end = k + 1 < items.size() ? items[k + 1] : body.size();
        const std::string_view item = body.substr(start, end - start);
        std::size_t p = 0;
        std::string_view label;
        const bool labelled = readDelimited(item, p, '[', ']', label);
        out += labelled ? "<li class=\"labelled\">" : "<li>";
        if (labelled) wrap(out, st, label, "<b>", "</b> ");
        render(item.substr(p), st, out);
        out += "</li>";
    }
    out += std::string("</") + tag + ">";
}

void environment(const std::string& name, std::string_view s, std::size_t& i, State& st, std::string& out)
{
    const std::string_view body = environmentBody(s, i, name);
    std::string base = name;
    if (!base.empty() && base.back() == '*') base.pop_back();

    std::size_t p = 0;
    if (base == "verbatim" || base == "Verbatim" || base == "lstlisting" || base == "minted") {
        std::string_view ignored;
        if (!body.empty() && body[0] == '[') readDelimited(body, p, '[', ']', ignored);
        if (base == "minted") group(body, p);
        if (p < body.size() && body[p] == '\n') ++p;
        out += "<pre><code>" + escape(body.substr(p)) + "</code></pre>";
    } else if (base == "equation" || base == "displaymath" || base == "math") {
        equation(out, st, body, base != "math");
    } else if (base == "align" || base == "flalign" || base == "eqnarray" || base == "alignat") {
        if (base == "alignat") group(body, p);
        equation(out, st, "\\begin{aligned}" + std::string(body.substr(p)) + "\\end{aligned}", true);
    } else if (base == "gather" || base == "multline") {
        equation(out, st, "\\begin{gathered}" + std::string(body) + "\\end{gathered}", true);
    } else if (base == "itemize" || base == "description") {
        list(body, st, out, "ul");
    } else if (base == "enumerate") {
        list(body, st, out, "ol");
    } else if (base == "tabular" || base == "tabularx" || base == "longtable") {
        optional(body, p);
        if (base == "tabularx") group(body, p);
        group(body, p); // column specification
        table(body.substr(p), st, out);
    } else if (base == "quote" || base == "quotation" || base == "verse") {
        wrap(out, st, body, "<blockquote>", "</blockquote>");
    } else if (base == "abstract") {
        wrap(out, st, body, "<blockquote><b>Tóm tắt.</b> ", "</blockquote>");
    } else if (base == "center") {
        wrap(out, st, body, "<div class=\"center\">", "</div>");
    } else if (base == "tikzpicture" || base == "picture" || base == "pgfpicture") {
        out += "<div class=\"notice\">[Hình vẽ " + escape(name) + ": không xem trước được]</div>";
    } else if (base == "thebibliography") {
        group(body, p);
        out += "<h2>Tài liệu tham khảo</h2>";
        std::string items(body.substr(p));
        for (auto q = items.find("\\bibitem"); q != std::string::npos; q = items.find("\\bibitem", q)) {
            std::size_t after = q + 8;
            group(items, after); // the citation key
            items.replace(q, after - q, "\\item ");
        }
        list(items, st, out, "ol");
    } else {
        static const std::map<std::string, std::string> theorems = {
            {"theorem", "Định lý"}, {"lemma", "Bổ đề"}, {"proposition", "Mệnh đề"},
            {"corollary", "Hệ quả"}, {"definition", "Định nghĩa"}, {"example", "Ví dụ"},
            {"remark", "Nhận xét"}, {"proof", "Chứng minh"}};
        if (const auto found = theorems.find(base); found != theorems.end()) {
            const std::string_view note = optional(body, p);
            out += "<div class=\"block\"><b>" + found->second;
            if (!note.empty()) out += " (" + rendered(note, st) + ")";
            out += ".</b> ";
            render(body.substr(p), st, out);
            out += "</div>";
        } else {
            // figure, table, minipage and anything unknown: show the content.
            optional(body, p);
            if (base == "minipage" || base == "columns" || base == "column") group(body, p);
            wrap(out, st, body.substr(p), "<div>", "</div>");
        }
    }
}

void heading(std::string_view s, std::size_t& i, State& st, std::string& out, const std::string& name)
{
    bool starred = false;
    if (i < s.size() && s[i] == '*') { starred = true; ++i; }
    optional(s, i); // short title
    const std::string_view text = group(s, i);
    std::string number;
    int level = 2;
    if (name == "part") level = 1;
    if (name == "chapter") {
        level = 1;
        if (!starred) { number = std::to_string(++st.chapter); st.section = 0; }
    }
    const std::string prefix = st.chapter ? std::to_string(st.chapter) + "." : "";
    if (name == "section" && !starred) {
        number = prefix + std::to_string(++st.section);
        st.subsection = 0;
    }
    if (name == "subsection") {
        level = 3;
        if (!starred) {
            number = prefix + std::to_string(st.section) + "." + std::to_string(++st.subsection);
            st.subsubsection = 0;
        }
    }
    if (name == "subsubsection") {
        level = 4;
        if (!starred)
            number = prefix + std::to_string(st.section) + "." + std::to_string(st.subsection) + "." +
                     std::to_string(++st.subsubsection);
    }
    const std::string tag = "h" + std::to_string(level);
    out += "<" + tag + ">";
    if (!number.empty()) out += number + "&emsp;";
    render(text, st, out);
    out += "</" + tag + ">";
}

void link(std::string& out, std::string_view url, const std::string& text)
{
    std::string address;
    for (std::size_t i = 0; i < url.size(); ++i) {
        if (url[i] == '\\' && i + 1 < url.size()) ++i; // \% \# \_
        address += url[i];
    }
    const bool safe = address.starts_with("http://") || address.starts_with("https://") ||
                      address.starts_with("mailto:");
    out += safe ? "<a href=\"" + escape(address) + "\">" + text + "</a>" : text;
}

void command(const std::string& name, std::string_view s, std::size_t& i, State& st, std::string& out)
{
    static const std::map<std::string, std::pair<const char*, const char*>> styles = {
        {"textbf", {"<b>", "</b>"}},     {"textit", {"<i>", "</i>"}},
        {"emph", {"<em>", "</em>"}},     {"texttt", {"<code>", "</code>"}},
        {"underline", {"<u>", "</u>"}},  {"textsc", {"<span class=\"caps\">", "</span>"}},
        {"footnote", {"<small> (", ")</small>"}},
        {"caption", {"<div class=\"caption\">", "</div>"}},
        {"centerline", {"<div class=\"center\">", "</div>"}}};
    // Commands whose arguments must not appear in the text.
    static const std::map<std::string, int> hidden = {
        {"documentclass", 1}, {"usepackage", 1},  {"label", 1},       {"vspace", 1},
        {"hspace", 1},        {"pagestyle", 1},   {"thispagestyle", 1}, {"setlength", 2},
        {"addtolength", 2},   {"setcounter", 2},  {"bibliographystyle", 1}, {"graphicspath", 1},
        {"geometry", 1},      {"hypersetup", 1},  {"newtheorem", 2},  {"theoremstyle", 1},
        {"color", 1},         {"pagenumbering", 1}, {"linespread", 1}, {"usetikzlibrary", 1},
        {"lstset", 1}};
    static const std::map<std::string, const char*> symbols = {
        {"LaTeX", "LaTeX"}, {"TeX", "TeX"},     {"ldots", "…"},
        {"dots", "…"},      {"quad", "&emsp;"}, {"qquad", "&emsp;&emsp;"}, {"textbackslash", "\\"},
        {"copyright", "©"}, {"textbullet", "•"}, {"S", "§"},          {"P", "¶"},
        {"par", "<span class=\"pb\"></span>"}, {"newline", "<br>"}, {"linebreak", "<br>"},
        {"newpage", "<hr>"}, {"clearpage", "<hr>"}, {"hrule", "<hr>"}, {"textemdash", "—"},
        {"textendash", "–"}};

    if (const auto style = styles.find(name); style != styles.end()) {
        if (i < s.size() && s[i] == '*') ++i;
        optional(s, i);
        wrap(out, st, group(s, i), style->second.first, style->second.second);
        return;
    }
    if (const auto skip = hidden.find(name); skip != hidden.end()) {
        if (i < s.size() && s[i] == '*') ++i;
        optional(s, i);
        for (int k = 0; k < skip->second; ++k) group(s, i);
        optional(s, i);
        return;
    }
    if (const auto symbol = symbols.find(name); symbol != symbols.end()) {
        out += symbol->second;
        if (s.substr(i).starts_with("{}")) i += 2;
        return;
    }
    if (name == "part" || name == "chapter" || name == "section" || name == "subsection" ||
        name == "subsubsection") {
        heading(s, i, st, out, name);
    } else if (name == "paragraph" || name == "subparagraph") {
        wrap(out, st, group(s, i), "<span class=\"pb\"></span><b>", "</b> ");
    } else if (name == "title") {
        st.title = rendered(group(s, i), st);
    } else if (name == "author") {
        st.author = rendered(group(s, i), st);
    } else if (name == "date") {
        st.date = rendered(group(s, i), st);
    } else if (name == "maketitle") {
        out += "<div class=\"title\"><h1>" + st.title + "</h1><div>" + st.author + "</div><div>" +
               st.date + "</div></div>";
    } else if (name == "href") {
        const std::string_view url = group(s, i);
        link(out, url, rendered(group(s, i), st));
    } else if (name == "url") {
        const std::string_view url = group(s, i);
        link(out, url, escape(url));
    } else if (name == "includegraphics") {
        optional(s, i);
        const std::string_view file = group(s, i);
        out += "<img src=\"" + escape(file) + "\" alt=\"" + escape(file) + "\">";
    } else if (name == "ref" || name == "eqref" || name == "pageref" || name == "cite" ||
               name == "citep" || name == "citet" || name == "autoref") {
        optional(s, i);
        out += "<span class=\"ref\">[" + escape(group(s, i)) + "]</span>";
    } else if (name == "input" || name == "include" || name == "bibliography") {
        out += "<div class=\"notice\">[Chèn file: " + escape(group(s, i)) + "]</div>";
    } else if (name == "textcolor" || name == "colorbox") {
        group(s, i);
        render(group(s, i), st, out);
    } else if (name == "verb") {
        if (i < s.size() && s[i] == '*') ++i;
        if (i < s.size()) {
            const auto end = s.find(s[i], i + 1);
            const auto stop = end == std::string_view::npos ? s.size() : end;
            out += "<code>" + escape(s.substr(i + 1, stop - i - 1)) + "</code>";
            i = stop == s.size() ? stop : stop + 1;
        }
    } else if (name == "newcommand" || name == "renewcommand" || name == "providecommand") {
        if (i < s.size() && s[i] == '*') ++i;
        const std::string_view target = group(s, i);
        const std::string count(optional(s, i));
        const std::string_view fallback = optional(s, i);
        const std::string_view body = group(s, i);
        if (target.size() > 1 && target[0] == '\\' && fallback.empty()) {
            const Macro macro{std::clamp(std::atoi(count.c_str()), 0, 9), std::string(body)};
            st.mathDefinitions += "\\def" + std::string(target);
            for (int k = 1; k <= macro.args; ++k) st.mathDefinitions += "#" + std::to_string(k);
            st.mathDefinitions += "{" + macro.body + "}";
            st.macros[std::string(target.substr(1))] = macro;
        }
    } else if (const auto macro = st.macros.find(name); macro != st.macros.end()) {
        const std::string body = macro->second.body;
        std::vector<std::string_view> args;
        for (int k = 0; k < macro->second.args; ++k) args.push_back(group(s, i));
        std::string expanded;
        for (std::size_t p = 0; p < body.size() && expanded.size() < 100000; ++p) {
            if (body[p] == '#' && p + 1 < body.size() && body[p + 1] >= '1' &&
                body[p + 1] - '1' < static_cast<int>(args.size())) {
                expanded += args[body[++p] - '1'];
            } else {
                expanded += body[p];
            }
        }
        // Guards against a macro that expands to itself.
        if (++st.expansions < 2000 && expanded.size() < 100000) render(expanded, st, out);
    }
    // Any other command is dropped; a following {argument} shows as text.
}

void render(std::string_view s, State& st, std::string& out)
{
    if (st.depth >= kMaxDepth) return;
    ++st.depth;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '\\') {
            if (++i >= s.size()) break;
            const char next = s[i];
            if (isLetter(next)) {
                const std::size_t start = i;
                while (i < s.size() && isLetter(s[i])) ++i;
                const std::string name(s.substr(start, i - start));
                if (name == "begin") {
                    const std::string env(group(s, i));
                    environment(env, s, i, st, out);
                } else if (name == "end") {
                    group(s, i);
                } else {
                    command(name, s, i, st, out);
                }
                continue;
            }
            ++i;
            if (next == '[' || next == '(') {
                const std::string close = next == '[' ? "\\]" : "\\)";
                auto end = s.find(close, i);
                if (end == std::string_view::npos) end = s.size();
                equation(out, st, s.substr(i, end - i), next == '[');
                i = std::min(s.size(), end + 2);
            } else if (next == '\\') {
                if (i < s.size() && s[i] == '*') ++i;
                if (i < s.size() && s[i] == '[') optional(s, i);
                out += "<br>";
            } else if (std::string_view("'\x60^\"~").find(next) != std::string_view::npos) {
                // Accents: the letter followed by the combining mark.
                const char* mark = next == '\'' ? "\xCC\x81" : next == '\x60' ? "\xCC\x80"
                                 : next == '^' ? "\xCC\x82" : next == '"' ? "\xCC\x88" : "\xCC\x83";
                out += escape(group(s, i));
                out += mark;
            } else if (next == ',' || next == ' ' || next == ';' || next == '\n') {
                out += ' ';
            } else if (next != '-' && next != '/' && next != '@') {
                out += escape(s.substr(i - 1, 1)); // \% \& \$ \# \_ \{ \}
            }
        } else if (c == '$') {
            const bool display = i + 1 < s.size() && s[i + 1] == '$';
            const std::size_t start = i + (display ? 2 : 1);
            std::size_t end = start;
            while (end < s.size() && !(s[end] == '$' && (!display || (end + 1 < s.size() && s[end + 1] == '$'))))
                end += s[end] == '\\' ? 2 : 1;
            if (end >= s.size()) { out += '$'; ++i; continue; }
            equation(out, st, s.substr(start, end - start), display);
            i = end + (display ? 2 : 1);
        } else if (c == '{' || c == '}') {
            ++i;
        } else if (c == '\n') {
            std::size_t p = i + 1;
            while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
            if (p < s.size() && s[p] == '\n') {
                out += "<span class=\"pb\"></span>";
                skipSpace(s, p);
                i = p;
            } else {
                out += '\n';
                ++i;
            }
        } else if (c == '~') {
            out += "&nbsp;";
            ++i;
        } else if (s.substr(i).starts_with("---")) {
            out += "—";
            i += 3;
        } else if (s.substr(i).starts_with("--")) {
            out += "–";
            i += 2;
        } else if (s.substr(i).starts_with("\x60\x60")) {
            out += "“";
            i += 2;
        } else if (s.substr(i).starts_with("''")) {
            out += "”";
            i += 2;
        } else {
            out += escape(s.substr(i, 1));
            ++i;
        }
    }
    --st.depth;
}

} // namespace

std::string renderLatex(std::string_view source, const ImageLoader& images)
{
    const std::string clean = stripComments(source);
    std::string_view text = clean;
    State st;
    std::string out;

    const std::string_view begin = "\\begin{document}";
    if (const auto start = text.find(begin); start != std::string_view::npos) {
        std::string preamble; // only its definitions matter
        render(text.substr(0, start), st, preamble);
        std::size_t i = start + begin.size();
        text = environmentBody(text, i, "document");
    }
    render(text, st, out);
    embedImages(out, images);
    return out;
}

} // namespace zen
