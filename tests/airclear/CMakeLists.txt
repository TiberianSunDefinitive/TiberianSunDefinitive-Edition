add_executable(AirClearTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airclear_test.cpp"
)

target_compile_features(AirClearTest PRIVATE cxx_std_20)

target_include_directories(AirClearTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirClearTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airclear COMMAND AirClearTest)
