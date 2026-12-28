// CSV shown as a table, beside the editor.
#pragma once

#include <functional>
#include <string_view>

#include <wx/dataview.h>
#include <wx/panel.h>

#include "preview/CsvTable.h"

class wxCheckBox;
class wxStaticText;

namespace zen {

class CsvPreview : public wxPanel {
public:
    explicit CsvPreview(wxWindow* parent);

    void show(std::string_view text);
    // Copies the selected row, cells separated by tabs.
    void copySelection();

    // A row was picked; the argument is its line in the text, from 0.
    std::function<void(int)> onPickLine;

    const CsvTable& table() const { return m_table; }
    std::size_t shownRows() const;
    wxString cell(std::size_t row, std::size_t column) const; // of the shown rows
    void setHeaderRow(bool on);

private:
    class Model;

    void rebuild();

    wxCheckBox* m_header = nullptr;
    wxStaticText* m_summary = nullptr;
    wxDataViewCtrl* m_list = nullptr;
    wxObjectDataPtr<Model> m_model;
    CsvTable m_table;
    std::string m_text;
    char m_delimiter = ',';
    std::size_t m_columns = 0; // columns currently in the list
    std::vector<wxString> m_titles;
};

} // namespace zen
