# The HUD's icon table (hudicons.h, generated from the owner's set) and its skin (hudskin.h) are header-only and have no engine
# dependencies, so the harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(HudIconsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hudiconstest.cpp"
)

target_compile_features(HudIconsTest PRIVATE cxx_std_20)

target_include_directories(HudIconsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HudIconsTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HudIconsTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HudIconsTest PRIVATE kernel32 user32 shell32)

set_target_properties(HudIconsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudicons COMMAND HudIconsTest)
