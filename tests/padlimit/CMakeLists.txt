add_executable(PadLimitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/padlimittest.cpp"
)

target_compile_features(PadLimitTest PRIVATE cxx_std_20)

target_include_directories(PadLimitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PadLimitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME padlimit COMMAND PadLimitTest)
