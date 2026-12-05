add_executable(RainPoolTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rainpool_test.cpp"
)

target_compile_features(RainPoolTest PRIVATE cxx_std_20)

target_include_directories(RainPoolTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RainPoolTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rainpool COMMAND RainPoolTest)
