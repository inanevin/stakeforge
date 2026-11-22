set(SFG_FIDELITYFX_ROOT "${CMAKE_SOURCE_DIR}/../fidelityfx-sdk-v1.1.4" CACHE PATH "FidelityFX SDK 1.1.4 directory")

function(sfg_add_fidelityfx)
    if(NOT EXISTS "${SFG_FIDELITYFX_ROOT}/sdk/include/FidelityFX/host/ffx_brixelizergi.h")
        message(FATAL_ERROR "Brixelizer GI requires FidelityFX SDK 1.1.4. Set SFG_FIDELITYFX_ROOT to the SDK directory.")
    endif()

    set(_TOOLCHAIN_ ON)
    set(CMAKE_GENERATOR_PLATFORM x64)
    set(FFX_API_BACKEND DX12_X64)
    set(FFX_API_DX12 ON)
    set(FFX_ALL OFF)
    set(FFX_BRIXELIZER ON)
    set(FFX_BRIXELIZER_GI ON)
    set(FFX_BUILD_AS_DLL OFF)
    set(FFX_AUTO_COMPILE_SHADERS ON)
    add_subdirectory("${SFG_FIDELITYFX_ROOT}/sdk" "${CMAKE_BINARY_DIR}/fidelityfx" EXCLUDE_FROM_ALL)

    foreach(ffx_target ffx_brixelizer_x64 ffx_brixelizergi_x64 ffx_backend_dx12_x64)
        set_target_properties(${ffx_target} PROPERTIES
            ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fidelityfx/lib/$<CONFIG>"
            ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/fidelityfx/lib/Debug"
            ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/fidelityfx/lib/Release"
            FOLDER "stakeforge/dependencies/FidelityFX")
        target_compile_options(${ffx_target} PRIVATE /WX-)
    endforeach()
endfunction()

if(WIN32)
    sfg_add_fidelityfx()
    add_library(sfg_fidelityfx_noise STATIC "${SFG_FIDELITYFX_ROOT}/samples/thirdparty/samplercpp/samplerBlueNoiseErrorDistribution_128x128_OptimizedFor_2d2d2d2d_1spp.cpp")
    set_target_properties(sfg_fidelityfx_noise PROPERTIES FOLDER "stakeforge/dependencies/FidelityFX")
    target_link_libraries(${SFG_CORE_TARGET} PRIVATE ffx_brixelizergi_x64 ffx_backend_dx12_x64 sfg_fidelityfx_noise)
endif()
