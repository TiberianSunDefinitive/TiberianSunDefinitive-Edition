add_executable(VeinOwnerTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veinowner_test.cpp"
)

target_compile_features(VeinOwnerTest PRIVATE cxx_std_20)

target_include_directories(VeinOwnerTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinOwnerTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veinowner COMMAND VeinOwnerTest)
