add_executable(BridgeDamageTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bridgedamage_test.cpp"
)

target_compile_features(BridgeDamageTest PRIVATE cxx_std_20)

target_include_directories(BridgeDamageTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BridgeDamageTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bridgedamage COMMAND BridgeDamageTest)
