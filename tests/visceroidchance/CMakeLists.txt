add_executable(VisceroidChanceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/visceroidchancetest.cpp"
)

target_compile_features(VisceroidChanceTest PRIVATE cxx_std_20)

target_include_directories(VisceroidChanceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VisceroidChanceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME visceroidchance COMMAND VisceroidChanceTest)