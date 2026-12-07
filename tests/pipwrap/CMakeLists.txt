add_executable(PipWrapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pipwraptest.cpp"
)

target_compile_features(PipWrapTest PRIVATE cxx_std_20)

target_include_directories(PipWrapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PipWrapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pipwrap COMMAND PipWrapTest)
