add_executable(MotionMapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/motionmap_test.cpp"
)

target_compile_features(MotionMapTest PRIVATE cxx_std_20)

target_include_directories(MotionMapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MotionMapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME motionmap COMMAND MotionMapTest)
