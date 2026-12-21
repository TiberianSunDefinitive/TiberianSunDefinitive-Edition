add_executable(ContrailTest
    "${CMAKE_CURRENT_SOURCE_DIR}/contrail_test.cpp"
)

target_compile_features(ContrailTest PRIVATE cxx_std_20)

target_include_directories(ContrailTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ContrailTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME contrail COMMAND ContrailTest)
