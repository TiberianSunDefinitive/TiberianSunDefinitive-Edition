add_executable(PoweredUpgradeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/poweredupgradetest.cpp"
)

target_compile_features(PoweredUpgradeTest PRIVATE cxx_std_20)

target_include_directories(PoweredUpgradeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(PoweredUpgradeTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(PoweredUpgradeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME poweredupgrade COMMAND PoweredUpgradeTest)
