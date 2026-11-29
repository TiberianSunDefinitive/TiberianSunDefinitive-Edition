add_executable(DamageKeysTest
    "${CMAKE_CURRENT_SOURCE_DIR}/damagekeystest.cpp"
)

target_compile_features(DamageKeysTest PRIVATE cxx_std_20)

target_include_directories(DamageKeysTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DamageKeysTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME damagekeys COMMAND DamageKeysTest)