add_executable(UpgradeSellTest
    "${CMAKE_CURRENT_SOURCE_DIR}/upgradeselltest.cpp"
)

target_compile_features(UpgradeSellTest PRIVATE cxx_std_20)

target_include_directories(UpgradeSellTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UpgradeSellTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME upgradesell COMMAND UpgradeSellTest)
