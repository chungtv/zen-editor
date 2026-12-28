#include "preview/PdfView.h"

#import <Cocoa/Cocoa.h>
#import <PDFKit/PDFKit.h>

#include <wx/nativewin.h>
#include <wx/sizer.h>

namespace zen {

PdfView::PdfView(wxWindow* parent) : wxPanel(parent)
{
    m_view = [[PDFView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [m_view setAutoScales:YES];
    m_host = new wxNativeWindow(this, wxID_ANY, m_view);
    [m_view release]; // the window holds it from here on
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_host, 1, wxEXPAND);
    SetSizer(sizer);
}

bool PdfView::load(const wxString& path)
{
    NSString* name = [NSString stringWithUTF8String:path.utf8_str()];
    PDFDocument* document = [[PDFDocument alloc] initWithURL:[NSURL fileURLWithPath:name]];
    if (!document) return false;
    NSUInteger page = 0;
    if ([m_view document] && [m_view currentPage]) page = [[m_view document] indexForPage:[m_view currentPage]];
    [m_view setDocument:document];
    if (page > 0 && page < [document pageCount]) [m_view goToPage:[document pageAtIndex:page]];
    [document release];
    return true;
}

void PdfView::copy() { [m_view copy:nil]; }

void PdfView::selectAll() { [m_view selectAll:nil]; }

void PdfView::zoom(int step)
{
    if (step == 0) {
        [m_view setAutoScales:YES];
        return;
    }
    [m_view setAutoScales:NO];
    if (step > 0) [m_view zoomIn:nil];
    else [m_view zoomOut:nil];
}

int PdfView::pageCount() const { return static_cast<int>([[m_view document] pageCount]); }

void PdfView::SetFocus() { m_host->SetFocus(); }

} // namespace zen
