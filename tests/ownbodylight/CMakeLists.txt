add_executable(OwnBodyLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ownbodylighttest.cpp"
)

target_compile_features(OwnBodyLightTest PRIVATE cxx_std_20)

target_include_directories(OwnBodyLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(OwnBodyLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ownbodylight COMMAND OwnBodyLightTest)
