add_executable(DigPoseTest
    "${CMAKE_CURRENT_SOURCE_DIR}/digposetest.cpp"
)

target_compile_features(DigPoseTest PRIVATE cxx_std_20)

target_include_directories(DigPoseTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DigPoseTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME digpose COMMAND DigPoseTest)
