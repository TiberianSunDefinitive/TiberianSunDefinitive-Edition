add_executable(DayLiftTest
    "${CMAKE_CURRENT_SOURCE_DIR}/daylift_test.cpp"
)

target_compile_features(DayLiftTest PRIVATE cxx_std_20)

target_include_directories(DayLiftTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DayLiftTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME daylift COMMAND DayLiftTest)
