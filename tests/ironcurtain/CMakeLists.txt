add_executable(IronCurtainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ironcurtaintest.cpp"
)

target_compile_features(IronCurtainTest PRIVATE cxx_std_20)

target_include_directories(IronCurtainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IronCurtainTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ironcurtain COMMAND IronCurtainTest)
