add_executable(HarvesterRetryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvesterretry_test.cpp"
)

target_compile_features(HarvesterRetryTest PRIVATE cxx_std_20)

target_include_directories(HarvesterRetryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvesterRetryTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvesterretry COMMAND HarvesterRetryTest)
