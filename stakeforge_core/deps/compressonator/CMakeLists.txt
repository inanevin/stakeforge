add_library(sfg_compressonator STATIC
    cmp_core/shaders/bc6_encode_kernel.cpp
    cmp_core/shaders/bc7_encode_kernel.cpp
)
target_include_directories(sfg_compressonator PUBLIC cmp_core/source PRIVATE cmp_core/shaders)
target_compile_definitions(sfg_compressonator PRIVATE NDEBUG)
if(MSVC)
    string(REGEX REPLACE "/RTC[^ ]*" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    target_compile_options(sfg_compressonator PRIVATE /O2 /Ob2)
else()
    target_compile_options(sfg_compressonator PRIVATE -O3)
endif()
set_target_properties(sfg_compressonator PROPERTIES MSVC_RUNTIME_CHECKS "" FOLDER "stakeforge/dependencies")

