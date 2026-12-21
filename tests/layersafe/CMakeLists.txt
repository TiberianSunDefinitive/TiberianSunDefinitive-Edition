add_executable(LayerSafeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/layersafe_test.cpp"
)

target_compile_features(LayerSafeTest PRIVATE cxx_std_20)

target_include_directories(LayerSafeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LayerSafeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME layersafe COMMAND LayerSafeTest)
