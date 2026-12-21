add_executable(VqaSourceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vqasource_test.cpp"
)

target_compile_features(VqaSourceTest PRIVATE cxx_std_20)

target_include_directories(VqaSourceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VqaSourceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vqasource COMMAND VqaSourceTest)
