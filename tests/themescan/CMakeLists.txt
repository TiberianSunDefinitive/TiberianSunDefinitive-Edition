add_executable(ThemeScanTest
    "${CMAKE_CURRENT_SOURCE_DIR}/themescan_test.cpp"
)

target_compile_features(ThemeScanTest PRIVATE cxx_std_20)

target_include_directories(ThemeScanTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ThemeScanTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME themescan COMMAND ThemeScanTest)
