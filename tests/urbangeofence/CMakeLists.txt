add_executable(UrbanGeofenceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/urbangeofence_test.cpp"
)

target_compile_features(UrbanGeofenceTest PRIVATE cxx_std_20)

target_include_directories(UrbanGeofenceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UrbanGeofenceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME urbangeofence COMMAND UrbanGeofenceTest)
