add_executable(PrereqGroupsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/prereqgroupstest.cpp"
)

target_compile_features(PrereqGroupsTest PRIVATE cxx_std_20)

target_include_directories(PrereqGroupsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PrereqGroupsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME prereqgroups COMMAND PrereqGroupsTest)
