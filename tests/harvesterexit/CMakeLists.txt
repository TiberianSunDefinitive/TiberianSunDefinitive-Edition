add_executable(HarvesterExitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvesterexit_test.cpp"
)

target_compile_features(HarvesterExitTest PRIVATE cxx_std_20)

target_include_directories(HarvesterExitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvesterExitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvesterexit COMMAND HarvesterExitTest)
