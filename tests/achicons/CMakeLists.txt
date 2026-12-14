# The achievement badge glyph table (achicons.h, generated from the owner's set) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(AchIconsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/achiconstest.cpp"
)

target_compile_features(AchIconsTest PRIVATE cxx_std_20)

target_include_directories(AchIconsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AchIconsTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(AchIconsTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(AchIconsTest PRIVATE kernel32 user32 shell32)

set_target_properties(AchIconsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME achicons COMMAND AchIconsTest)
