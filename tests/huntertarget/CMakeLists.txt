add_executable(HunterTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/huntertargettest.cpp"
)

target_compile_features(HunterTargetTest PRIVATE cxx_std_20)

target_include_directories(HunterTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HunterTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME huntertarget COMMAND HunterTargetTest)
