add_executable(TextLabelStyleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/textlabelstyletest.cpp"
)

target_compile_features(TextLabelStyleTest PRIVATE cxx_std_20)

target_include_directories(TextLabelStyleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(TextLabelStyleTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(TextLabelStyleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME textlabelstyle COMMAND TextLabelStyleTest)
