
add_executable(RmgDigest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgdigesttest.cpp"
)

target_compile_features(RmgDigest PRIVATE cxx_std_20)

target_include_directories(RmgDigest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgDigest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgdigest COMMAND RmgDigest)
