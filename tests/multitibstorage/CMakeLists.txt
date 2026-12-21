add_executable(MultiTibStorageTest
    "${CMAKE_CURRENT_SOURCE_DIR}/multitibstoragetest.cpp"
)

target_compile_features(MultiTibStorageTest PRIVATE cxx_std_20)

target_include_directories(MultiTibStorageTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MultiTibStorageTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME multitibstorage COMMAND MultiTibStorageTest)
