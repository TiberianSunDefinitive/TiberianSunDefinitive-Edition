add_executable(HarvesterQuarryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvesterquarrytest.cpp"
)

target_compile_features(HarvesterQuarryTest PRIVATE cxx_std_20)

target_include_directories(HarvesterQuarryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvesterQuarryTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvesterquarry COMMAND HarvesterQuarryTest)
