// Known languages and automatic detection. UI independent.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace zen {

enum class Lexer {
    None, Cpp, Python, Rust, Html, Xml, Ruby, Sql, Css, Json, Yaml, Toml, Props,
    Bash, PowerShell, Batch, Markdown, Latex, Diff, Log, Makefile, Vb
};

struct Keywords {
    int set;           // Scintilla keyword list index
    const char* words; // space separated
};

struct Language {
    const char* id;
    const char* name;
    Lexer lexer;
    const char* extensions; // space separated, lower case, without dot
    const char* filenames;  // space separated, lower case
    const char* shebangs;   // space separated interpreter names
    std::vector<Keywords> keywords;
};

const std::vector<Language>& languages();
const Language& plainText();
const Language* findLanguage(std::string_view id);

// Picks by file name, then extension, then the first line of the content.
const Language& detectLanguage(std::string_view fileName, std::string_view firstLine);

// For text without a file name. Plain text when there is no clear sign.
const Language& guessLanguage(std::string_view content);

} // namespace zen
