add_executable(XwisTest
    "${CMAKE_CURRENT_SOURCE_DIR}/xwistest.cpp"
    "${CMAKE_SOURCE_DIR}/code/xwisproto.cpp"
    "${CMAKE_SOURCE_DIR}/code/xwislobby.cpp"
    "${CMAKE_SOURCE_DIR}/code/xwissecret.cpp"
    "${CMAKE_SOURCE_DIR}/code/xwisspawn.cpp"
    "${CMAKE_SOURCE_DIR}/code/xwisclient.cpp"
)

target_compile_features(XwisTest PRIVATE cxx_std_20)

target_include_directories(XwisTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(XwisTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME xwis COMMAND XwisTest)
