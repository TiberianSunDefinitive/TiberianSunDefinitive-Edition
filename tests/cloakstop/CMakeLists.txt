add_executable(CloakStopTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cloakstoptest.cpp"
)

target_compile_features(CloakStopTest PRIVATE cxx_std_20)

target_include_directories(CloakStopTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CloakStopTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cloakstop COMMAND CloakStopTest)
