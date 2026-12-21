add_executable(PipOffsetsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pipoffsetstest.cpp"
)

target_compile_features(PipOffsetsTest PRIVATE cxx_std_20)

target_include_directories(PipOffsetsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(PipOffsetsTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(PipOffsetsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pipoffsets COMMAND PipOffsetsTest)
