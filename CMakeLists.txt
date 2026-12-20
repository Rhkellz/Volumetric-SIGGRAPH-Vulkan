cmake_minimum_required(VERSION 3.21)
project("Volumetric")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_FIND_FRAMEWORK LAST)

find_package(Vulkan REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(vk-bootstrap CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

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
add_subdirectory(src)

# =========================================================
# SHADERS (SLANG)
# =========================================================
find_program(SLANG_COMPILER slangc
    HINTS
    "$ENV{VULKAN_SDK}/Bin/"
    "$ENV{VULKAN_SDK}/Bin32/"
    "$ENV{VULKAN_SDK}/bin/"
    "$ENV{VULKAN_SDK}/bin32/"
    REQUIRED
)

set(SHADER_DIR "${OUTPUT_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_DIR}")

set(SLANG_MODULE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders/modules")

file(GLOB SLANG_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.slang"
)

file(GLOB SLANG_MODULES CONFIGURE_DEPENDS
    "${SLANG_MODULE_DIR}/*.slang"
)

set(SPIRV_OUTPUTS)

foreach(SLANG ${SLANG_FILES})
    get_filename_component(FILE_NAME ${SLANG} NAME)
    set(SPIRV_FILE "${SHADER_DIR}/${FILE_NAME}.spv")

    add_custom_command(
        OUTPUT "${SPIRV_FILE}"
        COMMAND "${SLANG_COMPILER}"
            "${SLANG}"
            -target spirv
            -profile spirv_1_6
            -I "${SLANG_MODULE_DIR}"
            -o "${SPIRV_FILE}"
        DEPENDS "${SLANG}" ${SLANG_MODULES}
        COMMENT "Compiling Slang shader ${FILE_NAME}"
    )

    list(APPEND SPIRV_OUTPUTS "${SPIRV_FILE}")
endforeach()

add_custom_target(Shaders ALL
    DEPENDS ${SPIRV_OUTPUTS}
)