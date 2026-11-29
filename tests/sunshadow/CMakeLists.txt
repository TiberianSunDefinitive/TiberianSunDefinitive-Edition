add_executable(SunShadowTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sunshadow_test.cpp"
)

target_compile_features(SunShadowTest PRIVATE cxx_std_20)

target_include_directories(SunShadowTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SunShadowTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sunshadow COMMAND SunShadowTest)
