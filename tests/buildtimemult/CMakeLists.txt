add_executable(BuildTimeMultTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildtimemulttest.cpp"
)

target_compile_features(BuildTimeMultTest PRIVATE cxx_std_20)

target_include_directories(BuildTimeMultTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildTimeMultTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildtimemult COMMAND BuildTimeMultTest)
