add_executable(HitSparksMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hitsparksmathtest.cpp"
)

target_compile_features(HitSparksMathTest PRIVATE cxx_std_20)

target_include_directories(HitSparksMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HitSparksMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hitsparksmath COMMAND HitSparksMathTest)
