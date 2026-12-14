add_executable(AlphaLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/alphalight_test.cpp"
)

target_compile_features(AlphaLightTest PRIVATE cxx_std_20)

target_include_directories(AlphaLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AlphaLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME alphalight COMMAND AlphaLightTest)
