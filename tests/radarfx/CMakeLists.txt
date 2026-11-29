add_executable(RadarFxTest
    "${CMAKE_CURRENT_SOURCE_DIR}/radarfxtest.cpp"
)

target_compile_features(RadarFxTest PRIVATE cxx_std_20)

target_include_directories(RadarFxTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RadarFxTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME radarfx COMMAND RadarFxTest)
