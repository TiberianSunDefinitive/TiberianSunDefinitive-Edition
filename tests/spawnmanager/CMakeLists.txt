add_executable(SpawnManagerTest
    "${CMAKE_CURRENT_SOURCE_DIR}/spawnmanagertest.cpp"
)

target_compile_features(SpawnManagerTest PRIVATE cxx_std_20)

target_include_directories(SpawnManagerTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpawnManagerTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME spawnmanager COMMAND SpawnManagerTest)
