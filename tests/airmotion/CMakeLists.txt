add_executable(AirMotionTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airmotiontest.cpp"
)

target_compile_features(AirMotionTest PRIVATE cxx_std_20)

target_include_directories(AirMotionTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirMotionTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airmotion COMMAND AirMotionTest)
