add_executable(BlueTibTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bluetibtest.cpp"
)

target_compile_features(BlueTibTest PRIVATE cxx_std_20)

target_include_directories(BlueTibTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BlueTibTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bluetib COMMAND BlueTibTest)
