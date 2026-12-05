add_executable(LunarTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lunartest.cpp"
)

target_compile_features(LunarTest PRIVATE cxx_std_20)

target_include_directories(LunarTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LunarTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lunar COMMAND LunarTest)
