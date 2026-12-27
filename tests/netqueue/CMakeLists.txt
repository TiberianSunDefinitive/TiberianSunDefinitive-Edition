# The connection's queues are the game's own; the test brings the clock and the log they ask for.
add_executable(NetQueueTest
    "${CMAKE_CURRENT_SOURCE_DIR}/netqueuetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/combuf.cpp"
    "${CMAKE_SOURCE_DIR}/code/connect.cpp"
    "${CMAKE_SOURCE_DIR}/code/netadmit.cpp"
)

target_compile_features(NetQueueTest PRIVATE cxx_std_20)

target_include_directories(NetQueueTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(NetQueueTest PRIVATE
    NOMINMAX
)

target_compile_options(NetQueueTest PRIVATE
    /EHsc
    /Zc:__cplusplus
)

target_link_libraries(NetQueueTest PRIVATE
    user32
    winmm
)

set_target_properties(NetQueueTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME netqueue COMMAND NetQueueTest)
