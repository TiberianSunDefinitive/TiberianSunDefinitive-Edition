add_executable(DockMembershipTest
    "${CMAKE_CURRENT_SOURCE_DIR}/dockmembershiptest.cpp"
)

target_compile_features(DockMembershipTest PRIVATE cxx_std_20)

target_include_directories(DockMembershipTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DockMembershipTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dockmembership COMMAND DockMembershipTest)
