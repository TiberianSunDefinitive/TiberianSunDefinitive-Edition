add_executable(VeinGripTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veingrip_test.cpp"
)

target_compile_features(VeinGripTest PRIVATE cxx_std_20)

target_include_directories(VeinGripTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinGripTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veingrip COMMAND VeinGripTest)
