add_executable(SeaStateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/seastate_test.cpp"
)

target_compile_features(SeaStateTest PRIVATE cxx_std_20)

target_include_directories(SeaStateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SeaStateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME seastate COMMAND SeaStateTest)
