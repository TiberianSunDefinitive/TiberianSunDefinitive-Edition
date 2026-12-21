add_executable(AnimCreateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/animcreate_test.cpp"
)

target_compile_features(AnimCreateTest PRIVATE cxx_std_20)

target_include_directories(AnimCreateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AnimCreateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME animcreate COMMAND AnimCreateTest)
