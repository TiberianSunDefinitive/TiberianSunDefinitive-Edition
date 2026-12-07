add_executable(SiegeTruceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/siegetrucetest.cpp"
)

target_compile_features(SiegeTruceTest PRIVATE cxx_std_20)

target_include_directories(SiegeTruceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SiegeTruceTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(SiegeTruceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME siegetruce COMMAND SiegeTruceTest)
