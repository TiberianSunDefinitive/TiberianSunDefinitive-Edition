# The target and enemy rules are header-only and have no engine dependencies, so the harness
# compiles alone. The entry point stays here so the recursive glob building OpenTS cannot pick it
# up.
add_executable(AITarget
    "${CMAKE_CURRENT_SOURCE_DIR}/aitargettest.cpp"
)

target_compile_features(AITarget PRIVATE cxx_std_20)

target_include_directories(AITarget PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AITarget PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(AITarget PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(AITarget PRIVATE kernel32 user32 shell32)

set_target_properties(AITarget PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aitarget COMMAND AITarget)
