add_executable(UpgradePreqTest
    "${CMAKE_CURRENT_SOURCE_DIR}/upgradepreq_test.cpp"
)

target_compile_features(UpgradePreqTest PRIVATE cxx_std_20)

target_include_directories(UpgradePreqTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UpgradePreqTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME upgradepreq COMMAND UpgradePreqTest)
