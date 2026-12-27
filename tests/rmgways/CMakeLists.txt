add_executable(RMGWaysTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgwaystest.cpp"
)

target_compile_features(RMGWaysTest PRIVATE cxx_std_20)

target_include_directories(RMGWaysTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGWaysTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgways COMMAND RMGWaysTest)
