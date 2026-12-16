add_executable(IssueKeysTest
    "${CMAKE_CURRENT_SOURCE_DIR}/issuekeystest.cpp"
)

target_compile_features(IssueKeysTest PRIVATE cxx_std_20)

target_include_directories(IssueKeysTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IssueKeysTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME issuekeys COMMAND IssueKeysTest)