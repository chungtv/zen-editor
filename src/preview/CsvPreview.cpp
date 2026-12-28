#include "preview/CsvPreview.h"

#include <algorithm>

#include <wx/checkbox.h>
#include <wx/clipbrd.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "app/UiText.h"
#ifdef __WXOSX__
#include "preview/CsvColumns_mac.h"
#endif

namespace zen {
namespace {

// Far more than can be read on screen; a file with more is shown cut.
constexpr std::size_t kMaxColumns = 200;

wxString oneLine(const std::string& cell)
{
    wxString text = wxString::FromUTF8(cell.data(), cell.size());
    text.Replace("\r\n", " ");
    text.Replace("\n", " ");
    text.Replace("\r", " ");
    return text;
}

} // namespace

// Column 0 is the row number.
class CsvPreview::Model : public wxDataViewVirtualListModel {
public:
    explicit Model(const CsvTable& table) : m_table(table) {}

    std::size_t first = 0; // records before this one are the header

    void GetValueByRow(wxVariant& value, unsigned row, unsigned column) const override
    {
        if (column == 0) {
            value = wxString::Format("%u", row + 1);
            return;
        }
        // The control asks for one cell at a time, a row after the other.
        if (row != m_cached) {
            m_cells = m_table.row(first + row);
            m_cached = row;
        }
        value = column - 1 < m_cells.size() ? oneLine(m_cells[column - 1]) : wxString();
    }
    bool SetValueByRow(const wxVariant&, unsigned, unsigned) override { return false; }

    void reset(std::size_t rows)
    {
        m_cached = static_cast<unsigned>(-1);
        Reset(static_cast<unsigned>(rows));
    }

private:
    const CsvTable& m_table;
    mutable std::vector<std::string> m_cells;
    mutable unsigned m_cached = static_cast<unsigned>(-1);
};

CsvPreview::CsvPreview(wxWindow* parent) : wxPanel(parent)
{
    const int gap = FromDIP(6);
    auto* top = new wxBoxSizer(wxHORIZONTAL);
    m_header = new wxCheckBox(this, wxID_ANY, U("Dòng đầu là tiêu đề"));
    m_header->SetValue(true);
    m_summary = new wxStaticText(this, wxID_ANY, wxEmptyString);
    top->Add(m_header, 0, wxALIGN_CENTER_VERTICAL);
    top->AddStretchSpacer();
    top->Add(m_summary, 0, wxALIGN_CENTER_VERTICAL);

    m_list = new wxDataViewCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxDV_ROW_LINES | wxDV_VERT_RULES | wxBORDER_NONE);
    m_model = new Model(m_table);
    m_list->AssociateModel(m_model.get());

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(top, 0, wxEXPAND | wxALL, gap);
    all->Add(m_list, 1, wxEXPAND);
    SetSizer(all);

    m_header->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { rebuild(); });
    m_list->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent& e) {
        if (!e.GetItem().IsOk() || !onPickLine) return;
        const std::size_t row = m_model->first + m_model->GetRow(e.GetItem());
        if (row < m_table.rows()) onPickLine(m_table.line(row));
    });
}

void CsvPreview::show(std::string_view text)
{
    if (text == m_text) return;
    m_text = text;
    m_delimiter = detectDelimiter(m_text);
    m_table = CsvTable(m_text, m_delimiter);
    rebuild();
}

void CsvPreview::setHeaderRow(bool on)
{
    m_header->SetValue(on);
    rebuild();
}

std::size_t CsvPreview::shownRows() const { return m_table.rows() - m_model->first; }

wxString CsvPreview::cell(std::size_t row, std::size_t column) const
{
    wxVariant value;
    m_model->GetValueByRow(value, static_cast<unsigned>(row), static_cast<unsigned>(column + 1));
    return value.GetString();
}

void CsvPreview::rebuild()
{
    const wxDataViewItem picked = m_list->GetSelection();
    const unsigned keep = picked.IsOk() ? m_model->GetRow(picked) : 0;

    const bool header = m_header->GetValue() && m_table.rows() > 0;
    m_model->first = header ? 1 : 0;
    const std::size_t columns = std::min(m_table.columns(), kMaxColumns);
    const std::vector<std::string> names = header ? m_table.row(0) : std::vector<std::string>();
    std::vector<wxString> titles;
    for (std::size_t i = 0; i < columns; ++i)
        titles.push_back(i < names.size() && !names[i].empty() ? oneLine(names[i])
                                                               : wxString::Format(U("Cột %zu"), i + 1));

    // Columns stay while typing inside cells, so widths set by hand are kept.
    if (columns != m_columns || titles != m_titles) {
        m_list->ClearColumns();
        m_columns = columns;
        m_titles = titles;
        // Wide enough for what the first rows hold, within limits.
        std::vector<int> widths;
        for (const auto& title : titles) widths.push_back(GetTextExtent(title).x);
        for (std::size_t r = m_model->first; r < std::min<std::size_t>(m_table.rows(), 100); ++r) {
            const auto cells = m_table.row(r);
            for (std::size_t i = 0; i < std::min(columns, cells.size()); ++i)
                widths[i] = std::max(widths[i], GetTextExtent(oneLine(cells[i].substr(0, 200))).x);
        }
        if (columns) {
            std::vector<int> shown{FromDIP(52)};
            m_list->AppendTextColumn("#", 0, wxDATAVIEW_CELL_INERT, shown.front(), wxALIGN_RIGHT, 0);
            for (std::size_t i = 0; i < columns; ++i) {
                shown.push_back(std::clamp(widths[i] + FromDIP(18), FromDIP(56), FromDIP(320)));
                m_list->AppendTextColumn(titles[i], static_cast<unsigned>(i + 1), wxDATAVIEW_CELL_INERT,
                                         shown.back(), wxALIGN_LEFT, wxDATAVIEW_COL_RESIZABLE);
            }
#ifdef __WXOSX__
            keepColumnWidths(m_list, shown);
#endif
        }
    }
    const std::size_t rows = columns ? m_table.rows() - m_model->first : 0;
    m_model->reset(rows);
    if (picked.IsOk() && keep < rows) m_list->EnsureVisible(m_model->GetItem(keep));

    wxString delimiter(m_delimiter);
    if (m_delimiter == '\t') delimiter = "Tab";
    wxString summary = wxString::Format(U("%zu dòng, %zu cột, phân cách %s"), rows, m_table.columns(), delimiter);
    if (m_table.columns() > kMaxColumns) summary += wxString::Format(U(" (hiện %zu cột đầu)"), kMaxColumns);
    m_summary->SetLabel(summary);
    Layout();
}

void CsvPreview::copySelection()
{
    const wxDataViewItem item = m_list->GetSelection();
    if (!item.IsOk()) return;
    const std::size_t row = m_model->first + m_model->GetRow(item);
    if (row >= m_table.rows()) return;
    wxString text;
    for (const auto& value : m_table.row(row)) {
        if (!text.empty()) text += '\t';
        text += oneLine(value);
    }
    if (wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(text));
        wxTheClipboard->Close();
    }
}

} // namespace zen
