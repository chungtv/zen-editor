// Command identifiers shared by the menus and the toolbar.
#pragma once

#include <wx/defs.h>

namespace zen {

enum : int {
    ID_Reload = wxID_HIGHEST + 100, ID_SaveAll, ID_GoToLine, ID_Wrap, ID_Whitespace,
    ID_SplitRight, ID_SplitDown, ID_SplitLeft, ID_SplitUp, ID_Unsplit, ID_Pin,
    ID_CloseOthers, ID_CloseAll, ID_NextTab, ID_PrevTab, ID_CopyPath,
    ID_OpenFolder, ID_CloseFolder, ID_Find, ID_Replace, ID_FindNext, ID_FindPrev,
    ID_FindInFolder, ID_Tree, ID_Preview,
    ID_CopyName, ID_CopyFolder, ID_InsertDate, ID_ReadOnly, ID_Indent, ID_Outdent,
    ID_Upper, ID_Lower, ID_Title, ID_Invert,
    ID_Duplicate, ID_DeleteLine, ID_MoveUp, ID_MoveDown, ID_Join, ID_Comment,
    // in the order of LineCommand
    ID_SortAsc, ID_SortDesc, ID_Reverse, ID_RemoveDuplicates, ID_RemoveEmpty,
    ID_TrimTrailing, ID_TrimLeading, ID_TabsToSpaces, ID_SpacesToTabs,
    ID_Bookmark, ID_NextBookmark, ID_PrevBookmark, ID_ClearBookmarks,
    ID_ShowEol, ID_Guides, ID_WrapSymbol, ID_FoldAll, ID_UnfoldAll,
    ID_Toolbar, ID_OnTop, ID_FullScreen, ID_Summary, ID_CheckUpdate,
    ID_Language = wxID_HIGHEST + 200,    // + language index
    ID_Reopen = wxID_HIGHEST + 300,      // + format index
    ID_SaveFormat = wxID_HIGHEST + 320,  // + format index
    ID_Eol = wxID_HIGHEST + 340          // + Eol
};

} // namespace zen
