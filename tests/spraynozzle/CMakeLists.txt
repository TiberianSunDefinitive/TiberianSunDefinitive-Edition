add_executable(SprayNozzleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/spraynozzletest.cpp"
)

target_compile_features(SprayNozzleTest PRIVATE cxx_std_20)

target_include_directories(SprayNozzleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SprayNozzleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME spraynozzle COMMAND SprayNozzleTest)
