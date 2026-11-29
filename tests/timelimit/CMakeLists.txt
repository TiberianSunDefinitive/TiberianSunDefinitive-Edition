add_executable(TimeLimitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/timelimittest.cpp"
)

target_compile_features(TimeLimitTest PRIVATE cxx_std_20)

target_include_directories(TimeLimitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TimeLimitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME timelimit COMMAND TimeLimitTest)
