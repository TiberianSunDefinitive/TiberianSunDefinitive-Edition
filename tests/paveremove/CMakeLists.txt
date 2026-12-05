add_executable(PaveRemoveTest
    "${CMAKE_CURRENT_SOURCE_DIR}/paveremovetest.cpp"
)

target_compile_features(PaveRemoveTest PRIVATE cxx_std_20)

target_include_directories(PaveRemoveTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PaveRemoveTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME paveremove COMMAND PaveRemoveTest)
