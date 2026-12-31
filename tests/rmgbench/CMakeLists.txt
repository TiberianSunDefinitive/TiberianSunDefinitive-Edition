add_executable(RMGBenchTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgbenchtest.cpp"
)

target_compile_features(RMGBenchTest PRIVATE cxx_std_20)

target_include_directories(RMGBenchTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGBenchTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgbench COMMAND RMGBenchTest)
