add_executable(JumpjetQueueTest
    "${CMAKE_CURRENT_SOURCE_DIR}/jumpjetqueuetest.cpp"
)

target_compile_features(JumpjetQueueTest PRIVATE cxx_std_20)

target_include_directories(JumpjetQueueTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(JumpjetQueueTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME jumpjetqueue COMMAND JumpjetQueueTest)
