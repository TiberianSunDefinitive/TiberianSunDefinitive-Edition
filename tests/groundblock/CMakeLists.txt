add_executable(GroundBlockTest
    "${CMAKE_CURRENT_SOURCE_DIR}/groundblocktest.cpp"
)

target_compile_features(GroundBlockTest PRIVATE cxx_std_20)

target_include_directories(GroundBlockTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroundBlockTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groundblock COMMAND GroundBlockTest)
