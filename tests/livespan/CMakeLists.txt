add_executable(LiveSpanTest
    "${CMAKE_CURRENT_SOURCE_DIR}/livespan_test.cpp"
)

target_compile_features(LiveSpanTest PRIVATE cxx_std_20)

target_include_directories(LiveSpanTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LiveSpanTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME livespan COMMAND LiveSpanTest)
