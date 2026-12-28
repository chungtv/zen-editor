cmake_minimum_required(VERSION 3.28)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
project(ZenEditor VERSION 0.3.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL ON)
if(APPLE)
  add_link_options(-Wl,-dead_strip)
endif()
if(MSVC)
  # Sources contain Vietnamese UTF-8 literals.
  add_compile_options(/utf-8)
  add_compile_definitions(NOMINMAX)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(cmake/deps.cmake)

# UI independent logic.
add_library(zencore STATIC
  src/document/Encoding.cpp
  src/document/FileIO.cpp
  src/editor/LanguageRegistry.cpp
  src/editor/LanguageGuess.cpp
  src/workspace/Session.cpp
  src/search/FolderSearch.cpp
  src/preview/MarkdownRender.cpp
  src/preview/LatexRender.cpp
  src/preview/CsvTable.cpp
  src/update/Release.cpp)
target_link_libraries(zencore PRIVATE md4c)
target_include_directories(zencore PUBLIC src)
if(APPLE)
  target_sources(zencore PRIVATE src/document/FileIO_mac.mm)
endif()

add_library(zenview STATIC src/editor/EditorView.cpp src/editor/Theme.cpp
  src/editor/EditorCommands.cpp)
target_link_libraries(zenview PUBLIC zencore wx::stc wx::core wx::base)
if(APPLE)
  target_sources(zenview PRIVATE src/preview/PdfView_mac.mm)
  target_link_libraries(zenview PUBLIC "-framework PDFKit")
else()
  target_sources(zenview PRIVATE src/preview/PdfView.cpp)
  target_link_libraries(zenview PUBLIC wx::webview)
endif()

add_library(zenapp STATIC
  src/app/MainFrame.cpp
  src/app/MainFramePanels.cpp
  src/app/EditCommands.cpp
  src/app/Toolbar.cpp
  src/app/Settings.cpp
  src/app/Updater.cpp
  src/app/Install.cpp
  src/preview/MarkdownPreview.cpp
  src/preview/CsvPreview.cpp
  src/search/FindBar.cpp
  src/search/TextSearch.cpp
  src/workspace/FolderTree.cpp)
target_compile_definitions(zenapp PRIVATE ZENEDITOR_VERSION="${PROJECT_VERSION}")
target_link_libraries(zenapp PUBLIC zenview wx::aui wx::webview wx::net)
if(APPLE)
  target_sources(zenapp PRIVATE src/preview/CsvColumns_mac.mm)
endif()
if(WIN32)
  target_sources(zenapp PRIVATE src/app/Forward_win.cpp)
endif()

add_executable(ZenEditor MACOSX_BUNDLE WIN32 src/app/main.cpp)
if(WIN32)
  # Icon and application manifest; katex/ sits next to the executable.
  target_sources(ZenEditor PRIVATE packaging/windows/zeneditor.rc)
  target_include_directories(ZenEditor PRIVATE resources/icons)
  add_custom_command(TARGET ZenEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ZenEditor>/katex/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${ZENEDITOR_KATEX}/katex.min.js" "${ZENEDITOR_KATEX}/katex.min.css" "$<TARGET_FILE_DIR:ZenEditor>/katex"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${ZENEDITOR_KATEX}/fonts" "$<TARGET_FILE_DIR:ZenEditor>/katex/fonts"
    VERBATIM)
endif()
if(APPLE)
  set(_icon ${CMAKE_SOURCE_DIR}/resources/icons/zeneditor.icns)
  target_sources(ZenEditor PRIVATE ${_icon})
  set_source_files_properties(${_icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(ZenEditor PROPERTIES MACOSX_BUNDLE_ICON_FILE zeneditor.icns)
endif()
target_link_libraries(ZenEditor PRIVATE zenapp)
if(APPLE)
  file(GLOB _katex_fonts "${ZENEDITOR_KATEX}/fonts/*.woff2")
  set(_katex "${ZENEDITOR_KATEX}/katex.min.js" "${ZENEDITOR_KATEX}/katex.min.css")
  target_sources(ZenEditor PRIVATE ${_katex} ${_katex_fonts})
  set_source_files_properties(${_katex} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/katex)
  set_source_files_properties(${_katex_fonts} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/katex/fonts)
  set(_cli "${CMAKE_SOURCE_DIR}/packaging/macos/zeneditor")
  target_sources(ZenEditor PRIVATE ${_cli} src/app/Services_mac.mm)
  set_source_files_properties(${_cli} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/bin)
  set(_licences "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/THIRD-PARTY-NOTICES.txt")
  target_sources(ZenEditor PRIVATE ${_licences})
  set_source_files_properties(${_licences} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(ZenEditor PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in)
endif()
set_target_properties(ZenEditor PROPERTIES
  MACOSX_BUNDLE_BUNDLE_NAME ZenEditor
  MACOSX_BUNDLE_GUI_IDENTIFIER vn.zentech.zeneditor
  MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
  MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})

option(ZENEDITOR_TESTS "Build the tests" ON)
if(ZENEDITOR_TESTS)
  enable_testing()
  include(cmake/tests.cmake)
endif()
