add_executable(GasVentTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gasvent_test.cpp"
)

target_compile_features(GasVentTest PRIVATE cxx_std_20)

target_include_directories(GasVentTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GasVentTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gasvent COMMAND GasVentTest)
