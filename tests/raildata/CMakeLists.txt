add_executable(RailDataTest
    "${CMAKE_CURRENT_SOURCE_DIR}/raildata_test.cpp"
)

target_compile_features(RailDataTest PRIVATE cxx_std_20)

target_include_directories(RailDataTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RailDataTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME raildata COMMAND RailDataTest)
