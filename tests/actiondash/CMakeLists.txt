
add_executable(ActionDash
    "${CMAKE_CURRENT_SOURCE_DIR}/actiondashtest.cpp"
)

target_compile_features(ActionDash PRIVATE cxx_std_20)

target_include_directories(ActionDash PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ActionDash PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME actiondash COMMAND ActionDash)
