// Light and dark colours, and the mapping from lexer styles to them.
#pragma once

#include "editor/LanguageRegistry.h"

class wxStyledTextCtrl;

#include <string>

namespace zen {

// The user's choices that every editor follows.
struct EditorPrefs {
    std::string font;  // face name, UTF-8; empty is the default code font
    int fontSize = 0;  // points; 0 is the default size
    int tabWidth = 4;
    bool useSpaces = false; // for files that do not show their own style
};
EditorPrefs& editorPrefs();

const char* defaultFontFace();
int defaultFontSize();

int scintillaLexer(Lexer lexer);

// Sets fonts and colours. Safe to call again when the system theme changes.
void applyTheme(wxStyledTextCtrl& editor, Lexer lexer, bool dark);

} // namespace zen
