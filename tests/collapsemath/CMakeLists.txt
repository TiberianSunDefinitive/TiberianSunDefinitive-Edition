add_executable(CollapseMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/collapsemath_test.cpp"
)

target_compile_features(CollapseMathTest PRIVATE cxx_std_20)

target_include_directories(CollapseMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CollapseMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME collapsemath COMMAND CollapseMathTest)
