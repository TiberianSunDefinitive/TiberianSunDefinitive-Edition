add_executable(RMGPathsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgpathstest.cpp"
)

target_compile_features(RMGPathsTest PRIVATE cxx_std_20)

target_include_directories(RMGPathsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGPathsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgpaths COMMAND RMGPathsTest)
