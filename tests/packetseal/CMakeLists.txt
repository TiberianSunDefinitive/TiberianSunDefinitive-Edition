add_executable(PacketSealTest
    "${CMAKE_CURRENT_SOURCE_DIR}/packetsealtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/packetseal.cpp"
)

target_compile_features(PacketSealTest PRIVATE cxx_std_20)

target_include_directories(PacketSealTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(PacketSealTest PRIVATE
    NOMINMAX
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(PacketSealTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME packetseal COMMAND PacketSealTest)
