add_executable(ChatTime
    "${CMAKE_CURRENT_SOURCE_DIR}/chattimetest.cpp"
)

target_compile_features(ChatTime PRIVATE cxx_std_20)

target_include_directories(ChatTime PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ChatTime PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME chattime COMMAND ChatTime)
