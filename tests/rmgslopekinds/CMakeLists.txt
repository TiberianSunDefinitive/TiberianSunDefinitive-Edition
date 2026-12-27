add_executable(RmgSlopeKindsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgslopekindstest.cpp"
)

target_compile_features(RmgSlopeKindsTest PRIVATE cxx_std_20)

target_include_directories(RmgSlopeKindsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgSlopeKindsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgslopekinds COMMAND RmgSlopeKindsTest)
