add_executable(AutoTargetRecheckTest
    "${CMAKE_CURRENT_SOURCE_DIR}/autotargetrecheck_test.cpp"
)

target_compile_features(AutoTargetRecheckTest PRIVATE cxx_std_20)

target_include_directories(AutoTargetRecheckTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AutoTargetRecheckTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME autotargetrecheck COMMAND AutoTargetRecheckTest)
