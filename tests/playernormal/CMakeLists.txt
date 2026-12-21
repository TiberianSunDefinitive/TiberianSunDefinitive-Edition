add_executable(PlayerNormalTest
    "${CMAKE_CURRENT_SOURCE_DIR}/playernormaltest.cpp"
)

target_compile_features(PlayerNormalTest PRIVATE cxx_std_20)

target_include_directories(PlayerNormalTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PlayerNormalTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME playernormal COMMAND PlayerNormalTest)
