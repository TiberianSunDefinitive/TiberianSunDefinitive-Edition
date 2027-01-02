# Limit the generated solution to supported configurations.
set(CMAKE_CONFIGURATION_TYPES Debug Release CACHE STRING "" FORCE)

# x64 is the supported build; Win32 still builds.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "OpenTS builds as 32-bit x86 (-A Win32) or 64-bit x64 (-A x64).")
endif()

#
# ---------------------------------------------------------
# Directories that build as their own project
# ---------------------------------------------------------
#
set(SUBPROJECT_DIRS
    "language"
    "vqalib"
)

#
# ---------------------------------------------------------
# Gather all potential OpenTS files
# ---------------------------------------------------------
#
file(GLOB_RECURSE OPENTS_RAW CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.rc"
)

#
# ---------------------------------------------------------
# Remove files that belong to a subproject
# ---------------------------------------------------------
#
set(OPENTS_SRC "")
foreach(f ${OPENTS_RAW})
    set(EXCLUDED FALSE)
    foreach(dir ${SUBPROJECT_DIRS})
        if(f MATCHES "^${CMAKE_CURRENT_SOURCE_DIR}/${dir}/.*")
            set(EXCLUDED TRUE)
        endif()
    endforeach()

    if(NOT EXCLUDED)
        list(APPEND OPENTS_SRC "${f}")
    endif()
endforeach()

#
# ---------------------------------------------------------
# Create actual OpenTS executable (Win32)
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Creating '${PROJECT_NAME}' executable...")

add_executable(OpenTS WIN32 ${OPENTS_SRC})
target_compile_features(OpenTS PRIVATE cxx_std_20)

#
# ---------------------------------------------------------
# Output paths
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Setting binary output paths...")

set_target_properties(OpenTS PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"

    # Built under the shipped names, so the executable, the symbol file the debug record
    # names, and the map reach the run directory without a rename.
    OUTPUT_NAME_DEBUG "GameD"
    OUTPUT_NAME_RELEASE "Game"
    PDB_NAME_DEBUG "GameD"
    PDB_NAME_RELEASE "Game"
)

set_target_properties(OpenTS PROPERTIES
    VS_DEBUGGER_COMMAND "${TS_RUN_DIR}/$<TARGET_FILE_NAME:OpenTS>"
    VS_DEBUGGER_WORKING_DIRECTORY "${TS_RUN_DIR}"
)

#
# ---------------------------------------------------------
# Compile flags
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Applying compiler flags...")

set(OPENTS_COMPILE_OPTIONS

    # ================= DEBUG =================
    $<$<CONFIG:Debug>:

        # ---------- C++ ----------
        # /arch:SSE2 (Win32; implied on x64) -- IEEE-754 single precision, no x87 excess precision.
        # /fp:precise -- no reassociation of the engine's accumulations.
        $<$<COMPILE_LANGUAGE:CXX>:
            /Z7 /FS /Od /RTC1 /GR $<$<CXX_COMPILER_ID:MSVC>:/MP> /EHsc /Oy- /MTd /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise
        >

        # ---------- C ----------
        $<$<COMPILE_LANGUAGE:C>:
            /Z7 /FS /Od /RTC1 $<$<C_COMPILER_ID:MSVC>:/MP> /Oy- /MTd ${OPENTS_ARCH_SSE2} /fp:precise
        >
    >

    # ================= RELEASE =================
    $<$<CONFIG:Release>:

        # ---------- C++ ----------
        # /arch:SSE2 (Win32; implied on x64) -- IEEE-754 single precision, no x87 excess precision.
        # /fp:precise -- no reassociation of the engine's accumulations.
        $<$<COMPILE_LANGUAGE:CXX>:
            /Z7 /FS /O2 /GF /GR $<$<CXX_COMPILER_ID:MSVC>:/MP> /EHsc /MT /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise
        >

        # ---------- C ----------
        $<$<COMPILE_LANGUAGE:C>:
            /Z7 /FS /O2 /GF $<$<C_COMPILER_ID:MSVC>:/MP> /MT ${OPENTS_ARCH_SSE2} /fp:precise
        >
    >
)

target_compile_options(OpenTS PRIVATE ${OPENTS_COMPILE_OPTIONS})

#
# ---------------------------------------------------------
# Subprojects
# ---------------------------------------------------------
#
# The VQA player carries its own project, and hands OpenTS its include path along with the
# library, so the movie code is reached the same way from anywhere in the solution.
add_subdirectory(vqalib)

#
# ---------------------------------------------------------
# Modernization library
# ---------------------------------------------------------
#
# The library is compiled from its sources. The prebuilt lib/OpenTSModernization.lib is Win32-only
# and stays reachable for a Win32 build with OPENTS_MODERNIZATION_FROM_SOURCE=OFF.
# Where the modernization folder is, first match wins: an explicit -DOPENTS_MODERNIZATION_DIR (the cache entry
# below), $SUN_DEV_DIR/modernization when SUN_DEV_DIR is set, a modernization folder inside the repository root (the
# published layout), the folder beside the checkout (the main checkout and a worktree both sit one or two levels
# below the folder that holds it), else the old place.
set(_OPENTS_MOD_DEFAULT "c:/Westwood/SUN/modernization")
set(_ots_cands)
if(DEFINED ENV{SUN_DEV_DIR})
    list(APPEND _ots_cands "$ENV{SUN_DEV_DIR}/modernization")
endif()
list(APPEND _ots_cands
    "${CMAKE_CURRENT_LIST_DIR}/../modernization"
    "${CMAKE_CURRENT_LIST_DIR}/../../modernization"
    "${CMAKE_CURRENT_LIST_DIR}/../../../modernization")
foreach(_ots_cand IN LISTS _ots_cands)
    if(EXISTS "${_ots_cand}/src")
        get_filename_component(_OPENTS_MOD_DEFAULT "${_ots_cand}" ABSOLUTE)
        break()
    endif()
endforeach()
set(OPENTS_MODERNIZATION_DIR "${_OPENTS_MOD_DEFAULT}" CACHE PATH "Modernization library root (include, lib, src)")
option(OPENTS_MODERNIZATION_FROM_SOURCE "Compile the modernization library from its sources" ON)

if(OPENTS_MODERNIZATION_FROM_SOURCE)
    file(GLOB_RECURSE OPENTS_MODERNIZATION_SRC CONFIGURE_DEPENDS "${OPENTS_MODERNIZATION_DIR}/src/*.cpp")
    if(NOT OPENTS_MODERNIZATION_SRC)
        message(FATAL_ERROR "No modernization sources under ${OPENTS_MODERNIZATION_DIR}/src.")
    endif()
    add_library(OpenTSModernization STATIC ${OPENTS_MODERNIZATION_SRC})
    target_compile_features(OpenTSModernization PRIVATE cxx_std_20)
    target_compile_options(OpenTSModernization PRIVATE ${OPENTS_COMPILE_OPTIONS})
    target_include_directories(OpenTSModernization PUBLIC "${OPENTS_MODERNIZATION_DIR}/include")
    set_target_properties(OpenTSModernization PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
    set(OPENTS_MODERNIZATION_LIB OpenTSModernization)
else()
    set(OPENTS_MODERNIZATION_LIB "${OPENTS_MODERNIZATION_DIR}/lib/OpenTSModernization.lib")
endif()

message(STATUS "${PROJECT_NAME}: Adding include paths...")
target_include_directories(OpenTS PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${OPENTS_GENERATED_DIR}"
    "${OPENTS_MODERNIZATION_DIR}/include"
)

# miniaudio carries the world (spatial) audio, music streaming, and voice decoding. The same
# definitions apply to the one C file that compiles it and to every file that includes its header,
# so the structs match. stb_vorbis provides OGG Vorbis decoding inside miniaudio_impl.c.
target_include_directories(OpenTS PRIVATE
    "${CMAKE_SOURCE_DIR}/thirdparty/miniaudio"
    "${CMAKE_SOURCE_DIR}/thirdparty/stb"
)
target_compile_definitions(OpenTS PRIVATE
    MA_ENABLE_ONLY_SPECIFIC_BACKENDS MA_ENABLE_WASAPI MA_ENABLE_NULL
    MA_NO_ENCODING MA_NO_GENERATION MA_NO_MP3)

set(OPENTS_STEAMWORKS_SDK "" CACHE PATH "Optional external Steamworks SDK root for CnCNet friend invitations")
if(OPENTS_STEAMWORKS_SDK)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Steam invitations require the x64 Visual Studio toolchain.")
    endif()
    set(_steam_lib "${OPENTS_STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.lib")
    if(NOT EXISTS "${OPENTS_STEAMWORKS_SDK}/public/steam/steam_api.h" OR NOT EXISTS "${_steam_lib}")
        message(FATAL_ERROR "OPENTS_STEAMWORKS_SDK must contain public/steam/steam_api.h and redistributable_bin/win64/steam_api64.lib.")
    endif()
    set_property(SOURCE steamfriendsopents.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${OPENTS_STEAMWORKS_SDK}/public")
    set_property(SOURCE steamfriendsopents.cpp APPEND PROPERTY COMPILE_DEFINITIONS OPENTS_STEAMWORKS=1)
    target_link_libraries(OpenTS PRIVATE "${_steam_lib}" delayimp)
    target_link_options(OpenTS PRIVATE "/DELAYLOAD:steam_api64.dll")
endif()

# The generated build stamp has to exist before anything compiles.
add_dependencies(OpenTS OpenTSBuildStamp TSDE-Updater)

# Only the renderer's own translation unit sees bgfx, so its headers and the shaders it
# embeds are put on that file rather than on the whole target.
set(BGFX_ROOT "${CMAKE_SOURCE_DIR}/thirdparty/bgfx.cmake/bgfx")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/bgfxbackend.cpp" PROPERTIES
    INCLUDE_DIRECTORIES
        "${BGFX_ROOT}/include;${CMAKE_SOURCE_DIR}/thirdparty/bgfx.cmake/bx/include;${BGFX_ROOT}/examples/common/imgui"
    COMPILE_DEFINITIONS
        "BX_CONFIG_DEBUG=$<IF:$<CONFIG:Debug>,1,$<BOOL:${BX_CONFIG_DEBUG}>>"
    COMPILE_OPTIONS "/Zc:preprocessor"
)

# bx rewrites __stdcall while its headers are being parsed by clang-cl.  Force the
# compatibility header into the renderer translation unit as well as bx/bgfx so the
# MSVC standard-library headers that follow still see the Win32 calling convention.
if(OPENTS_EXPERIMENTAL_CLANG_CL AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/bgfxbackend.cpp" APPEND PROPERTY
        COMPILE_OPTIONS "/FI${CMAKE_SOURCE_DIR}/thirdparty/bx-clang-compat.h"
    )
endif()

#
# ---------------------------------------------------------
# GPU terrain pass (Phase 3 prototype)
# ---------------------------------------------------------
#
# gputerrain.cpp is a second bgfx translation unit. While OPENTS_GPU_TERRAIN is 0 in
# gputerrain.h it compiles to stubs and needs no shaders, so it shares the backend's
# settings and nothing else changes.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/gputerrain.cpp" PROPERTIES
    INCLUDE_DIRECTORIES
        "${BGFX_ROOT}/include;${CMAKE_SOURCE_DIR}/thirdparty/bgfx.cmake/bx/include"
    COMPILE_DEFINITIONS
        "BX_CONFIG_DEBUG=$<IF:$<CONFIG:Debug>,1,$<BOOL:${BX_CONFIG_DEBUG}>>"
    COMPILE_OPTIONS "/Zc:preprocessor"
)
if(OPENTS_EXPERIMENTAL_CLANG_CL AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gputerrain.cpp" APPEND PROPERTY
        COMPILE_OPTIONS "/FI${CMAKE_SOURCE_DIR}/thirdparty/bx-clang-compat.h"
    )
endif()

foreach(_opents_bgfx_tu
    "${CMAKE_CURRENT_SOURCE_DIR}/gpupost.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpucompare.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpusprite.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpulight.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpufield.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpudepth.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpucfx.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpumesh.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tibmodels.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpumuzzle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpumovie.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpuspan.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpushell.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpugrass.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/zoomdetail.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/waterdisp.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpufps.cpp"
)
    set_source_files_properties("${_opents_bgfx_tu}" PROPERTIES
        INCLUDE_DIRECTORIES
            "${BGFX_ROOT}/include;${CMAKE_SOURCE_DIR}/thirdparty/bgfx.cmake/bx/include"
        COMPILE_DEFINITIONS
            "BX_CONFIG_DEBUG=$<IF:$<CONFIG:Debug>,1,$<BOOL:${BX_CONFIG_DEBUG}>>"
        COMPILE_OPTIONS "/Zc:preprocessor"
    )
    if(OPENTS_EXPERIMENTAL_CLANG_CL AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        set_property(SOURCE "${_opents_bgfx_tu}" APPEND PROPERTY
            COMPILE_OPTIONS "/FI${CMAKE_SOURCE_DIR}/thirdparty/bx-clang-compat.h"
        )
    endif()
endforeach()

# The shaders are compiled to C headers by bgfx's shaderc: the in-tree target when
# thirdparty builds the bgfx tools, otherwise a shaderc found on the PATH or named by
# OPENTS_SHADERC. Off by default, since the shipped build does not use the pass.
option(OPENTS_GPU_SHADERS "Compile the GPU terrain shaders with bgfx shaderc" OFF)

if(OPENTS_GPU_SHADERS)
    if(TARGET shaderc)
        set(OPENTS_SHADERC_COMMAND shaderc)
    else()
        find_program(OPENTS_SHADERC NAMES shaderc shadercRelease shadercDebug)
        set(OPENTS_SHADERC_COMMAND "${OPENTS_SHADERC}")
    endif()

    if(NOT OPENTS_SHADERC_COMMAND)
        message(FATAL_ERROR
            "OPENTS_GPU_SHADERS needs bgfx shaderc. Either build the bgfx tools "
            "(BGFX_BUILD_TOOLS and BGFX_BUILD_TOOLS_SHADER in thirdparty/CMakeLists.txt) or "
            "pass -DOPENTS_SHADERC=<path to shaderc.exe>.")
    endif()

    set(OPENTS_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    set(OPENTS_SHADER_OUT "${CMAKE_BINARY_DIR}/generated/shaders")
    set(OPENTS_SHADER_VARYING "${OPENTS_SHADER_DIR}/varying_gputerrain.def.sc")

    # profile;platform;output folder;array suffix. The suffixes and folders follow
    # bgfx's own embedded shader naming (bgfxToolUtils.cmake).
    set(OPENTS_SHADER_PROFILES
        "s_5_0|windows|dxbc|dxbc"
        "s_6_0|windows|dxil|dxil"
        "spirv|linux|spirv|spv"
    )

    set(OPENTS_SHADER_JOBS
        "vertex|vs_gputerrain|varying_gputerrain.def.sc"
        "vertex|vs_gputerrain_mesh|varying_gputerrain_mesh.def.sc"
        "fragment|fs_gputerrain|varying_gputerrain.def.sc"
        "fragment|fs_gputerrain_land|varying_gputerrain.def.sc"
        "fragment|fs_gputerrain_snow|varying_gputerrain.def.sc"
        "fragment|fs_gputerrain_snow_land|varying_gputerrain.def.sc"
        "vertex|vs_gpulight|varying_gpulight.def.sc"
        "fragment|fs_gpulight|varying_gpulight.def.sc"
        "vertex|vs_glow|varying_gpupost.def.sc"
        "fragment|fs_glow|varying_gpupost.def.sc"
        "vertex|vs_haze|varying_gpupost.def.sc"
        "fragment|fs_haze_splat|varying_gpupost.def.sc"
        "fragment|fs_haze_resolve|varying_gpupost.def.sc"
        "fragment|fs_weather|varying_gpupost.def.sc"
        "fragment|fs_weather_bank|varying_gpupost.def.sc"
        "fragment|fs_overlaykey|varying_gpupost.def.sc"
        "fragment|fs_uirestore|varying_gpupost.def.sc"
        "vertex|vs_worldfx|varying_gpupost.def.sc"
        "fragment|fs_worldfx|varying_gpupost.def.sc"
        "fragment|fs_worldfx_map|varying_gpupost.def.sc"
        "fragment|fs_worldfx_scene|varying_gpupost.def.sc"
        "fragment|fs_worldfx_mutant|varying_gpupost.def.sc"
        "fragment|fs_worldfx_mutant_field|varying_gpupost.def.sc"
        "fragment|fs_worldlight|varying_gpupost.def.sc"
        "fragment|fs_worldlight_noface|varying_gpupost.def.sc"
        "fragment|fs_worldlight_soft|varying_gpupost.def.sc"
        "fragment|fs_waterfx|varying_gpupost.def.sc"
        "fragment|fs_waterfx_basic|varying_gpupost.def.sc"
        "fragment|fs_waterfx_rock|varying_gpupost.def.sc"
        "fragment|fs_waterfx_mist|varying_gpupost.def.sc"
        "fragment|fs_hdrbloom|varying_gpupost.def.sc"
        "fragment|fs_hdrresolve|varying_gpupost.def.sc"
        "vertex|vs_gpusprite|varying_gpusprite.def.sc"
        "fragment|fs_gpusprite|varying_gpusprite.def.sc"
        "vertex|vs_shroud|varying_shroud.def.sc"
        "fragment|fs_shroud|varying_shroud.def.sc"
        "fragment|fs_present_sharp|varying_shroud.def.sc"
        "fragment|fs_present_hdr10|varying_shroud.def.sc"
        "fragment|fs_aa_fxaa|varying_shroud.def.sc"
        "fragment|fs_aa_smaa_edge|varying_shroud.def.sc"
        "fragment|fs_aa_smaa_blend|varying_shroud.def.sc"
        "fragment|fs_unitoutline|varying_shroud.def.sc"
        "vertex|vs_cfx|varying_cfx.def.sc"
        "fragment|fs_cfx|varying_cfx.def.sc"
        "fragment|fs_vqa_decode|varying_gpupost.def.sc"
        "fragment|fs_vqa_restore|varying_gpupost.def.sc"
        "fragment|fs_vqa_present|varying_gpupost.def.sc"
        "compute|cs_span_input|varying_gpupost.def.sc"
        "compute|cs_span_conv3x3|varying_gpupost.def.sc"
        "compute|cs_span_cat1x1|varying_gpupost.def.sc"
        "compute|cs_span_shuffle|varying_gpupost.def.sc"
        "fragment|fs_holoshell|varying_gpupost.def.sc"
        "fragment|fs_shell_layer|varying_gpupost.def.sc"
        "fragment|fs_shell_glass|varying_gpupost.def.sc"
        "vertex|vs_grassblade|varying_grassblade.def.sc"
        "fragment|fs_grassblade|varying_grassblade.def.sc"
        "fragment|fs_zoommask|varying_shroud.def.sc"
        "fragment|fs_zoomdetail|varying_shroud.def.sc"
        "vertex|vs_gpumesh|varying_gpumesh.def.sc"
        "fragment|fs_gpumesh|varying_gpumesh.def.sc"
        "fragment|fs_gpumesh_zoom|varying_gpumesh.def.sc"
        "fragment|fs_gpumesh_tile|varying_gpumesh.def.sc"
        "fragment|fs_cliff|varying_gpumesh.def.sc"
        "fragment|fs_cliff_zoom|varying_gpumesh.def.sc"
        "fragment|fs_cliff_tile|varying_gpumesh.def.sc"
        "vertex|vs_tibmodels|varying_tibmodels.def.sc"
        "fragment|fs_tibmodels|varying_tibmodels.def.sc"
        "fragment|fs_tibmodels_zoom|varying_tibmodels.def.sc"
        "vertex|vs_gpumuzzle|varying_gpumuzzle.def.sc"
        "fragment|fs_gpumuzzle|varying_gpumuzzle.def.sc"
        "fragment|fs_wdstep|varying_gpupost.def.sc"
        "fragment|fs_wdpush|varying_gpupost.def.sc"
        "fragment|fs_wdresolve|varying_gpupost.def.sc"
        "fragment|fs_wdsplat|varying_gpupost.def.sc"
        "vertex|vs_fps_sky|varying_fps_sky.def.sc"
        "fragment|fs_fps_sky|varying_fps_sky.def.sc"
        "vertex|vs_fps_terrain|varying_fps_terrain.def.sc"
        "fragment|fs_fps_terrain|varying_fps_terrain.def.sc"
        "vertex|vs_fps_mesh|varying_gpumesh.def.sc"
        "fragment|fs_fps_mesh|varying_gpumesh.def.sc"
        "vertex|vs_fps_tib|varying_tibmodels.def.sc"
        "fragment|fs_fps_tib|varying_tibmodels.def.sc"
        "vertex|vs_fps_billboard|varying_fps_billboard.def.sc"
        "fragment|fs_fps_billboard|varying_fps_billboard.def.sc"
    )

    set(OPENTS_SHADER_HEADERS "")
    set(OPENTS_SHADER_SOURCES "${OPENTS_SHADER_VARYING}" "${OPENTS_SHADER_DIR}/varying_gputerrain_mesh.def.sc" "${OPENTS_SHADER_DIR}/varying_cfx.def.sc" "${OPENTS_SHADER_DIR}/varying_gpulight.def.sc" "${OPENTS_SHADER_DIR}/varying_gpupost.def.sc" "${OPENTS_SHADER_DIR}/varying_gpusprite.def.sc" "${OPENTS_SHADER_DIR}/varying_shroud.def.sc" "${OPENTS_SHADER_DIR}/varying_fps_sky.def.sc" "${OPENTS_SHADER_DIR}/varying_fps_terrain.def.sc" "${OPENTS_SHADER_DIR}/varying_fps_billboard.def.sc")
    foreach(job ${OPENTS_SHADER_JOBS})
        string(REPLACE "|" ";" job_fields "${job}")
        list(GET job_fields 0 stage)
        list(GET job_fields 1 source_name)
        list(GET job_fields 2 varying_name)
        set(source "${OPENTS_SHADER_DIR}/${source_name}.sc")
        set(varying_path "${OPENTS_SHADER_DIR}/${varying_name}")
        list(APPEND OPENTS_SHADER_SOURCES "${source}")

        foreach(entry ${OPENTS_SHADER_PROFILES})
            string(REPLACE "|" ";" fields "${entry}")
            list(GET fields 0 profile)
            list(GET fields 1 platform)
            list(GET fields 2 folder)
            list(GET fields 3 suffix)

            set(output "${OPENTS_SHADER_OUT}/${folder}/${source_name}.sc.bin.h")
            add_custom_command(
                OUTPUT "${output}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENTS_SHADER_OUT}/${folder}"
                COMMAND ${OPENTS_SHADERC_COMMAND}
                    -f "${source}" -o "${output}" --bin2c "${source_name}_${suffix}"
                    --type ${stage} --platform ${platform} --profile ${profile}
                    --varyingdef "${varying_path}" -i "${BGFX_ROOT}/src"
                    -O "$<IF:$<CONFIG:Debug>,0,3>" --Werror
                MAIN_DEPENDENCY "${source}"
                DEPENDS "${varying_path}"
                COMMENT "shaderc ${source_name} (${profile})"
                VERBATIM
            )
            list(APPEND OPENTS_SHADER_HEADERS "${output}")
        endforeach()
    endforeach()

    add_custom_target(OpenTSShaders DEPENDS ${OPENTS_SHADER_HEADERS}
        SOURCES ${OPENTS_SHADER_SOURCES}
    )
    add_dependencies(OpenTS OpenTSShaders)

    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gputerrain.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gputerrain.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpupost.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpupost.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpusprite.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpusprite.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpulight.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpulight.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpucfx.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpucfx.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumesh.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumesh.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tibmodels.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tibmodels.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumuzzle.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumuzzle.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumovie.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpumovie.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpuspan.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpuspan.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpushell.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpushell.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpugrass.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpugrass.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/zoomdetail.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/zoomdetail.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/waterdisp.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/waterdisp.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpufps.cpp" APPEND PROPERTY
        INCLUDE_DIRECTORIES "${OPENTS_SHADER_OUT}")
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/gpufps.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
endif()

set(OPENTS_PRECOMPILED_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders/generated")
if(NOT OPENTS_GPU_SHADERS AND EXISTS "${OPENTS_PRECOMPILED_SHADER_DIR}/dxil/vs_glow.sc.bin.h")
    foreach(_opents_shader_tu
        "${CMAKE_CURRENT_SOURCE_DIR}/gputerrain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpupost.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpusprite.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpulight.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpucfx.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpumesh.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tibmodels.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpumuzzle.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpumovie.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpuspan.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpushell.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpugrass.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/zoomdetail.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/waterdisp.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gpufps.cpp"
    )
        set_property(SOURCE "${_opents_shader_tu}" APPEND PROPERTY
            INCLUDE_DIRECTORIES "${OPENTS_PRECOMPILED_SHADER_DIR}")
        set_property(SOURCE "${_opents_shader_tu}" APPEND PROPERTY
            COMPILE_DEFINITIONS "OPENTS_GPU_SHADERS_AVAILABLE=1")
    endforeach()
endif()

message(STATUS "${PROJECT_NAME}: Adding compilier definitions...")
target_compile_definitions(OpenTS PRIVATE
    WIN32
    _WINDOWS
    _MBCS
    NOMINMAX

    # Compiles Blowfish into the binary instead of reaching it through the COM object in
    # blowfish.dll. It decides the layout of BlowfishEngine, so every translation unit has
    # to agree on it and it belongs on the compile line rather than in a header.
    NO_BLOWFISH_DLL
)

#
# ---------------------------------------------------------
# Windows libraries and linker options
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Applying linker options...")

# Required libraries:
#  Comctl32.lib
#  DbgHelp.lib
#  Version.lib
#  Winmm.lib
#  ws2_32.lib (not wsock32: a wsock32.dll left in the game folder by old network patches would be loaded in its place)
#  + all Win32 libs
#

target_link_libraries(OpenTS PRIVATE
    VQALib

    bgfx
    bx
    bimg
    ${OPENTS_MODERNIZATION_LIB}
    updater_core
    lzo
    zstd
    miniupnpc
    monocypher
    secp256k1
    comctl32
    dbghelp
    iphlpapi
    psapi
    version
    winmm
    ws2_32
    kernel32 user32 gdi32 winspool comdlg32 advapi32 shell32
    ole32 oleaut32 uuid odbc32 odbccp32
)

if(MSVC)
    target_link_options(OpenTS PRIVATE
        /SUBSYSTEM:WINDOWS
        /DEBUG
        /MAP
        # Raises the user address space from 2GB to 4GB under 64-bit Windows. Pointers may
        # then have the high bit set, so anything holding one in a signed integer must only
        # round-trip the bits and never compare or scale them.
        /LARGEADDRESSAWARE
        # Declares the process per-monitor DPI aware, so a scaled desktop does not blur
        # the frame by stretching the whole window.
        "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/sun.manifest"
        /MANIFEST:EMBED
    )
endif()

# A movement zone is filled one call deeper for every run of cells, and a run can be a single
# cell, so the main stack holds a fill through every cell of the largest map.
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_link_options(OpenTS PRIVATE /STACK:33554432)
endif()

#
# ---------------------------------------------------------
# Visual Studio source groups
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Setting up Visual Studio filters...")

# Init Source Files (_*.cpp)
foreach(f ${OPENTS_SRC})
    if(f MATCHES "[/\\\\]_.*\\.cpp$")
        source_group("Source Files\\Init Source Files" FILES ${f})
    endif()
endforeach()

# Init Header Files (_*.h)
foreach(f ${OPENTS_SRC})
    if(f MATCHES "[/\\\\]_.*\\.h$")
        source_group("Header Files\\Init Header Files" FILES ${f})
    endif()
endforeach()

# Define Header Files (*.hh)
foreach(f ${OPENTS_SRC})
    if(f MATCHES "\\.hh$")
        source_group("Header Files\\Define Header Files" FILES ${f})
    endif()
endforeach()

# Resource Files
foreach(f ${OPENTS_SRC})
    if(f MATCHES "\\.(ico|cur|bmp|gif|jpe?g|rc)$")
        source_group("Resource Files" FILES ${f})
    endif()
endforeach()

# List of all interface filenames (headers + C stubs)
set(INTERFACE_FILES
    iblockci.h       iblockci_i.c
    iblowfish.h      iblowfish_i.c
    iflyctrl.h       iflyctrl_i.c
    ilinkstm.h
    iloco.h          iloco_i.c
    ilocos.h         ilocos_i.c
    ipiggy.h         ipiggy_i.c
    isun.h           isun_i.c
)

# Convert to full paths relative to source dir
set(FULL_INTERFACE_FILES "")
foreach(f IN LISTS INTERFACE_FILES)
    list(APPEND FULL_INTERFACE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/${f}")
endforeach()

# Add them to the "Interface Files" group and exclude *_i.c from build
foreach(f IN LISTS FULL_INTERFACE_FILES)

    # Put into VS filter
    source_group("Interface Files" FILES "${f}")

    # Exclude *_i.c from build, but DO NOT mark headers as header-only
    if(f MATCHES "_i\\.c$")
        set_source_files_properties("${f}" PROPERTIES HEADER_FILE_ONLY TRUE)
    endif()

endforeach()

# General source files
source_group("Source Files" REGULAR_EXPRESSION ".*\\.(c|cpp)$")
source_group("Header Files" REGULAR_EXPRESSION ".*\\.(h|hpp)$")

#
# ---------------------------------------------------------
# Populate the local run directory
# ---------------------------------------------------------
#
message(STATUS "${PROJECT_NAME}: Creating post-build commands...")
add_custom_command(TARGET OpenTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "${TS_RUN_DIR}"
)

add_custom_command(TARGET OpenTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:OpenTS>"
        "${TS_RUN_DIR}"
)

add_custom_command(TARGET OpenTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:TSDE-Updater>"
        "${TS_RUN_DIR}"
)

# Copy the linker-generated .pdb alongside the exe
add_custom_command(TARGET OpenTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_PDB_FILE:OpenTS>"
        "${TS_RUN_DIR}"
)

# Copy the linker-generated .map (sits next to the exe, no GenEx for it)
add_custom_command(TARGET OpenTS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE_DIR:OpenTS>/$<TARGET_FILE_BASE_NAME:OpenTS>.map"
        "${TS_RUN_DIR}"
)

#
# ---------------------------------------------------------
# Visual Studio startup project
# ---------------------------------------------------------
#
set_property(GLOBAL PROPERTY VS_STARTUP_PROJECT OpenTS)

# ---------------------------------------------------------
# Add the .natvis file for Visual Studio debugging
# ---------------------------------------------------------
set(NATVIS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/sun.natvis")
source_group("Natvis Files" FILES ${NATVIS_FILE})
target_sources(OpenTS PRIVATE ${NATVIS_FILE})
target_link_options(OpenTS PRIVATE "/NATVIS:${NATVIS_FILE}")
