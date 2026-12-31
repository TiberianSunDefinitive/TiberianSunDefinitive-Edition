function(add_landplan_test target name)
    add_executable(${target} ${ARGN})
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/code")
    target_compile_definitions(${target} PRIVATE NOMINMAX)
    target_compile_options(${target} PRIVATE
        $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
        $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
    )
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ${name} COMMAND ${target})
endfunction()

add_landplan_test(LandBookTests landbook
    "${CMAKE_CURRENT_SOURCE_DIR}/landbooktest.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
)

add_landplan_test(PlanRampTests planramp
    "${CMAKE_CURRENT_SOURCE_DIR}/planramptest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/planramp.cpp"
)

add_landplan_test(PlanRoadTests planroad
    "${CMAKE_CURRENT_SOURCE_DIR}/planroadtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/planroad.cpp"
)

add_landplan_test(PlanBridgeTests planbridge
    "${CMAKE_CURRENT_SOURCE_DIR}/planbridgetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/planbridge.cpp"
)

add_landplan_test(PlanTunnelTests plantunnel
    "${CMAKE_CURRENT_SOURCE_DIR}/plantunneltest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/plantunnel.cpp"
)

add_landplan_test(PlanStandingTests planstanding
    "${CMAKE_CURRENT_SOURCE_DIR}/planstandingtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/planramp.cpp"
    "${CMAKE_SOURCE_DIR}/code/planroad.cpp"
    "${CMAKE_SOURCE_DIR}/code/planbridge.cpp"
    "${CMAKE_SOURCE_DIR}/code/plantunnel.cpp"
)

add_landplan_test(BrushGroundTests brushground
    "${CMAKE_CURRENT_SOURCE_DIR}/brushgroundtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/plantile.cpp"
    "${CMAKE_SOURCE_DIR}/code/planheight.cpp"
)

add_landplan_test(BrushEdgesTests brushedges
    "${CMAKE_CURRENT_SOURCE_DIR}/brushedgestest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/landbook.cpp"
    "${CMAKE_SOURCE_DIR}/code/plancliff.cpp"
    "${CMAKE_SOURCE_DIR}/code/planshore.cpp"
)
