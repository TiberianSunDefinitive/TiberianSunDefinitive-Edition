add_executable(CnCNetLobbyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cncnetlobbytest.cpp"
    "${CMAKE_SOURCE_DIR}/code/cncnetlobby.cpp"
)

target_compile_features(CnCNetLobbyTest PRIVATE cxx_std_20)

target_include_directories(CnCNetLobbyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CnCNetLobbyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cncnetlobby COMMAND CnCNetLobbyTest)
