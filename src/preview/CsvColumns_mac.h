#pragma once

#include <vector>

class wxDataViewCtrl;

namespace zen {

// AppKit squeezes columns to fit the view, the last ones down to nothing. This
// puts back the widths the columns were given and lets the table scroll instead.
void keepColumnWidths(wxDataViewCtrl* list, const std::vector<int>& widths);

} // namespace zen
