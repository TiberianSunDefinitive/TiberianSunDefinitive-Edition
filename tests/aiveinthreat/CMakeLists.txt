add_executable(AIVeinThreatTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiveinthreat_test.cpp"
)

target_compile_features(AIVeinThreatTest PRIVATE cxx_std_20)

target_include_directories(AIVeinThreatTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIVeinThreatTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiveinthreat COMMAND AIVeinThreatTest)
