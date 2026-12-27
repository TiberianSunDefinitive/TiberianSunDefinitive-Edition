add_executable(StormLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/stormlighttest.cpp"
)

target_compile_features(StormLightTest PRIVATE cxx_std_20)

target_include_directories(StormLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StormLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME stormlight COMMAND StormLightTest)
