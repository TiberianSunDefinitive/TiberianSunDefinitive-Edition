add_executable(CommandeerPickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/commandeerpicktest.cpp"
)

target_compile_features(CommandeerPickTest PRIVATE cxx_std_20)

target_include_directories(CommandeerPickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CommandeerPickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME commandeerpick COMMAND CommandeerPickTest)
