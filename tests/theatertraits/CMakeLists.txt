add_executable(TheaterTraitsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/theatertraitstest.cpp"
)

target_compile_features(TheaterTraitsTest PRIVATE cxx_std_20)

target_include_directories(TheaterTraitsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TheaterTraitsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME theatertraits COMMAND TheaterTraitsTest)
