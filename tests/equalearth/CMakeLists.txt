# The Equal Earth projection (equalearth.h) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(EqualEarthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/equalearthtest.cpp"
)

target_compile_features(EqualEarthTest PRIVATE cxx_std_20)

target_include_directories(EqualEarthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(EqualEarthTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(EqualEarthTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(EqualEarthTest PRIVATE kernel32 user32 shell32)

set_target_properties(EqualEarthTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME equalearth COMMAND EqualEarthTest)
