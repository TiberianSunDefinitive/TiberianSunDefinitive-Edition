add_executable(PipStyleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pipstyletest.cpp"
)

target_compile_features(PipStyleTest PRIVATE cxx_std_20)

target_include_directories(PipStyleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(PipStyleTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(PipStyleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pipstyle COMMAND PipStyleTest)
