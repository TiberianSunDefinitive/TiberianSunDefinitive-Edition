add_executable(InfantryPhysicsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/infantryphysicstest.cpp"
)

target_compile_features(InfantryPhysicsTest PRIVATE cxx_std_20)

target_include_directories(InfantryPhysicsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(InfantryPhysicsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME infantryphysics COMMAND InfantryPhysicsTest)
