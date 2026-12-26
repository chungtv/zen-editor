#include "app/Services_mac.h"

#import <AppKit/AppKit.h>

#include <wx/string.h>

static std::function<void(const wxArrayString&)> gOpen;

@interface ZenServiceProvider : NSObject
- (void)openInZenEditor:(NSPasteboard*)pasteboard userData:(NSString*)data error:(NSString**)error;
@end

@implementation ZenServiceProvider
- (void)openInZenEditor:(NSPasteboard*)pasteboard userData:(NSString*)data error:(NSString**)error
{
    NSArray<NSURL*>* urls =
        [pasteboard readObjectsForClasses:@[ NSURL.class ]
                                  options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
    wxArrayString paths;
    for (NSURL* url in urls)
        paths.push_back(wxString::FromUTF8(url.path.UTF8String));
    if (paths.empty() || !gOpen) return;
    [NSApp activateIgnoringOtherApps:YES];
    gOpen(paths);
}
@end

namespace zen {

void registerFinderService(std::function<void(const wxArrayString&)> open)
{
    static ZenServiceProvider* provider = [[ZenServiceProvider alloc] init];
    gOpen = std::move(open);
    [NSApp setServicesProvider:provider];
}

} // namespace zen
