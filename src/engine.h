#pragma once

#include "SDL_events.h"
#include "common.h"
#include "vk_core/vk_images.h"
#include "vk_core/vk_buffers.h"
#include "vk_core/vk_initializers.h"
#include "vk_core/vk_descriptors.h"
#include "vk_core/vk_pipelines.h"
#include "vk_core/vk_swapchain.h"

#include "camera.h"
#include "astronomy.h"
#include "engine_utils.h"
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_vulkan.h"
#include "vulkan/vulkan_core.h"

constexpr unsigned int FRAME_OVERLAP = 2;

struct FrameData {
    VkSemaphore _swapchain_semaphore;
    VkFence _render_fence;

    VkCommandPool _command_pool;
    VkCommandBuffer _main_command_buffer;

    DeletionQueue _deletion_queue;
    DescriptorAllocatorGrowable _frame_descriptors;

    VkDescriptorSet _camera_data_descriptors;

    AllocatedBuffer _camera_data_buffer;
};

class VulkanEngine {
public:
    bool _is_initialized = false;
    uint _frame_number = 0;
    bool stop_rendering = false;
    bool window_resize = false;
    bool snapshot_resize_draw = false;
    bool snapshot_done = false;

    void init();
    void cleanup();
    void draw();
    void run();

    Context _context;
    VulkanSwapchain _vk_swapchain;

    FrameData _frames[FRAME_OVERLAP];
    FrameData& get_current_frame() { return _frames[_frame_number % FRAME_OVERLAP]; }

    VkQueue _graphics_queue;
    uint32_t _graphics_queue_family;

    DeletionQueue _main_deletion_queue;

    ManagedImage _draw_image;
    ManagedImage _snapshot_image;

    DescriptorAllocator _global_descriptor_allocator;
    VkDescriptorSetLayout _draw_image_descriptor_layout;
    VkDescriptorSetLayout _snapshot_image_descriptor_layout;
    VkDescriptorSetLayout _camera_data_descriptor_layout;
    VkDescriptorSet _draw_image_descriptors;
    VkDescriptorSet _snapshot_image_descriptors;

    VkPipeline _preview_pipeline;
    VkPipelineLayout _preview_pipeline_layout;

    VkPipeline _snapshot_pipeline;
    VkPipelineLayout _snapshot_pipeline_layout;

    VkFence _imm_fence;
    VkCommandBuffer _imm_command_buffer;
    VkCommandPool _imm_command_pool;

    std::chrono::steady_clock::time_point _prev_time = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point _curr_time;
    int _frame_time = 0;
    float _margin_scale = 0.925; // for margin between snapshot image and window

    Camera _camera;
    Scene _scene;
private:
    void init_vulkan();
    void init_buffers();
    void init_commands();
    void init_sync_structures();
    void init_descriptors();
    void init_pipelines();
    void init_preview_pipeline();
    void init_snapshot_pipeline();
    void init_imgui();
    void init_scene();

    void prepare_shader_data();
    void process_input(bool& bQuit);
    void process_continuous_input(const Uint8* state);
    void process_resize();

    void dispatch_preview(VkCommandBuffer cmd);
    void dispatch_snapshot(VkCommandBuffer cmd);
    void draw_preview(VkCommandBuffer cmd, uint32_t swapchain_image_idx);
    void draw_snapshot(VkCommandBuffer cmd, uint32_t swapchain_image_idx);
    void draw_imgui(VkCommandBuffer cmd, VkImageView targetImageView);

    void immediate_submit(std::function<void(VkCommandBuffer cmd)>&& function);
};