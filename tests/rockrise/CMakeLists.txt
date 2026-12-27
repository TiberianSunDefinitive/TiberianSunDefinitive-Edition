add_executable(RockRiseTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rockrisetest.cpp"
)

target_compile_features(RockRiseTest PRIVATE cxx_std_20)

target_include_directories(RockRiseTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RockRiseTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rockrise COMMAND RockRiseTest)
