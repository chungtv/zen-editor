#include "preview/CsvTable.h"

#include <algorithm>
#include <utility>

namespace zen {
namespace {

// Reads the record at `at` and returns where the next one starts. A quote opens
// a quoted cell only at its start; inside, "" is a quote and line ends belong to
// the cell. `lines` counts every line end passed.
std::size_t readRecord(std::string_view text, std::size_t at, char delimiter,
                       std::vector<std::string>* cells, std::size_t& count, int& lines)
{
    bool quoted = false, start = true;
    std::string cell;
    count = 1;
    auto endCell = [&] {
        if (cells) cells->push_back(std::move(cell));
        cell.clear();
    };
    while (at < text.size()) {
        const char c = text[at++];
        const bool lineEnd = c == '\n' || (c == '\r' && (at >= text.size() || text[at] != '\n'));
        if (lineEnd) ++lines;
        if (quoted) {
            if (c != '"') {
                if (cells) cell += c;
            } else if (at < text.size() && text[at] == '"') {
                if (cells) cell += c;
                ++at;
            } else {
                quoted = false;
            }
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (c == '\r' && !lineEnd) continue; // the \n of the pair ends the record
            break;
        }
        if (c == delimiter) {
            endCell();
            ++count;
            start = true;
            continue;
        }
        if (c == '"' && start) quoted = true;
        else if (cells) cell += c;
        start = false;
    }
    endCell();
    return at;
}

bool blank(std::string_view text, std::size_t at) { return text[at] == '\r' || text[at] == '\n'; }

} // namespace

char detectDelimiter(std::string_view text)
{
    constexpr int kSample = 50;
    char best = ',';
    std::size_t bestScore = 0;
    for (const char delimiter : {',', ';', '\t', '|'}) {
        std::vector<std::size_t> counts;
        int lines = 0;
        for (std::size_t at = 0; at < text.size() && counts.size() < kSample;) {
            const bool empty = blank(text, at);
            std::size_t count = 0;
            at = readRecord(text, at, delimiter, nullptr, count, lines);
            if (!empty) counts.push_back(count);
        }
        if (counts.empty() || counts.front() < 2) continue;
        // Records agreeing with the header matter most, then the number of columns.
        const auto same = static_cast<std::size_t>(std::count(counts.begin(), counts.end(), counts.front()));
        const std::size_t score = same * 1000 / counts.size() * 10000 + counts.front();
        if (score > bestScore) {
            bestScore = score;
            best = delimiter;
        }
    }
    return best;
}

CsvTable::CsvTable(std::string text, char delimiter) : m_text(std::move(text)), m_delimiter(delimiter)
{
    int line = 0;
    for (std::size_t at = 0; at < m_text.size();) {
        const Record record{at, line};
        const bool empty = blank(m_text, at);
        std::size_t count = 0;
        at = readRecord(m_text, at, m_delimiter, nullptr, count, line);
        if (empty) continue;
        m_rows.push_back(record);
        m_columns = std::max(m_columns, count);
    }
}

std::vector<std::string> CsvTable::row(std::size_t index) const
{
    std::vector<std::string> cells;
    std::size_t count = 0;
    int lines = 0;
    readRecord(m_text, m_rows[index].offset, m_delimiter, &cells, count, lines);
    return cells;
}

} // namespace zen
