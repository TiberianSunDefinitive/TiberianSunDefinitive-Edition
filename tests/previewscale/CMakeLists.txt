add_executable(PreviewScaleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/previewscaletest.cpp"
)

target_compile_features(PreviewScaleTest PRIVATE cxx_std_20)

target_include_directories(PreviewScaleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PreviewScaleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME previewscale COMMAND PreviewScaleTest)
