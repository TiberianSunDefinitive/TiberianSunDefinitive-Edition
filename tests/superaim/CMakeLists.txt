add_executable(SuperAim
    "${CMAKE_CURRENT_SOURCE_DIR}/superaimtest.cpp"
)

target_compile_features(SuperAim PRIVATE cxx_std_20)

target_include_directories(SuperAim PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SuperAim PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME superaim COMMAND SuperAim)
