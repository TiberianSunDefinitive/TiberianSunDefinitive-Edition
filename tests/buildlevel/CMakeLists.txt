add_executable(BuildLevelTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildlevelcontract.cpp"
)

target_compile_features(BuildLevelTest PRIVATE cxx_std_20)

target_include_directories(BuildLevelTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildLevelTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildlevel COMMAND BuildLevelTest)
