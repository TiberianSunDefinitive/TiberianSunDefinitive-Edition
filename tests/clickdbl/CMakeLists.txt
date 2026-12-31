add_executable(ClickDblTest
    "${CMAKE_CURRENT_SOURCE_DIR}/clickdbltest.cpp"
)

target_compile_features(ClickDblTest PRIVATE cxx_std_20)

target_include_directories(ClickDblTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ClickDblTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME clickdbl COMMAND ClickDblTest)
