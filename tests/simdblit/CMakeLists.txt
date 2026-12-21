add_executable(SimdBlitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/simdblittest.cpp"
)

target_compile_features(SimdBlitTest PRIVATE cxx_std_20)

target_include_directories(SimdBlitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SimdBlitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME simdblit COMMAND SimdBlitTest)
