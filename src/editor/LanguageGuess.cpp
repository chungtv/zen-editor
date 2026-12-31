// Guesses the language of text that has no file name, such as a paste.
#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <regex>
#include <string>
#include <vector>

#include "editor/LanguageRegistry.h"

namespace zen {
namespace {

constexpr std::size_t kSample = 16 * 1024;
constexpr std::size_t kLongestLine = 300; // keeps std::regex away from deep recursion

struct Rule {
    const char* id;
    int points; // for every line that matches, at most three times
    std::regex pattern;
};

const std::vector<Rule>& rules()
{
    static const std::vector<Rule> all = [] {
        std::vector<Rule> r;
        auto add = [&r](const char* id, int points, const char* pattern, bool anyCase = false) {
            auto flags = std::regex::ECMAScript | std::regex::optimize;
            if (anyCase) flags |= std::regex::icase;
            r.push_back({id, points, std::regex(pattern, flags)});
        };

        add("latex", 6, R"(\\(documentclass|usepackage|begin\{|end\{))");
        add("latex", 4, R"(\\(section|subsection|chapter|title|item|frac|sum|int|textbf|emph|label|ref)\b)");

        add("markdown", 3, R"(^#{1,6} [^=;{]+$)");
        add("markdown", 3, R"(^```)");
        add("markdown", 3, R"(\[[^\]]+\]\([^)]+\))");
        add("markdown", 2, R"(^\s*[-*] \[[ x]\] )");
        add("markdown", 2, R"(\*\*[^*]+\*\*)");
        add("markdown", 1, R"(^\s*[-*] \S)");

        add("sql", 5, R"(^\s*(select\s.*\sfrom\s|insert\s+into\s|update\s+\S+\s+set\s|delete\s+from\s|(create|alter|drop)\s+(or\s+alter\s+)?(table|view|procedure|proc|function|trigger|index)\s))", true);
        add("sql", 3, R"(^\s*(select|from|where|group by|order by|inner join|left join|declare @|exec |set nocount)\b)", true);

        add("html", 6, R"(<(!doctype html|html|head|body)\b)", true);
        add("html", 3, R"(</?(div|span|p|a|ul|li|table|tr|td|script|style|meta|link|h[1-6])\b[^>]*>)", true);

        add("python", 5, R"(^\s*def \w+\(.*\)\s*(->\s*[^:]+)?:\s*$)");
        add("python", 5, R"(^\s*from [\w.]+ import )");
        add("python", 4, R"(^\s*class \w+(\(.*\))?:\s*$)");
        add("python", 3, R"(^\s*(elif .*|else|try|except.*|finally|for .+ in .+|while .+|if .+):\s*$)");
        add("python", 3, R"(\bself\.|__name__|^\s*print\()");
        add("python", 2, R"(^\s*import [\w.]+(\s+as \w+)?\s*$)");

        add("javascript", 4, R"(^\s*(const|let|var) [\w{}\[\], ]+\s*=)");
        add("javascript", 4, R"(\bconsole\.\w+\(|\bdocument\.|\bmodule\.exports\b|\brequire\()");
        add("javascript", 4, R"(^\s*(export\s+(default\s+)?)?(async\s+)?function\b)");
        add("javascript", 4, R"(^\s*import .+ from ['"])");
        add("javascript", 3, R"(=>\s*[{(]|===|!==)");

        add("typescript", 7, R"(^\s*(export\s+)?(interface \w+|type \w+(<.*>)?\s*=))");
        add("typescript", 6, R"([(,]\s*\w+\??\s*:\s*(string|number|boolean|any|void)\b|\)\s*:\s*(string|number|boolean|void|Promise<))");

        add("csharp", 7, R"(^\s*using (System|Microsoft)[\w.]*;)");
        add("csharp", 5, R"(^\s*namespace [\w.]+\s*[;{]?\s*$)");
        add("csharp", 4, R"(\bConsole\.Write|\{\s*get;\s*(set;)?|\basync Task\b|^\s*\[\w+(\(.*\))?\]\s*$)");
        add("csharp", 2, R"(^\s*(public|private|protected|internal)\s+(static\s+|async\s+|override\s+)*(class|string|int|void|var|bool)\b)");

        add("java", 7, R"(^\s*import java[\w.]*\*?;|^\s*package [\w.]+;)");
        add("java", 6, R"(\bSystem\.out\.|public static void main\(String)");
        add("java", 3, R"(^\s*@(Override|Autowired|Entity|RestController)\b)");

        add("cpp", 8, R"(^\s*#include\s*[<"])");
        add("cpp", 5, R"(\bstd::|^\s*template\s*<)");
        add("cpp", 3, R"(^\s*int main\s*\(|\bprintf\s*\()");

        add("go", 8, R"(^package \w+\s*$)");
        add("go", 5, R"(^func (\(\w+ \*?\w+\) )?\w+\()");
        add("go", 3, R"(:= )");

        add("rust", 6, R"(^\s*(pub\s+)?fn \w+.*(->|\{))");
        add("rust", 5, R"(\blet mut\b|println!\(|^\s*use (std|crate)::|^\s*impl\b)");

        add("php", 9, R"(<\?php)");
        add("php", 2, R"(\$\w+->\w+)");

        add("shell", 4, R"(^\s*(sudo |apt(-get)? |brew |chmod |export \w+=|echo ["$]))");
        add("shell", 3, R"(^\s*(fi|done|esac)\s*$|\$\{\w+[}:])");
        add("shell", 2, R"(^\s*(cd|ls|mkdir|rm|cp|mv|git|npm|docker|curl) )");

        add("vb", 6, R"(^\s*(End (Sub|Function|If|With|Select|Property)|Option Explicit)\b)");
        add("vb", 5, R"(^\s*((Public|Private|Friend|Protected|Shared|Overrides)\s+)*(Sub|Function) \w+\s*\()");
        add("vb", 4, R"(^\s*(Dim|ReDim) \w+(\([^)]*\))? As |^Attribute VB_)");
        add("vbnet", 8, R"(^\s*Imports [\w.]+\s*$|^\s*End (Class|Module|Namespace|Try)\b)");
        add("vbnet", 5, R"(\bHandles \w+\.\w+|\bConsole\.Write|^\s*(Public |Friend )?(Partial )?(Class|Module|Namespace) \w+\s*$)");
        add("vba", 8, R"(\b(ThisWorkbook|ActiveWorkbook|ActiveSheet|Worksheets\(|DoCmd\.|Application\.ScreenUpdating)|\.Range\(|\bCells\()");

        add("powershell", 6, R"(\b(Get|Set|New|Remove|Write)-[A-Z]\w+|^\s*param\s*\()");
        add("powershell", 2, R"(\$\w+\s*=\s*\S)");

        add("batch", 8, R"(^\s*@echo off\s*$)", true);
        add("batch", 3, R"(^\s*(rem |set \w+=|if not exist |goto ))", true);

        add("dockerfile", 6, R"(^FROM [\w./:-]+(\s+AS \w+)?\s*$)");
        add("dockerfile", 3, R"(^(RUN|COPY|WORKDIR|ENTRYPOINT|CMD|EXPOSE|ENV) )");

        add("css", 3, R"(^\s*[.#]?[\w-]+([\s>.#:,][\w-]+)*\s*\{\s*$)");
        add("css", 4, R"(^\s*(color|background(-color)?|margin(-\w+)?|padding(-\w+)?|display|font(-\w+)?|width|height|border(-\w+)?)\s*:\s*[^;{]+;)");

        add("yaml", 2, R"(^[\w.-]+:(\s+[^;{}]*)?$)");
        add("yaml", 2, R"(^\s+- [\w.-]+:\s)");
        add("yaml", 1, R"(^\s{2,}[\w.-]+:(\s+[^;{}]*)?$)");

        add("ini", 4, R"(^\s*\[[\w .:-]+\]\s*$)");
        add("ini", 2, R"(^\s*[\w.-]+\s*=\s*[^;(){}]*$)");

        add("log", 4, R"(^\[?\d{4}-\d\d-\d\d[ T]\d\d:\d\d:\d\d)");
        add("log", 2, R"(\b(ERROR|WARN|INFO|DEBUG)\b)");
        return r;
    }();
    return all;
}

// A JSON document: braces or brackets around "key": value pairs.
bool looksLikeJson(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");
    const auto last = text.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return false;
    const char open = text[first], close = text[last];
    if (!((open == '{' && close == '}') || (open == '[' && close == ']'))) return false;
    const auto inside = text.find_first_not_of(" \t\r\n", first + 1);
    if (inside == std::string::npos) return false;
    if (text[inside] != '"' && text[inside] != '{' && !(open == '[' && std::isdigit(static_cast<unsigned char>(text[inside]))))
        return false;
    return text.find("\":") != std::string::npos || open == '[';
}

} // namespace

const Language& guessLanguage(std::string_view content)
{
    const std::string text(content.substr(0, kSample));
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return plainText();

    // A shebang or a document header settles it.
    const auto lineEnd = text.find('\n', start);
    const Language& declared = detectLanguage({}, std::string_view(text).substr(start, lineEnd - start));
    if (&declared != &plainText()) return declared;
    if (content.size() <= kSample && looksLikeJson(text)) return *findLanguage("json");
    if (text.compare(start, 4, "--- ") == 0 && text.find("\n@@ ") != std::string::npos) return *findLanguage("diff");

    std::vector<int> hits(rules().size(), 0);
    for (std::size_t pos = start; pos < text.size();) {
        auto end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, std::min(end - pos, kLongestLine));
        if (!line.empty() && line.back() == '\r') line.pop_back();
        for (std::size_t i = 0; i < rules().size(); ++i)
            if (hits[i] < 3 && std::regex_search(line, rules()[i].pattern)) ++hits[i];
        pos = end + 1;
    }

    const Language* best = &plainText();
    int bestScore = 0;
    for (const auto& language : languages()) {
        int score = 0;
        for (std::size_t i = 0; i < rules().size(); ++i)
            if (std::string_view(rules()[i].id) == language.id) score += hits[i] * rules()[i].points;
        // TypeScript is JavaScript plus types.
        if (std::string_view(language.id) == "typescript" && score > 0)
            for (std::size_t i = 0; i < rules().size(); ++i)
                if (std::string_view(rules()[i].id) == "javascript") score += hits[i] * rules()[i].points;
        // VB.NET and VBA add their own signs to the ones of plain VB.
        if ((std::string_view(language.id) == "vbnet" || std::string_view(language.id) == "vba") && score > 0)
            for (std::size_t i = 0; i < rules().size(); ++i)
                if (std::string_view(rules()[i].id) == "vb") score += hits[i] * rules()[i].points;
        if (score > bestScore) {
            bestScore = score;
            best = &language;
        }
    }
    // One weak sign is not enough: ordinary prose stays plain text.
    return bestScore >= 5 ? *best : plainText();
}

} // namespace zen
