add_executable(Volumetric
    main.cpp
    engine.cpp
    engine.h
    common.h
    vk_core/vk_initializers.cpp
    vk_core/vk_initializers.h
    vk_core/vk_images.h
    vk_core/vk_images.cpp
    vk_core/vk_descriptors.h
    vk_core/vk_descriptors.cpp
    vk_core/vk_pipelines.h
    vk_core/vk_pipelines.cpp
    vk_core/vk_buffers.h
    vk_core/vk_buffers.cpp
    vk_core/vk_swapchain.h
    vk_core/vk_swapchain.cpp
    camera.h
    camera.cpp
    astronomy.h
    astronomy.cpp
    engine_utils.h
    engine_utils.cpp
)

set_property(TARGET Volumetric PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:Volumetric>")

target_include_directories(Volumetric PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Volumetric PRIVATE
    Vulkan::Vulkan
    SDL3::SDL3
    glm::glm
    fmt::fmt
    vk-bootstrap::vk-bootstrap
    GPUOpen::VulkanMemoryAllocator
    imgui::imgui
)
target_compile_definitions(Volumetric PRIVATE GLM_FORCE_DEPTH_ZERO_TO_ONE)

add_dependencies(Volumetric Shaders)

if(EXISTS "${CMAKE_SOURCE_DIR}/assets")
    add_custom_command(TARGET Volumetric POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:Volumetric>/assets"
    )
endif()