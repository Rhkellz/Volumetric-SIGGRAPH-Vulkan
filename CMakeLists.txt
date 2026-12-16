cmake_minimum_required(VERSION 3.12)
project("Volumetric")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)

# =========================================================
# OUTPUT DIR (set BEFORE add_subdirectory so targets inherit it)
# =========================================================
set(OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${OUTPUT_DIR}")

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} INTDIR)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${INTDIR} "${OUTPUT_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${INTDIR} "${OUTPUT_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${INTDIR} "${OUTPUT_DIR}")
endforeach()

# =========================================================
# SUBDIRECTORIES
# =========================================================
add_subdirectory(third_party)
add_subdirectory(src)

# =========================================================
# SHADERS
# =========================================================
find_program(GLSL_VALIDATOR glslangValidator
    HINTS
    "$ENV{VULKAN_SDK}/Bin/"
    "$ENV{VULKAN_SDK}/Bin32/"
)

set(SHADER_DIR "${OUTPUT_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_DIR}")

file(GLOB GLSL_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.vert"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.frag"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.comp"
)

file(GLOB GLSL_INCLUDES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.glsl"
)

set(SPIRV_OUTPUTS)

foreach(GLSL ${GLSL_FILES})
    get_filename_component(FILE_NAME ${GLSL} NAME)
    set(SPIRV_FILE "${SHADER_DIR}/${FILE_NAME}.spv")

    add_custom_command(
        OUTPUT "${SPIRV_FILE}"
        COMMAND "${GLSL_VALIDATOR}" -V --target-env vulkan1.3 "${GLSL}" -o "${SPIRV_FILE}"
        DEPENDS "${GLSL}" ${GLSL_INCLUDES}
        COMMENT "Compiling shader ${FILE_NAME}"
    )

    list(APPEND SPIRV_OUTPUTS "${SPIRV_FILE}")
endforeach()

add_custom_target(Shaders ALL
    DEPENDS ${SPIRV_OUTPUTS}
)