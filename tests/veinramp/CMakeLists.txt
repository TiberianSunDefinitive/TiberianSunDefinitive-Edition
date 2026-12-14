add_executable(VeinRampTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veinramp_test.cpp"
)

target_compile_features(VeinRampTest PRIVATE cxx_std_20)

target_include_directories(VeinRampTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinRampTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veinramp COMMAND VeinRampTest)
