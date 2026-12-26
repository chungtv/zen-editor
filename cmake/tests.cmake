# Catch2 ships as two files, downloaded once into .deps/.
set(_catch "${CMAKE_SOURCE_DIR}/.deps/catch2-3.16.1")
foreach(_pair "catch_amalgamated.cpp|51cbc6feeb16cdc8f37d757161526983409b4a82f96463f886e65528a2eff39b" "catch_amalgamated.hpp|f354576b9fe94f110dc4cc2210e6288c8d4915132f9ff97a57e61798eb9ad541")
  string(REPLACE "|" ";" _pair "${_pair}")
  list(GET _pair 0 _file)
  list(GET _pair 1 _hash)
  file(DOWNLOAD
    https://github.com/catchorg/Catch2/releases/download/v3.16.1/${_file}
    "${_catch}/${_file}" EXPECTED_HASH SHA256=${_hash})
endforeach()

add_library(catch2 STATIC "${_catch}/catch_amalgamated.cpp")
target_include_directories(catch2 SYSTEM PUBLIC "${_catch}")

add_executable(core_test tests/core_test.cpp)
target_link_libraries(core_test PRIVATE zencore catch2)
add_test(NAME core COMMAND core_test)

# Has its own main(), so Catch2's default one is not linked in.
add_library(catch2_nomain STATIC "${_catch}/catch_amalgamated.cpp")
target_include_directories(catch2_nomain SYSTEM PUBLIC "${_catch}")
target_compile_definitions(catch2_nomain PUBLIC CATCH_AMALGAMATED_CUSTOM_MAIN)

add_executable(editor_test tests/editor_test.cpp)
target_link_libraries(editor_test PRIVATE zenapp catch2_nomain)
add_test(NAME editor COMMAND editor_test)
