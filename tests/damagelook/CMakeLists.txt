add_executable(DamageLookTest
    "${CMAKE_CURRENT_SOURCE_DIR}/damagelook_test.cpp"
)

target_compile_features(DamageLookTest PRIVATE cxx_std_20)

target_include_directories(DamageLookTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DamageLookTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME damagelook COMMAND DamageLookTest)
