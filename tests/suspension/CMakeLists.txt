add_executable(SuspensionTest
    "${CMAKE_CURRENT_SOURCE_DIR}/suspensiontest.cpp"
)

target_compile_features(SuspensionTest PRIVATE cxx_std_20)

target_include_directories(SuspensionTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SuspensionTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME suspension COMMAND SuspensionTest)
