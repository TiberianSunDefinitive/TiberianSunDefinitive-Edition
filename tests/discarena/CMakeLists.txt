add_executable(DiscArenaTest
    "${CMAKE_CURRENT_SOURCE_DIR}/discarenatest.cpp"
)

target_compile_features(DiscArenaTest PRIVATE cxx_std_20)

target_include_directories(DiscArenaTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DiscArenaTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME discarena COMMAND DiscArenaTest)
