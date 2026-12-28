// Rows and columns of CSV or TSV text. UI independent.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace zen {

// The separator that splits the first records most evenly: , ; tab or |.
char detectDelimiter(std::string_view text);

// Keeps the text and where each record starts; cells are split when asked for,
// so a large file costs little more than its own size.
class CsvTable {
public:
    CsvTable() = default;
    CsvTable(std::string text, char delimiter);

    std::size_t rows() const { return m_rows.size(); }
    std::size_t columns() const { return m_columns; } // of the widest record
    std::vector<std::string> row(std::size_t index) const;
    int line(std::size_t index) const { return m_rows[index].line; } // 0 based, in the text

private:
    struct Record {
        std::size_t offset;
        int line;
    };

    std::string m_text;
    char m_delimiter = ',';
    std::vector<Record> m_rows;
    std::size_t m_columns = 0;
};

} // namespace zen
