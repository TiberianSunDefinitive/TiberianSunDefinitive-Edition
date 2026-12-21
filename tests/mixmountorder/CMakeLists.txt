add_executable(MixMountOrderTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mixmountorder_test.cpp"
)

target_compile_features(MixMountOrderTest PRIVATE cxx_std_20)

target_include_directories(MixMountOrderTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MixMountOrderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mixmountorder COMMAND MixMountOrderTest)
