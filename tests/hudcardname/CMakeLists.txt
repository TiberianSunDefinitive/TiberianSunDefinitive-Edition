# The build card name layout (hudcardname.h) is header-only and has no engine dependencies. The entry point stays here so the
# recursive glob building OpenTS cannot pick it up.
add_executable(HudCardNameTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hudcardnametest.cpp"
)

target_compile_features(HudCardNameTest PRIVATE cxx_std_20)

target_include_directories(HudCardNameTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HudCardNameTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HudCardNameTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HudCardNameTest PRIVATE kernel32 user32 shell32)

set_target_properties(HudCardNameTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudcardname COMMAND HudCardNameTest)
