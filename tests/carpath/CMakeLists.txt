add_executable(CarPathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/carpathtest.cpp"
)

target_compile_features(CarPathTest PRIVATE cxx_std_20)

target_include_directories(CarPathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CarPathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME carpath COMMAND CarPathTest)
