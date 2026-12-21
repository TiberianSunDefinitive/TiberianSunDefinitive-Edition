add_executable(BandBoxStyleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bandboxstyletest.cpp"
    "${CMAKE_SOURCE_DIR}/code/bandboxstyle.cpp"
)

target_compile_features(BandBoxStyleTest PRIVATE cxx_std_20)

target_include_directories(BandBoxStyleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BandBoxStyleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bandboxstyle COMMAND BandBoxStyleTest)
