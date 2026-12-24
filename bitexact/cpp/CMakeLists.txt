cmake_minimum_required(VERSION 3.16)
project(isp_bitexact_cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Pipeline library: everything except main(), so tests or other tools can reuse it.
add_library(isp_core
    src/config.cpp
    src/raw_io.cpp
    src/pipeline.cpp
    src/blocks/black_level_correction.cpp
    src/blocks/defect_pixel_correction.cpp
    src/blocks/bayer_denoise.cpp
    src/blocks/lens_shading_correction.cpp
    src/blocks/white_balance.cpp
    src/blocks/demosaic.cpp
    src/blocks/color_correction.cpp
    src/blocks/gamma.cpp
    src/blocks/color_space_conversion.cpp
    src/blocks/sharpening.cpp
    src/blocks/chroma_subsampling.cpp
)
target_include_directories(isp_core PUBLIC include)

add_executable(isp_sim src/main.cpp)
target_link_libraries(isp_sim PRIVATE isp_core)

if(MSVC)
    target_compile_options(isp_core PRIVATE /W4 /permissive-)
    target_compile_options(isp_sim PRIVATE /W4 /permissive-)
else()
    target_compile_options(isp_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(isp_sim PRIVATE -Wall -Wextra -Wpedantic)
endif()
