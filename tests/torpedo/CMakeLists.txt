add_executable(TorpedoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/torpedotest.cpp"
)

target_compile_features(TorpedoTest PRIVATE cxx_std_20)

target_include_directories(TorpedoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TorpedoTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME torpedo COMMAND TorpedoTest)
