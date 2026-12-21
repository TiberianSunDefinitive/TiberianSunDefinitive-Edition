add_executable(WallTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/walltarget_test.cpp"
)

target_compile_features(WallTargetTest PRIVATE cxx_std_20)

target_include_directories(WallTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WallTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME walltarget COMMAND WallTargetTest)
