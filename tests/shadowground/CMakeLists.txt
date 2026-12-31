add_executable(ShadowGroundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shadowgroundtest.cpp"
)

target_compile_features(ShadowGroundTest PRIVATE cxx_std_20)

target_include_directories(ShadowGroundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShadowGroundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shadowground COMMAND ShadowGroundTest)
