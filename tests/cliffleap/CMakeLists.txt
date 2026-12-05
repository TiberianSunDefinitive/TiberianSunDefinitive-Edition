add_executable(CliffLeapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cliffleaptest.cpp"
)

target_compile_features(CliffLeapTest PRIVATE cxx_std_20)

target_include_directories(CliffLeapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CliffLeapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cliffleap COMMAND CliffLeapTest)
