add_executable(RunIdentityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/runidentitytest.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
    "${CMAKE_SOURCE_DIR}/code/savever.cpp"
)

target_compile_features(RunIdentityTest PRIVATE cxx_std_20)

target_include_directories(RunIdentityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(RunIdentityTest OpenTSBuildStamp)

target_compile_definitions(RunIdentityTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_link_libraries(RunIdentityTest PRIVATE ole32 oleaut32 uuid kernel32 shell32 user32)

set_target_properties(RunIdentityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME runidentity COMMAND RunIdentityTest)
