add_executable(ClickSlipTest
    "${CMAKE_CURRENT_SOURCE_DIR}/clicksliptest.cpp"
)

target_compile_features(ClickSlipTest PRIVATE cxx_std_20)

target_include_directories(ClickSlipTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ClickSlipTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME clickslip COMMAND ClickSlipTest)
