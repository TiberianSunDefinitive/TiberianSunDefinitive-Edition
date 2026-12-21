add_executable(TibStorageTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibstoragetest.cpp"
)

target_compile_features(TibStorageTest PRIVATE cxx_std_20)

target_include_directories(TibStorageTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibStorageTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibstorage COMMAND TibStorageTest)
