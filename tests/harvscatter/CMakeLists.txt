add_executable(HarvScatterTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvscattertest.cpp"
)

target_compile_features(HarvScatterTest PRIVATE cxx_std_20)

target_include_directories(HarvScatterTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvScatterTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvscatter COMMAND HarvScatterTest)
