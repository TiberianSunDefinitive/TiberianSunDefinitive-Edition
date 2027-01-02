add_executable(UpdaterClientTest
    "${CMAKE_CURRENT_SOURCE_DIR}/updaterclient_test.cpp"
    "${CMAKE_SOURCE_DIR}/code/updater/update_config.cpp"
)

target_compile_features(UpdaterClientTest PRIVATE cxx_std_20)
target_compile_options(UpdaterClientTest PRIVATE /W4)

target_include_directories(UpdaterClientTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UpdaterClientTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME updaterclient COMMAND UpdaterClientTest)
