add_executable(WaterShoreTest
    "${CMAKE_CURRENT_SOURCE_DIR}/watershore_test.cpp"
)

target_compile_features(WaterShoreTest PRIVATE cxx_std_20)

target_include_directories(WaterShoreTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterShoreTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME watershore COMMAND WaterShoreTest)
