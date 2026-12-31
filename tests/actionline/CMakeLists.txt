add_executable(ActionLine
    "${CMAKE_CURRENT_SOURCE_DIR}/actionlinetest.cpp"
)

target_compile_features(ActionLine PRIVATE cxx_std_20)

target_include_directories(ActionLine PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ActionLine PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME actionline COMMAND ActionLine)
