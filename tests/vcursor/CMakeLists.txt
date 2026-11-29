add_executable(VCursorTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vcursortest.cpp"
)

target_compile_features(VCursorTest PRIVATE cxx_std_20)

target_include_directories(VCursorTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VCursorTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vcursor COMMAND VCursorTest)
