add_executable(BadlandsFloodTest
    "${CMAKE_CURRENT_SOURCE_DIR}/badlandsfloodtest.cpp"
)

target_compile_features(BadlandsFloodTest PRIVATE cxx_std_20)

target_include_directories(BadlandsFloodTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BadlandsFloodTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME badlandsflood COMMAND BadlandsFloodTest)
