add_executable(FirstWarTest firstwartest.cpp)
target_compile_features(FirstWarTest PRIVATE cxx_std_20)
target_include_directories(FirstWarTest PRIVATE "${CMAKE_SOURCE_DIR}/code")
set_target_properties(FirstWarTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME firstwar COMMAND FirstWarTest)
