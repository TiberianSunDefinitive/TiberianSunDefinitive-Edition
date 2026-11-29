
add_executable(InfantryAnim
    "${CMAKE_CURRENT_SOURCE_DIR}/infantryanimtest.cpp"
)

target_compile_features(InfantryAnim PRIVATE cxx_std_20)

target_include_directories(InfantryAnim PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(InfantryAnim PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME infantryanim COMMAND InfantryAnim)
