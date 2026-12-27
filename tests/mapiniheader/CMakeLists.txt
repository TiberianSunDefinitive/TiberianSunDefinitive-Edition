add_executable(MapIniHeaderTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mapiniheader_test.cpp"
)

target_compile_features(MapIniHeaderTest PRIVATE cxx_std_20)

target_include_directories(MapIniHeaderTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MapIniHeaderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mapiniheader COMMAND MapIniHeaderTest)
