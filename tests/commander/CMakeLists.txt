# Run the production binding and sync coordinator against an offline in-memory service.
add_executable(CommanderTest
    commandertest.cpp
    ../../code/commander.cpp
    ../../code/commanderbinding.cpp
    ../../code/commanderrecord.cpp
)
target_include_directories(CommanderTest PRIVATE ../../code)
target_compile_features(CommanderTest PRIVATE cxx_std_20)
target_compile_options(CommanderTest PRIVATE /W4 /EHsc /Zc:__cplusplus)
set_target_properties(CommanderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME commander COMMAND CommanderTest)
set_tests_properties(commander PROPERTIES TIMEOUT 30)
