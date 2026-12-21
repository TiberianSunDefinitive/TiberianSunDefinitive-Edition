add_executable(RunIdentityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/runidentitytest.cpp"
)

target_compile_features(RunIdentityTest PRIVATE cxx_std_20)

target_include_directories(RunIdentityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RunIdentityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME runidentity COMMAND RunIdentityTest)
