add_executable(RMGAirportTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgairporttest.cpp"
)

target_compile_features(RMGAirportTest PRIVATE cxx_std_20)

target_include_directories(RMGAirportTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGAirportTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgairport COMMAND RMGAirportTest)
