add_executable(TextWrapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/textwrap_test.cpp"
)

target_compile_features(TextWrapTest PRIVATE cxx_std_20)

target_include_directories(TextWrapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TextWrapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME textwrap COMMAND TextWrapTest)
