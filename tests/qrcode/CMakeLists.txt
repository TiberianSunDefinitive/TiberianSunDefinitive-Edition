add_executable(QRCodeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/qrcodetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/qrcode.cpp"
)

target_compile_features(QRCodeTest PRIVATE cxx_std_20)

target_include_directories(QRCodeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(QRCodeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME qrcode COMMAND QRCodeTest)
