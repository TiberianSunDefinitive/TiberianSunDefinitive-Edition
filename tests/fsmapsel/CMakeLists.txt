# The Firestorm map decisions are header-only and have no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(FsMapSel
    "${CMAKE_CURRENT_SOURCE_DIR}/fsmapseltest.cpp"
)

target_compile_features(FsMapSel PRIVATE cxx_std_20)

target_include_directories(FsMapSel PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(FsMapSel PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(FsMapSel PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(FsMapSel PRIVATE kernel32 user32 shell32)

set_target_properties(FsMapSel PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME fsmapsel COMMAND FsMapSel)
