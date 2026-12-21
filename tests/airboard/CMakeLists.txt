add_executable(AirBoardTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airboard_test.cpp"
)

target_compile_features(AirBoardTest PRIVATE cxx_std_20)

target_include_directories(AirBoardTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirBoardTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airboard COMMAND AirBoardTest)
