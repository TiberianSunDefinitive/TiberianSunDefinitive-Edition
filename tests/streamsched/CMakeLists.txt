add_executable(StreamSchedTest
    "${CMAKE_CURRENT_SOURCE_DIR}/streamschedtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/streamsched.cpp"
)

target_compile_features(StreamSchedTest PRIVATE cxx_std_20)

target_include_directories(StreamSchedTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StreamSchedTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME streamsched COMMAND StreamSchedTest)
