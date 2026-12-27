add_executable(RMGHarborTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgharbortest.cpp"
)

target_compile_features(RMGHarborTest PRIVATE cxx_std_20)

target_include_directories(RMGHarborTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGHarborTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgharbor COMMAND RMGHarborTest)
