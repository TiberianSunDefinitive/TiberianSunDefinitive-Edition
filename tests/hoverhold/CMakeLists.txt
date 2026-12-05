add_executable(HoverHoldTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hoverholdtest.cpp"
)

target_compile_features(HoverHoldTest PRIVATE cxx_std_20)

target_include_directories(HoverHoldTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HoverHoldTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hoverhold COMMAND HoverHoldTest)
