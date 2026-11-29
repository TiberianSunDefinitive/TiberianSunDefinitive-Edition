add_executable(BuildQueueTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildqueuetest.cpp"
)

target_compile_features(BuildQueueTest PRIVATE cxx_std_20)

target_include_directories(BuildQueueTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildQueueTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildqueue COMMAND BuildQueueTest)
