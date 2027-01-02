add_executable(UrbanDirectorTest
    "${CMAKE_CURRENT_SOURCE_DIR}/urbandirector_test.cpp"
)

target_compile_features(UrbanDirectorTest PRIVATE cxx_std_20)

target_include_directories(UrbanDirectorTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UrbanDirectorTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME urbandirector COMMAND UrbanDirectorTest)
