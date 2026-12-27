add_executable(ColorLutTest
    "${CMAKE_CURRENT_SOURCE_DIR}/colorlut_test.cpp"
)

target_compile_features(ColorLutTest PRIVATE cxx_std_20)

target_include_directories(ColorLutTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ColorLutTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
    FOLDER "Tests"
)

add_test(NAME colorlut COMMAND ColorLutTest)
