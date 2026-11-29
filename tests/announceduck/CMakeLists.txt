add_executable(AnnounceDuck
    "${CMAKE_CURRENT_SOURCE_DIR}/announceducktest.cpp"
)

target_compile_features(AnnounceDuck PRIVATE cxx_std_20)

target_include_directories(AnnounceDuck PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AnnounceDuck PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME announceduck COMMAND AnnounceDuck)
