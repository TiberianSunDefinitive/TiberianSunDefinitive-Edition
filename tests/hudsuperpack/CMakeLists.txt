add_executable(HudSuperPack
    "${CMAKE_CURRENT_SOURCE_DIR}/hudsuperpacktest.cpp"
)

target_compile_features(HudSuperPack PRIVATE cxx_std_20)

target_include_directories(HudSuperPack PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HudSuperPack PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudsuperpack COMMAND HudSuperPack)
