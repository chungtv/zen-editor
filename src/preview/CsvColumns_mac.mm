#include "preview/CsvColumns_mac.h"

#import <Cocoa/Cocoa.h>

#include <wx/dataview.h>

namespace zen {

void keepColumnWidths(wxDataViewCtrl* list, const std::vector<int>& widths)
{
    NSView* view = list->GetHandle();
    if ([view isKindOfClass:[NSScrollView class]]) view = [static_cast<NSScrollView*>(view) documentView];
    if (![view isKindOfClass:[NSTableView class]]) return;
    NSTableView* table = static_cast<NSTableView*>(view);
    [table setColumnAutoresizingStyle:NSTableViewNoColumnAutoresizing];
    NSArray<NSTableColumn*>* columns = [table tableColumns];
    for (NSUInteger i = 0; i < [columns count] && i < widths.size(); ++i) {
        const CGFloat width = widths[i];
        NSTableColumn* column = columns[i];
        [column setResizingMask:NSTableColumnUserResizingMask];
        // wxWidgets fits the last column to the view on every resize.
        if (i + 1 == [columns count]) [column setMinWidth:width];
        [column setWidth:width];
    }
}

} // namespace zen
