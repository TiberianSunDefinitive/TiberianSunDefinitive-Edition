# The level and handicap helpers are header-only and have no engine dependencies, so the harness
# compiles alone. The entry point stays here so the recursive glob building OpenTS cannot pick it
# up.
add_executable(ComputerLevel
    "${CMAKE_CURRENT_SOURCE_DIR}/computerleveltest.cpp"
)

target_compile_features(ComputerLevel PRIVATE cxx_std_20)

target_include_directories(ComputerLevel PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ComputerLevel PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(ComputerLevel PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ComputerLevel PRIVATE kernel32 user32 shell32)

set_target_properties(ComputerLevel PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME computerlevel COMMAND ComputerLevel)
