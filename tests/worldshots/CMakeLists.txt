add_executable(WorldShotsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/worldshotstest.cpp"
)

target_compile_features(WorldShotsTest PRIVATE cxx_std_20)

target_include_directories(WorldShotsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WorldShotsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME worldshots COMMAND WorldShotsTest)
