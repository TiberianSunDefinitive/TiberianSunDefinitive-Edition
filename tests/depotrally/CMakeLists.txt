add_executable(DepotRallyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/depotrally_test.cpp"
)

target_compile_features(DepotRallyTest PRIVATE cxx_std_20)

target_include_directories(DepotRallyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DepotRallyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME depotrally COMMAND DepotRallyTest)
