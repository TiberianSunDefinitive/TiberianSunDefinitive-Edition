# The computer economy rules are header-only and have no engine dependencies, so the harness
# compiles alone. The entry point stays here so the recursive glob building OpenTS cannot pick it
# up.
add_executable(AIEconomy
    "${CMAKE_CURRENT_SOURCE_DIR}/aieconomytest.cpp"
)

target_compile_features(AIEconomy PRIVATE cxx_std_20)

target_include_directories(AIEconomy PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AIEconomy PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(AIEconomy PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(AIEconomy PRIVATE kernel32 user32 shell32)

set_target_properties(AIEconomy PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aieconomy COMMAND AIEconomy)
