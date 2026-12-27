add_executable(RmgRampsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgrampstest.cpp"
)

target_compile_features(RmgRampsTest PRIVATE cxx_std_20)

target_include_directories(RmgRampsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgRampsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgramps COMMAND RmgRampsTest)
