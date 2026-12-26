// Light and dark colours, and the mapping from lexer styles to them.
#pragma once

#include "editor/LanguageRegistry.h"

class wxStyledTextCtrl;

namespace zen {

int scintillaLexer(Lexer lexer);

// Sets fonts and colours. Safe to call again when the system theme changes.
void applyTheme(wxStyledTextCtrl& editor, Lexer lexer, bool dark);

} // namespace zen
