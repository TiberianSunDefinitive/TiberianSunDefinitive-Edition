add_executable(ImageFallbackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/imagefallbacktest.cpp"
)

target_compile_features(ImageFallbackTest PRIVATE cxx_std_20)

target_include_directories(ImageFallbackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ImageFallbackTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ImageFallbackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME imagefallback COMMAND ImageFallbackTest)
