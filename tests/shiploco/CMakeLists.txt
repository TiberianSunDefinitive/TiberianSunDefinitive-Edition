add_executable(ShipLocoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shiplocotest.cpp"
    "${CMAKE_SOURCE_DIR}/code/ilocos_i.c"
)

target_compile_features(ShipLocoTest PRIVATE cxx_std_20)

target_include_directories(ShipLocoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShipLocoTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shiploco COMMAND ShipLocoTest)
