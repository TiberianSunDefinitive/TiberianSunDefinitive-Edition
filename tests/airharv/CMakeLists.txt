add_executable(AirHarvTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airharvtest.cpp"
)

target_compile_features(AirHarvTest PRIVATE cxx_std_20)

target_include_directories(AirHarvTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirHarvTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airharv COMMAND AirHarvTest)
