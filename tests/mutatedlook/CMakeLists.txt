add_executable(MutatedLookTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mutatedlooktest.cpp"
)

target_compile_features(MutatedLookTest PRIVATE cxx_std_20)

target_include_directories(MutatedLookTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MutatedLookTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mutatedlook COMMAND MutatedLookTest)
