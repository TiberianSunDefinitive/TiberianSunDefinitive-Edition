add_executable(SaveDirConfigTest
    "${CMAKE_CURRENT_SOURCE_DIR}/savedirconfig_test.cpp"
)

target_compile_features(SaveDirConfigTest PRIVATE cxx_std_20)

target_include_directories(SaveDirConfigTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SaveDirConfigTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME savedirconfig COMMAND SaveDirConfigTest)
