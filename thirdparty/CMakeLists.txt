#
# ---------------------------------------------------------
# bgfx (rendering backend)
# ---------------------------------------------------------
#
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bgfx.cmake/CMakeLists.txt")
    message(FATAL_ERROR
        "thirdparty/bgfx.cmake is empty. Fetch the submodules with:\n"
        "  git submodule update --init --recursive")
endif()

# bgfx builds shader and texture tools by default; the engine ships neither.
set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_RENDERER_WEBGPU OFF CACHE BOOL "" FORCE)

# The engine links the static CRT, so its dependencies must agree.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(bgfx.cmake)

# These libraries support the disabled texture tools and are not linked into OpenTS.
set_target_properties(bimg_decode bimg_encode PROPERTIES EXCLUDE_FROM_ALL TRUE)

# bgfx's Direct3D 12 renderer builds every back-buffer pipeline for R8G8B8A8 and leaves the format out of
# the pipeline hash, so an HDR10 (R10G10B10A2) back buffer would be drawn with mismatched pipelines. The
# submodule stays untouched: a patched copy of that one source is written here and built in its place. With
# an 8-bit back buffer the pipelines and their hashes are exactly as before.
set(OPENTS_BGFX_D3D12 "${CMAKE_CURRENT_SOURCE_DIR}/bgfx.cmake/bgfx/src/renderer_d3d12.cpp")
set(OPENTS_BGFX_D3D12_PATCHED "${CMAKE_CURRENT_BINARY_DIR}/bgfx-patched/renderer_d3d12.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${OPENTS_BGFX_D3D12}")
file(READ "${OPENTS_BGFX_D3D12}" _d3d12)
function(opents_patch_d3d12 _name _old _new)
    string(FIND "${_d3d12}" "${_old}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "bgfx renderer_d3d12.cpp changed; the HDR10 back-buffer patch (${_name}) no longer applies.")
    endif()
    string(REPLACE "${_old}" "${_new}" _patched "${_d3d12}")
    set(_d3d12 "${_patched}" PARENT_SCOPE)
endfunction()
set(_hdr_format "(m_scd.format == DXGI_FORMAT_R10G10B10A2_UNORM || m_scd.format == DXGI_FORMAT_R16G16B16A16_FLOAT)")
opents_patch_d3d12(rtv
    "\t\t\t\tdesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;\n\t\t\t\tdesc.DSVFormat     = DXGI_FORMAT_D24_UNORM_S8_UINT;"
    "\t\t\t\tdesc.RTVFormats[0] = ${_hdr_format} ? m_scd.format : DXGI_FORMAT_R8G8B8A8_UNORM;\n\t\t\t\tdesc.DSVFormat     = DXGI_FORMAT_D24_UNORM_S8_UINT;")
opents_patch_d3d12(hash
    "\t\t\tmurmur.add(m_fbh.idx);\n"
    "\t\t\tmurmur.add(m_fbh.idx);\n\t\t\tif (!isValid(m_fbh) && ${_hdr_format}) { murmur.add(uint32_t(m_scd.format) ); }\n")
opents_patch_d3d12(reset
    "\t\t\t\tm_scd.format = s_textureFormat[_resolution.formatColor].m_fmt;\n\n\t\t\t\tpreReset();"
    "\t\t\t\tm_scd.format = s_textureFormat[_resolution.formatColor].m_fmt;\n\t\t\t\tm_lastPso = NULL;\n\n\t\t\t\tpreReset();")
# Rewritten only when the text differs, so a reconfigure does not rebuild bgfx.
file(WRITE "${OPENTS_BGFX_D3D12_PATCHED}.tmp" "${_d3d12}")
configure_file("${OPENTS_BGFX_D3D12_PATCHED}.tmp" "${OPENTS_BGFX_D3D12_PATCHED}" COPYONLY)
get_target_property(_bgfx_sources bgfx SOURCES)
list(FIND _bgfx_sources "${OPENTS_BGFX_D3D12}" _d3d12_at)
if(_d3d12_at EQUAL -1)
    message(FATAL_ERROR "bgfx target has no ${OPENTS_BGFX_D3D12}; the HDR10 back-buffer patch cannot be applied.")
endif()
list(REMOVE_AT _bgfx_sources ${_d3d12_at})
list(APPEND _bgfx_sources "${OPENTS_BGFX_D3D12_PATCHED}")
set_target_properties(bgfx PROPERTIES SOURCES "${_bgfx_sources}")
target_include_directories(bgfx PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/bgfx.cmake/bgfx/src")

if(OPENTS_EXPERIMENTAL_CLANG_CL AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    # bx treats Clang with the MSVC CRT like a non-x86 compiler and erases
    # __stdcall. Restore it before Windows declarations are parsed.
    foreach(target bx bimg bgfx)
        target_compile_options(${target} PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:/FI${PROJECT_SOURCE_DIR}/thirdparty/bx-clang-compat.h>"
        )
    endforeach()

    # The ASTC encoder selects a 64-bit popcount intrinsic when SSE4.2 is enabled,
    # but that intrinsic is unavailable for the Win32 target. Its SSE2 path is portable.
    target_compile_definitions(bimg PRIVATE ASTCENC_POPCNT=0 ASTCENC_SSE=20)
endif()

#
# ---------------------------------------------------------
# LZO (LZO1X compression for saves, maps, and network blocks)
# ---------------------------------------------------------
#
# A vendored copy rather than a submodule; docs/BUILDING.md records why. It holds the three
# LZO1X-1 sources the engine calls and every header they reach.
#
# The library is built here rather than through its own CMakeLists.txt, which asks for
# compatibility with CMake 3.0 and is refused outright by CMake 4, and which also builds
# the test drivers and install rules that the engine does not ship.
file(GLOB LZO_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lzo/src/*.c")
add_library(lzo STATIC ${LZO_SOURCES})

# LZO reads a generated config.h only when LZO_HAVE_CONFIG_H is defined, and probes the
# target with its own preprocessor tests otherwise. Leaving it undefined keeps the
# vendored tree free of a configure step.
target_include_directories(lzo
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lzo/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/lzo/src"
)
