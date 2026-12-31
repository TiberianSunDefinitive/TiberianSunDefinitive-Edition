add_executable(VeinLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veinlight_test.cpp"
)

target_compile_features(VeinLightTest PRIVATE cxx_std_20)

target_include_directories(VeinLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veinlight COMMAND VeinLightTest)
