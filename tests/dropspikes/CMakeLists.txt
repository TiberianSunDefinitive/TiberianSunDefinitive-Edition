
add_executable(DropSpikes
    "${CMAKE_CURRENT_SOURCE_DIR}/dropspikestest.cpp"
)

target_compile_features(DropSpikes PRIVATE cxx_std_20)

target_include_directories(DropSpikes PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DropSpikes PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dropspikes COMMAND DropSpikes)
