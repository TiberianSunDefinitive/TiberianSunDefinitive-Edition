add_executable(RMGMountainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgmountaintest.cpp"
)

target_compile_features(RMGMountainTest PRIVATE cxx_std_20)

target_include_directories(RMGMountainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGMountainTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgmountain COMMAND RMGMountainTest)
