add_executable(CrateFallbackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cratefallbacktest.cpp"
)

target_compile_features(CrateFallbackTest PRIVATE cxx_std_20)

target_include_directories(CrateFallbackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CrateFallbackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cratefallback COMMAND CrateFallbackTest)
