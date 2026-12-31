add_executable(BackOutTest
    "${CMAKE_CURRENT_SOURCE_DIR}/backouttest.cpp"
)

target_compile_features(BackOutTest PRIVATE cxx_std_20)

target_include_directories(BackOutTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BackOutTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME backout COMMAND BackOutTest)
