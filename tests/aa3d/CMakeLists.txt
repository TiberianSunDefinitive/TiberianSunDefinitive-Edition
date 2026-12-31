add_executable(AA3DTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aa3dtest.cpp"
)

target_compile_features(AA3DTest PRIVATE cxx_std_20)

target_include_directories(AA3DTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AA3DTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aa3d COMMAND AA3DTest)
