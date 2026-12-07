add_executable(AutoTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/autotargettest.cpp"
)

target_compile_features(AutoTargetTest PRIVATE cxx_std_20)

target_include_directories(AutoTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AutoTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME autotarget COMMAND AutoTargetTest)
