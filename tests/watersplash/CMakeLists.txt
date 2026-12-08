add_executable(WaterSplashTest
    "${CMAKE_CURRENT_SOURCE_DIR}/watersplashtest.cpp"
)

target_compile_features(WaterSplashTest PRIVATE cxx_std_20)

target_include_directories(WaterSplashTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterSplashTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME watersplash COMMAND WaterSplashTest)
