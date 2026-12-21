add_executable(ZeroRangeTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/zerorangetarget_test.cpp"
)

target_compile_features(ZeroRangeTargetTest PRIVATE cxx_std_20)

target_include_directories(ZeroRangeTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ZeroRangeTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME zerorangetarget COMMAND ZeroRangeTargetTest)
