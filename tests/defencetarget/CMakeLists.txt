add_executable(DefenceTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/defencetargettest.cpp"
)

target_compile_features(DefenceTargetTest PRIVATE cxx_std_20)

target_include_directories(DefenceTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DefenceTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME defencetarget COMMAND DefenceTargetTest)
