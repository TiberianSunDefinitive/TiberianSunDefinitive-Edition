add_executable(DrawCullTest
    "${CMAKE_CURRENT_SOURCE_DIR}/drawculltest.cpp"
)

target_compile_features(DrawCullTest PRIVATE cxx_std_20)

target_include_directories(DrawCullTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DrawCullTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME drawcull COMMAND DrawCullTest)
