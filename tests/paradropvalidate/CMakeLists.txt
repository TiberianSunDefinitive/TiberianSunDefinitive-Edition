add_executable(ParadropValidateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/paradropvalidate_test.cpp"
)

target_compile_features(ParadropValidateTest PRIVATE cxx_std_20)

target_include_directories(ParadropValidateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ParadropValidateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME paradropvalidate COMMAND ParadropValidateTest)
