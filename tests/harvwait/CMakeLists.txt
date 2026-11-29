add_executable(HarvWaitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvwaittest.cpp"
)

target_compile_features(HarvWaitTest PRIVATE cxx_std_20)

target_include_directories(HarvWaitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvWaitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvwait COMMAND HarvWaitTest)
