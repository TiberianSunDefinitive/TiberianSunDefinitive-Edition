add_executable(LampPostTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lampposttest.cpp"
)

target_compile_features(LampPostTest PRIVATE cxx_std_20)

target_include_directories(LampPostTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LampPostTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lamppost COMMAND LampPostTest)
