add_executable(DepotWait
    "${CMAKE_CURRENT_SOURCE_DIR}/depotwaittest.cpp"
)

target_compile_features(DepotWait PRIVATE cxx_std_20)

target_include_directories(DepotWait PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DepotWait PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME depotwait COMMAND DepotWait)
