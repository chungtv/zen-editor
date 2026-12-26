include(FetchContent)

# Prefer an already unpacked copy under .deps/ so rebuilds work offline.
set(_wx_local "${CMAKE_SOURCE_DIR}/.deps/wxWidgets-3.4.0")

set(wxBUILD_SHARED OFF CACHE BOOL "" FORCE)
set(wxBUILD_SAMPLES OFF CACHE STRING "" FORCE)
set(wxBUILD_TESTS OFF CACHE STRING "" FORCE)
set(wxBUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(wxBUILD_INSTALL OFF CACHE BOOL "" FORCE)
set(wxBUILD_PRECOMP ON CACHE STRING "" FORCE)

# Drop the parts ZenEditor never uses, to keep the binary and build tree small.
foreach(_opt MEDIACTRL RIBBON PROPGRID RICHTEXT OPENGL DEBUGREPORT GRID HTML XRC
             SOCKETS_HTTP SOUND JOYSTICK
             HELP WXHTML_HELP MS_HTML_HELP LIBTIFF)
  set(wxUSE_${_opt} OFF CACHE BOOL "" FORCE)
endforeach()
set(wxUSE_STC ON CACHE BOOL "" FORCE)
# Update check and download, through the system's own HTTPS stack.
set(wxUSE_WEBREQUEST ON CACHE BOOL "" FORCE)
set(wxUSE_AUI ON CACHE BOOL "" FORCE)
set(wxUSE_WEBVIEW ON CACHE BOOL "" FORCE)
if(WIN32)
  # WebView2 only, with its loader linked in so there is no extra DLL to ship.
  set(wxUSE_WEBVIEW_EDGE ON CACHE BOOL "" FORCE)
  set(wxUSE_WEBVIEW_EDGE_STATIC ON CACHE BOOL "" FORCE)
  set(wxUSE_WEBVIEW_IE OFF CACHE BOOL "" FORCE)
  # No Visual C++ redistributable needed on the user's machine.
  set(wxBUILD_USE_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
endif()

if(EXISTS "${_wx_local}/CMakeLists.txt")
  FetchContent_Declare(wxwidgets SOURCE_DIR "${_wx_local}" EXCLUDE_FROM_ALL SYSTEM)
else()
  FetchContent_Declare(wxwidgets
    URL https://github.com/wxWidgets/wxWidgets/releases/download/v3.4.0/wxWidgets-3.4.0.tar.bz2
    URL_HASH SHA256=e23668b201f7be4379db70006e307414657a1739300c3720f5915947533031f9
    EXCLUDE_FROM_ALL SYSTEM)
endif()
FetchContent_MakeAvailable(wxwidgets)

# Markdown parser. Only its two C files are needed, not its own build.
set(_md4c "${CMAKE_SOURCE_DIR}/.deps/md4c-0.6.0")
if(NOT EXISTS "${_md4c}/src/md4c.c")
  file(DOWNLOAD https://github.com/mity/md4c/archive/refs/tags/v0.6.0.tar.gz
    "${CMAKE_SOURCE_DIR}/.deps/md4c.tar.gz"
    EXPECTED_HASH SHA256=4d151298125a81da3b2efa2e0eed8bdb7a9318569804e4fa4d7a2375ab83ef70)
  file(ARCHIVE_EXTRACT INPUT "${CMAKE_SOURCE_DIR}/.deps/md4c.tar.gz"
    DESTINATION "${CMAKE_SOURCE_DIR}/.deps")
endif()
add_library(md4c STATIC "${_md4c}/src/md4c.c" "${_md4c}/src/md4c-html.c" "${_md4c}/src/entity.c")
target_include_directories(md4c SYSTEM PUBLIC "${_md4c}/src")

# Math rendering for the preview, shipped inside the app so it works offline.
set(ZENEDITOR_KATEX "${CMAKE_SOURCE_DIR}/.deps/katex")
if(NOT EXISTS "${ZENEDITOR_KATEX}/katex.min.js")
  file(DOWNLOAD https://github.com/KaTeX/KaTeX/releases/download/v0.19.2/katex.tar.gz
    "${CMAKE_SOURCE_DIR}/.deps/katex.tar.gz"
    EXPECTED_HASH SHA256=899a2b0f72f14fe60f2310d25ffb8a6203347d8b1071710107b5d348e179c3d5)
  file(ARCHIVE_EXTRACT INPUT "${CMAKE_SOURCE_DIR}/.deps/katex.tar.gz"
    DESTINATION "${CMAKE_SOURCE_DIR}/.deps")
endif()
