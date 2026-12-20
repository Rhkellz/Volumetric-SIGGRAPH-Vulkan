#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include "VkBootstrap.h"
#include <iostream>
#include "astronomy.h"
#include "common.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_vulkan.h"
#include "vk_core/vk_images.h"
#include "vulkan/vulkan_core.h"
#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"

#include "engine.h"

const int kSunLocalYear = 2026;
const int kSunLocalMonth = 8;
const int kSunLocalDay = 21;
const int kSunLocalHour = 6;
const int kSunLocalMinute = 20;
const double kSunLocalSecond = 0.0;

constexpr bool bUseValidationLayers = true;

void VulkanEngine::init() {
    init_vulkan();
    _vk_swapchain.init_swapchain(_context);
    init_scene();
    init_buffers();
    init_commands();
    init_sync_structures();
    init_descriptors();
    init_pipelines();
    init_imgui();

    _is_initialized = true;
}

void VulkanEngine::init_vulkan() {
    Context context{};

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        throw std::runtime_error("Failed to initialize SDL");
    }

    SDL_WindowFlags window_flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;

    context.window_extent = { 1700, 900 };

    context.window = SDL_CreateWindow(
        "Volumetric",
        context.window_extent.width,
        context.window_extent.height,
        window_flags
    );

    if (!context.window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        throw std::runtime_error("Failed to create SDL window");
    }

    _prev_time = std::chrono::steady_clock::now();

    vkb::InstanceBuilder builder;

    auto inst_ret = builder.set_app_name("SIGGRAPH-Volume")
        .request_validation_layers(bUseValidationLayers)
        .use_default_debug_messenger()
        .require_api_version(1, 3, 0)
        .build();

    vkb::Instance vkb_inst = inst_ret.value();

    context.instance = vkb_inst.instance;
    context.debug_messenger = vkb_inst.debug_messenger;
    context.immediate_submit = [this](const std::function<void(VkCommandBuffer)>& func) {
        auto mutable_func = func;
        this->immediate_submit(std::move(mutable_func));
        };

    if (!SDL_Vulkan_CreateSurface(context.window, context.instance, nullptr, &context.surface)) {
        std::cerr << "SDL_Vulkan_CreateSurface failed: " << SDL_GetError() << "\n";
        throw std::runtime_error("Failed to create Vulkan surface");
    }

    // Vulkan 1.3 features
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = true;
    features13.synchronization2 = true;

    // Vulkan 1.2 features
    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.bufferDeviceAddress = true;
    features12.descriptorIndexing = true;

    vkb::PhysicalDeviceSelector selector{ vkb_inst };
    auto devices_ret = selector
        .set_minimum_version(1, 3)
        .set_required_features_13(features13)
        .set_required_features_12(features12)
        .set_surface(context.surface)
        .select_devices();

    if (!devices_ret) {
        std::cerr << "select_devices failed: " << devices_ret.error().message() << "\n";
        for (const std::string& reason : devices_ret.detailed_failure_reasons()) {
            std::cerr << "  - " << reason << "\n";
        }
        throw std::runtime_error("Failed to select physical device");
    }

    auto devices = devices_ret.value();

    vkb::PhysicalDevice physical_device = devices.front();
    for (const auto& dev : devices) {
        if (!dev.is_extension_present("VK_KHR_portability_subset")) {
            physical_device = dev;
            break;
        }
    }

    vkb::DeviceBuilder device_builder{ physical_device };
    vkb::Device vkbDevice = device_builder.build().value();

    context.device = vkbDevice.device;
    context.chosen_GPU = physical_device.physical_device;

    _context = context;

    _graphics_queue = vkbDevice.get_queue(vkb::QueueType::graphics).value();
    _graphics_queue_family = vkbDevice.get_queue_index(vkb::QueueType::graphics).value();

    VmaAllocatorCreateInfo allocatorInfo = {};
    allocatorInfo.physicalDevice = _context.chosen_GPU;
    allocatorInfo.device = _context.device;
    allocatorInfo.instance = _context.instance;
    allocatorInfo.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    vmaCreateAllocator(&allocatorInfo, &_context.allocator);
}

void VulkanEngine::init_scene() {
    _camera = Camera(glm::vec3(0.0, 0.0, 0.0), -1.5, 0.2, glm::vec3(0.0, 1.0, 0.0), 90.0);
    _scene.snapshot_mode = false;

    _scene.lmb_held = false;

    _scene.date.local_year = 2026;
    _scene.date.local_month = 8;
    _scene.date.local_day = 21;
    _scene.date.local_hour = 6;
    _scene.date.local_minute = 20;
    _scene.date.local_second = 0.0;

    _scene.snapshot_dim[0] = 1000;
    _scene.snapshot_dim[1] = 1000;
    _scene.curr_sample = 0;
    _scene.sample_amt = 100;
}

void VulkanEngine::init_buffers() {
    int drawable_width;
    int drawable_height;
    SDL_GetWindowSizeInPixels(_context.window, &drawable_width, &drawable_height);

    _draw_image.init(_context);
    _draw_image.create_image(VK_FORMAT_R16G16B16A16_SFLOAT, static_cast<uint32_t>(drawable_width), static_cast<uint32_t>(drawable_height));

    _snapshot_image.init(_context);
    _snapshot_image.create_image(VK_FORMAT_R32G32B32A32_SFLOAT, _scene.snapshot_dim[0], _scene.snapshot_dim[1]);

    _main_deletion_queue.push_function([=, this]() {
        _draw_image.destroy_image();
        _snapshot_image.destroy_image();
        });
    
    for (int i = 0; i < FRAME_OVERLAP; i++) {
        VkBufferUsageFlags cam_buf_flags{};
        cam_buf_flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        _frames[i]._camera_data_buffer = vkutil::create_buffer(_context, sizeof(CameraData), cam_buf_flags, VMA_MEMORY_USAGE_CPU_TO_GPU);

        _main_deletion_queue.push_function([=, this]() {
        vkutil::destroy_buffer(_context, _frames[i]._camera_data_buffer);
        });
    }
}

void VulkanEngine::init_commands() {
    VkCommandPoolCreateInfo command_pool_info = vkinit::command_pool_create_info(
        _graphics_queue_family,
        VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT
    );

    for (int i = 0; i < FRAME_OVERLAP; i++) {
        VK_CHECK(vkCreateCommandPool(_context.device, &command_pool_info, nullptr, &_frames[i]._command_pool));

        _main_deletion_queue.push_function([=, this]() {
            vkDestroyCommandPool(_context.device, _frames[i]._command_pool, nullptr);
            });

        VkCommandBufferAllocateInfo cmd_alloc_info = vkinit::command_buffer_allocate_info(_frames[i]._command_pool, 1);
        VK_CHECK(vkAllocateCommandBuffers(_context.device, &cmd_alloc_info, &_frames[i]._main_command_buffer));
    }

    VK_CHECK(vkCreateCommandPool(_context.device, &command_pool_info, nullptr, &_imm_command_pool));

    VkCommandBufferAllocateInfo cmd_alloc_info = vkinit::command_buffer_allocate_info(_imm_command_pool, 1);
    VK_CHECK(vkAllocateCommandBuffers(_context.device, &cmd_alloc_info, &_imm_command_buffer));

    _main_deletion_queue.push_function([=, this]() {
        vkDestroyCommandPool(_context.device, _imm_command_pool, nullptr);
        });
}

void VulkanEngine::init_sync_structures() {
    VkFenceCreateInfo fence_create_info = vkinit::fence_create_info(VK_FENCE_CREATE_SIGNALED_BIT);
    VkSemaphoreCreateInfo semaphore_create_info = vkinit::semaphore_create_info();

    _vk_swapchain.init_present_semaphores(semaphore_create_info);

    for (int i = 0; i < FRAME_OVERLAP; i++) {
        VK_CHECK(vkCreateFence(_context.device, &fence_create_info, nullptr, &_frames[i]._render_fence));
        VK_CHECK(vkCreateSemaphore(_context.device, &semaphore_create_info, nullptr, &_frames[i]._swapchain_semaphore));

        _main_deletion_queue.push_function([=, this]() {
            vkDestroyFence(_context.device, _frames[i]._render_fence, nullptr);
            vkDestroySemaphore(_context.device, _frames[i]._swapchain_semaphore, nullptr);
            });
    }

    VK_CHECK(vkCreateFence(_context.device, &fence_create_info, nullptr, &_imm_fence));
    _main_deletion_queue.push_function([=, this]() {
        vkDestroyFence(_context.device, _imm_fence, nullptr);
        _vk_swapchain.destroy_present_semaphores();
        });
}

void VulkanEngine::init_descriptors() {
    // Global pool for persistent descriptors
    std::vector<DescriptorAllocator::PoolSizeRatio> sizes = {
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}
    };
    _global_descriptor_allocator.init_pool(_context.device, 10, sizes);

    {
        DescriptorLayoutBuilder builder;
        builder.add_binding(0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
        _draw_image_descriptor_layout = builder.build(_context.device, VK_SHADER_STAGE_COMPUTE_BIT);
    }

    {
        DescriptorLayoutBuilder builder;
        builder.add_binding(0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
        _snapshot_image_descriptor_layout = builder.build(_context.device, VK_SHADER_STAGE_COMPUTE_BIT);
    }

    {
        DescriptorLayoutBuilder builder;
        builder.add_binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
        _camera_data_descriptor_layout = builder.build(_context.device, VK_SHADER_STAGE_COMPUTE_BIT);
    }

    // draw and snapshot image descriptor setup
    _draw_image_descriptors = _global_descriptor_allocator.allocate(_context.device, _draw_image_descriptor_layout);

    VkDescriptorImageInfo draw_img_info{};
    draw_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    draw_img_info.imageView = _draw_image.allocated_image.imageView;

    VkWriteDescriptorSet draw_image_write{};
    draw_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    draw_image_write.dstBinding = 0;
    draw_image_write.dstSet = _draw_image_descriptors;
    draw_image_write.descriptorCount = 1;
    draw_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    draw_image_write.pImageInfo = &draw_img_info;

    vkUpdateDescriptorSets(_context.device, 1, &draw_image_write, 0, nullptr);

    _snapshot_image_descriptors = _global_descriptor_allocator.allocate(_context.device, _snapshot_image_descriptor_layout);

    VkDescriptorImageInfo snapshot_img_info{};
    snapshot_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    snapshot_img_info.imageView = _snapshot_image.allocated_image.imageView;

    VkWriteDescriptorSet snapshot_image_write{};
    snapshot_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    snapshot_image_write.dstBinding = 0;
    snapshot_image_write.dstSet = _snapshot_image_descriptors;
    snapshot_image_write.descriptorCount = 1;
    snapshot_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    snapshot_image_write.pImageInfo = &snapshot_img_info;

    vkUpdateDescriptorSets(_context.device, 1, &snapshot_image_write, 0, nullptr);

    _main_deletion_queue.push_function([&]() {
        _global_descriptor_allocator.destroy_pool(_context.device);
        vkDestroyDescriptorSetLayout(_context.device, _draw_image_descriptor_layout, nullptr);
        vkDestroyDescriptorSetLayout(_context.device, _snapshot_image_descriptor_layout, nullptr);
        vkDestroyDescriptorSetLayout(_context.device, _camera_data_descriptor_layout, nullptr);
        });

    // Per-frame growable descriptor pools
    for (int i = 0; i < FRAME_OVERLAP; i++) {
        std::vector<DescriptorAllocatorGrowable::PoolSizeRatio> frame_sizes = {
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3 },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 },
        };

        _frames[i]._frame_descriptors = DescriptorAllocatorGrowable{};
        _frames[i]._frame_descriptors.init(_context.device, 100, frame_sizes);

        _frames[i]._camera_data_descriptors = _global_descriptor_allocator.allocate(_context.device, _camera_data_descriptor_layout);

        VkDescriptorBufferInfo cam_buf_info{};
        cam_buf_info.buffer = _frames[i]._camera_data_buffer.buffer;
        cam_buf_info.offset = 0;
        cam_buf_info.range = VK_WHOLE_SIZE;

        VkWriteDescriptorSet camera_data_write{};
        camera_data_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        camera_data_write.dstBinding = 0;
        camera_data_write.dstSet = _frames[i]._camera_data_descriptors;
        camera_data_write.descriptorCount = 1;
        camera_data_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        camera_data_write.pBufferInfo = &cam_buf_info;

        vkUpdateDescriptorSets(_context.device, 1, &camera_data_write, 0, nullptr);

        _main_deletion_queue.push_function([&, i]() {
            _frames[i]._frame_descriptors.destroy_pools(_context.device);
            });
    }
}

void VulkanEngine::init_pipelines() {
    init_preview_pipeline();
    init_snapshot_pipeline();
}

void VulkanEngine::init_preview_pipeline() {
    VkDescriptorSetLayout layouts[] = {_draw_image_descriptor_layout, _camera_data_descriptor_layout};
    VkPipelineLayoutCreateInfo compute_layout{};
    compute_layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    compute_layout.pSetLayouts = layouts;
    compute_layout.setLayoutCount = 2;

    VkPushConstantRange push_constant{};
    push_constant.offset = 0;
    push_constant.size = sizeof(PreviewPushConstants);
    push_constant.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    compute_layout.pPushConstantRanges = &push_constant;
    compute_layout.pushConstantRangeCount = 1;

    VK_CHECK(vkCreatePipelineLayout(_context.device, &compute_layout, nullptr, &_preview_pipeline_layout));

    VkShaderModule compute_shader;
    if (!vkutil::load_shader_module("shaders/preview.slang.spv", _context.device, &compute_shader)) {
        throw std::runtime_error("Failed to load compute shader: shaders/preview.slagng.spv");
    }

    VkPipelineShaderStageCreateInfo stage_info = vkinit::pipeline_shader_stage_create_info(
        VK_SHADER_STAGE_COMPUTE_BIT,
        compute_shader
    );

    VkComputePipelineCreateInfo preview_pipeline_info{};
    preview_pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    preview_pipeline_info.layout = _preview_pipeline_layout;
    preview_pipeline_info.stage = stage_info;

    VK_CHECK(vkCreateComputePipelines(_context.device, VK_NULL_HANDLE, 1, &preview_pipeline_info, nullptr, &_preview_pipeline));

    vkDestroyShaderModule(_context.device, compute_shader, nullptr);

    _main_deletion_queue.push_function([&]() {
        vkDestroyPipelineLayout(_context.device, _preview_pipeline_layout, nullptr);
        vkDestroyPipeline(_context.device, _preview_pipeline, nullptr);
        });
}

void VulkanEngine::init_snapshot_pipeline() {
    VkDescriptorSetLayout layouts[] = {_snapshot_image_descriptor_layout, _draw_image_descriptor_layout, _camera_data_descriptor_layout};
    VkPipelineLayoutCreateInfo compute_layout{};
    compute_layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    compute_layout.pSetLayouts = layouts;
    compute_layout.setLayoutCount = 3;

    VkPushConstantRange push_constant{};
    push_constant.offset = 0;
    push_constant.size = sizeof(SnapshotPushConstants);
    push_constant.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    compute_layout.pPushConstantRanges = &push_constant;
    compute_layout.pushConstantRangeCount = 1;

    VK_CHECK(vkCreatePipelineLayout(_context.device, &compute_layout, nullptr, &_snapshot_pipeline_layout));

    VkShaderModule compute_shader;
    if (!vkutil::load_shader_module("shaders/snapshot.slang.spv", _context.device, &compute_shader)) {
        throw std::runtime_error("Failed to load shader: shaders/snapshot.slang.spv");
    }

    VkPipelineShaderStageCreateInfo stage_info = vkinit::pipeline_shader_stage_create_info(
        VK_SHADER_STAGE_COMPUTE_BIT,
        compute_shader
    );

    VkComputePipelineCreateInfo snapshot_pipeline_info{};
    snapshot_pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    snapshot_pipeline_info.layout = _snapshot_pipeline_layout;
    snapshot_pipeline_info.stage = stage_info;

    VK_CHECK(vkCreateComputePipelines(_context.device, VK_NULL_HANDLE, 1, &snapshot_pipeline_info, nullptr, &_snapshot_pipeline));

    vkDestroyShaderModule(_context.device, compute_shader, nullptr);

    _main_deletion_queue.push_function([&]() {
        vkDestroyPipelineLayout(_context.device, _snapshot_pipeline_layout, nullptr);
        vkDestroyPipeline(_context.device, _snapshot_pipeline, nullptr);
        });
}

void VulkanEngine::init_imgui() {
    VkDescriptorPoolSize pool_sizes[] = {
        { VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
    };

    VkDescriptorPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 1000;
    pool_info.poolSizeCount = (uint32_t)std::size(pool_sizes);
    pool_info.pPoolSizes = pool_sizes;

    VkDescriptorPool imguiPool;
    VK_CHECK(vkCreateDescriptorPool(_context.device, &pool_info, nullptr, &imguiPool));

    ImGui::CreateContext();
    ImGui_ImplSDL3_InitForVulkan(_context.window);

    ImGui_ImplVulkan_InitInfo init_info = {};
    init_info.ApiVersion = VK_API_VERSION_1_3;
    init_info.Instance = _context.instance;
    init_info.PhysicalDevice = _context.chosen_GPU;
    init_info.Device = _context.device;
    init_info.Queue = _graphics_queue;
    init_info.DescriptorPool = imguiPool;
    init_info.MinImageCount = 3;
    init_info.ImageCount = 3;
    init_info.UseDynamicRendering = true;

    init_info.PipelineInfoMain.PipelineRenderingCreateInfo = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &_vk_swapchain._swapchain_image_format;
    init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

    ImGui_ImplVulkan_Init(&init_info);

    _main_deletion_queue.push_function([=, this]() {
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        vkDestroyDescriptorPool(_context.device, imguiPool, nullptr);
        });
}

void VulkanEngine::process_continuous_input(const bool* state) {
    if (state[SDL_SCANCODE_W]) _camera.move_forward();
    if (state[SDL_SCANCODE_S]) _camera.move_backward();
    if (state[SDL_SCANCODE_D]) _camera.move_right();
    if (state[SDL_SCANCODE_A]) _camera.move_left();
    if (state[SDL_SCANCODE_SPACE]) _camera.move_up();
    if (state[SDL_SCANCODE_LSHIFT]) _camera.move_down();
    if (state[SDL_SCANCODE_Q]) _camera.rotate_left();
    if (state[SDL_SCANCODE_E]) _camera.rotate_right();
}

void VulkanEngine::process_input(bool& bQuit) {
    SDL_Event e;

    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT)
            bQuit = true;

        if (e.type == SDL_EVENT_WINDOW_MINIMIZED) {
            stop_rendering = true;
        }
        if (e.type == SDL_EVENT_WINDOW_RESTORED) {
            stop_rendering = false;
        }
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            window_resize = true;
        }

        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            _scene.lmb_held = true;
            float lx, ly;
            SDL_GetMouseState(&lx, &ly);

            _camera.last_mouse_x = lx;
            _camera.last_mouse_y = ly;
        }

        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
            _scene.lmb_held = false;
        }

        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.key == SDLK_C) {
            _scene.snapshot_mode = true;
            snapshot_resize_draw = true;
            std::cout << "snapshot mode" << std::endl;
        }

        ImGui_ImplSDL3_ProcessEvent(&e);
    }

    ImGuiIO& io = ImGui::GetIO();

    if (!io.WantCaptureMouse && !_scene.snapshot_mode) {
        const bool* state = SDL_GetKeyboardState(nullptr);
        process_continuous_input(state);

        if (_scene.lmb_held) {
            float mouse_x, mouse_y;
            SDL_GetMouseState(&mouse_x, &mouse_y);
            _camera.cam_update(mouse_x, mouse_y);
        }
    }
}

void VulkanEngine::run() {
    bool bQuit = false;

    while (!bQuit) {
        process_input(bQuit);

        if (stop_rendering) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        if (ImGui::Begin("Settings & Stats")) {
            ImGui::Text("Frame Time: %d ms", _frame_time);

            if (ImGui::DragFloat("FOV", &_camera._FOV)) {
                if (_camera._FOV >= 180.0) _camera._FOV = 179.99;
                if (_camera._FOV <= 0.0) _camera._FOV = 0.01;
            }

            if (ImGui::DragFloat("Move Speed", &_camera.move_speed, 0.01)) {
                if (_camera.move_speed <= 0.0) _camera.move_speed = 0.001;
            }

            ImGui::SeparatorText("Preview Settings");
            ImGui::SeparatorText("Snapshot Settings");
            ImGui::BeginDisabled(_scene.snapshot_mode);
            ImGui::SetNextItemWidth(50.0);
            if (ImGui::DragInt("Samples", &_scene.sample_amt)) {
                if (_scene.sample_amt < 1) _scene.sample_amt = 1;
            }

            if (ImGui::Button("Take Snapshot")) {
                _scene.snapshot_mode = true;
                snapshot_resize_draw = true;
            }

            ImGui::SetNextItemWidth(100.0);
            if (ImGui::InputScalarN("Snapshot Dimensions", ImGuiDataType_U32, _scene.snapshot_dim, 2)) {
                if (_scene.snapshot_dim[0] <= 0 && _scene.snapshot_dim[1] <= 0) {
                    _scene.snapshot_dim[0] = 1;
                    _scene.snapshot_dim[1] = 1;
                }
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
        ImGui::Render();
        draw();
    }
}

void VulkanEngine::process_resize() {
    if (window_resize) {
        _vk_swapchain.resize_swapchain();
        int drawable_width;
        int drawable_height;
        SDL_GetWindowSizeInPixels(_context.window, &drawable_width, &drawable_height);

        _draw_image.resize_image(static_cast<uint32_t>(drawable_width), static_cast<uint32_t>(drawable_height));

        VkDescriptorImageInfo draw_img_info{};
        draw_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        draw_img_info.imageView = _draw_image.allocated_image.imageView;

        VkWriteDescriptorSet draw_image_write{};
        draw_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        draw_image_write.dstBinding = 0;
        draw_image_write.dstSet = _draw_image_descriptors;
        draw_image_write.descriptorCount = 1;
        draw_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        draw_image_write.pImageInfo = &draw_img_info;

        vkUpdateDescriptorSets(_context.device, 1, &draw_image_write, 0, nullptr);

        window_resize = false;
    }

    if (snapshot_resize_draw) {
        vkDeviceWaitIdle(_context.device);
        _draw_image.resize_image(_scene.snapshot_dim[0], _scene.snapshot_dim[1]);

        VkDescriptorImageInfo draw_img_info{};
        draw_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        draw_img_info.imageView = _draw_image.allocated_image.imageView;

        VkWriteDescriptorSet draw_image_write{};
        draw_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        draw_image_write.dstBinding = 0;
        draw_image_write.dstSet = _draw_image_descriptors;
        draw_image_write.descriptorCount = 1;
        draw_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        draw_image_write.pImageInfo = &draw_img_info;

        vkUpdateDescriptorSets(_context.device, 1, &draw_image_write, 0, nullptr);

        snapshot_resize_draw = false;
    }

    if (snapshot_done) {
        int drawable_width;
        int drawable_height;
        SDL_GetWindowSizeInPixels(_context.window, &drawable_width, &drawable_height);
        vkDeviceWaitIdle(_context.device);
        _draw_image.resize_image(static_cast<uint32_t>(drawable_width), static_cast<uint32_t>(drawable_height));

        VkDescriptorImageInfo draw_img_info{};
        draw_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        draw_img_info.imageView = _draw_image.allocated_image.imageView;

        VkWriteDescriptorSet draw_image_write{};
        draw_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        draw_image_write.dstBinding = 0;
        draw_image_write.dstSet = _draw_image_descriptors;
        draw_image_write.descriptorCount = 1;
        draw_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        draw_image_write.pImageInfo = &draw_img_info;

        vkUpdateDescriptorSets(_context.device, 1, &draw_image_write, 0, nullptr);

        
        snapshot_done = false;
    }

    if (_snapshot_image.resize_image(_scene.snapshot_dim[0], _scene.snapshot_dim[1])) {
        VkDescriptorImageInfo snapshot_img_info{};
        snapshot_img_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        snapshot_img_info.imageView = _snapshot_image.allocated_image.imageView;

        VkWriteDescriptorSet snapshot_image_write{};
        snapshot_image_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        snapshot_image_write.dstBinding = 0;
        snapshot_image_write.dstSet = _snapshot_image_descriptors;
        snapshot_image_write.descriptorCount = 1;
        snapshot_image_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        snapshot_image_write.pImageInfo = &snapshot_img_info;

        vkUpdateDescriptorSets(_context.device, 1, &snapshot_image_write, 0, nullptr);
    }
}

void VulkanEngine::prepare_shader_data() {
    CameraData cam_data = _camera.getData();
    void* data;

    vmaMapMemory(_context.allocator, get_current_frame()._camera_data_buffer.allocation, &data);
    std::memcpy(data, &cam_data, sizeof(CameraData));
    vmaUnmapMemory(_context.allocator, get_current_frame()._camera_data_buffer.allocation);
}

void VulkanEngine::draw() {
    VK_CHECK(vkWaitForFences(_context.device, 1, &get_current_frame()._render_fence, true, std::numeric_limits<uint64_t>::max()));

    prepare_shader_data();

    process_resize();

    get_current_frame()._deletion_queue.flush();
    get_current_frame()._frame_descriptors.clear_pools(_context.device);

    uint32_t swapchain_image_idx;
    VkResult e = vkAcquireNextImageKHR(
        _context.device,
        _vk_swapchain._swapchain,
        std::numeric_limits<uint64_t>::max(),
        get_current_frame()._swapchain_semaphore,
        nullptr,
        &swapchain_image_idx
    );

    if (e == VK_ERROR_OUT_OF_DATE_KHR) {
        window_resize = true;
        return;
    }

    // Reset fence only after we know we are submitting work
    VK_CHECK(vkResetFences(_context.device, 1, &get_current_frame()._render_fence));

    VkCommandBuffer cmd = get_current_frame()._main_command_buffer;
    VK_CHECK(vkResetCommandBuffer(cmd, 0));

    VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));

    if (_scene.snapshot_mode) {
        draw_snapshot(cmd, swapchain_image_idx);
        _scene.curr_sample++;
    } else {
        draw_preview(cmd, swapchain_image_idx);
    }

    VkPresentInfoKHR presentInfo = {};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.pSwapchains = &_vk_swapchain._swapchain;
    presentInfo.swapchainCount = 1;
    presentInfo.pWaitSemaphores = &_vk_swapchain._present_semaphores[swapchain_image_idx];
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pImageIndices = &swapchain_image_idx;

    VkResult presentResult = vkQueuePresentKHR(_graphics_queue, &presentInfo);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR) {
        window_resize = true;
    }

    _frame_number++;
    _curr_time = std::chrono::steady_clock::now();
    _frame_time = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(_curr_time - _prev_time).count());
    _prev_time = _curr_time;
}

void VulkanEngine::draw_preview(VkCommandBuffer cmd, uint32_t swapchain_image_idx) {
    vkutil::transition_image(cmd, _draw_image.allocated_image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    
    dispatch_preview(cmd);
    
    // Blit current image into the swapchain image
    vkutil::transition_image(cmd, _draw_image.allocated_image.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkExtent2D draw_extent = {_draw_image.allocated_image.imageExtent.width, _draw_image.allocated_image.imageExtent.height};
    vkutil::copy_image_to_image(cmd, _draw_image.allocated_image.image, _vk_swapchain._swapchain_images[swapchain_image_idx], draw_extent, _vk_swapchain._swapchain_extent);

    // Render imgui to the swapchain
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    draw_imgui(cmd, _vk_swapchain._swapchain_image_views[swapchain_image_idx]);

    // Transition swapchain image to present
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkCommandBufferSubmitInfo cmdinfo = vkinit::command_buffer_submit_info(cmd);
    VkSemaphoreSubmitInfo waitInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT_KHR, get_current_frame()._swapchain_semaphore);
    VkSemaphoreSubmitInfo signalInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, _vk_swapchain._present_semaphores[swapchain_image_idx]);

    VkSubmitInfo2 submit = vkinit::submit_info(&cmdinfo, &signalInfo, &waitInfo);
    VK_CHECK(vkQueueSubmit2(_graphics_queue, 1, &submit, get_current_frame()._render_fence));
}

void VulkanEngine::draw_snapshot(VkCommandBuffer cmd, uint32_t swapchain_image_idx) {
    vkutil::transition_image(cmd, _snapshot_image.allocated_image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    vkutil::transition_image(cmd, _draw_image.allocated_image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    
    dispatch_snapshot(cmd);

    if (_scene.curr_sample >= _scene.sample_amt) {
        std::cout << "snapshot finished" << std::endl;
        _scene.snapshot_mode = false;
        snapshot_done = true;
        _scene.curr_sample = 0;
    }

    vkutil::transition_image(cmd, _draw_image.allocated_image.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue clear_col = {{0.2f, 0.2f, 0.2f, 1.0f}};
    VkImageSubresourceRange res_range{};
    res_range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    res_range.baseMipLevel = 0;
    res_range.levelCount = 1;
    res_range.baseArrayLayer = 0;
    res_range.layerCount = 1;

    vkCmdClearColorImage(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear_col, 1, &res_range);

    // Blit draw image into the swapchain image
    VkExtent2D draw_extent = {_draw_image.allocated_image.imageExtent.width, _draw_image.allocated_image.imageExtent.height};
    vkutil::copy_image_to_image_center(cmd, _draw_image.allocated_image.image, _vk_swapchain._swapchain_images[swapchain_image_idx],
         draw_extent, _vk_swapchain._swapchain_extent, _margin_scale);

    // Render imgui to the swapchain
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    draw_imgui(cmd, _vk_swapchain._swapchain_image_views[swapchain_image_idx]);

    // Transition swapchain image to present
    vkutil::transition_image(cmd, _vk_swapchain._swapchain_images[swapchain_image_idx], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkCommandBufferSubmitInfo cmdinfo = vkinit::command_buffer_submit_info(cmd);
    VkSemaphoreSubmitInfo waitInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT_KHR, get_current_frame()._swapchain_semaphore);
    VkSemaphoreSubmitInfo signalInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, _vk_swapchain._present_semaphores[swapchain_image_idx]);

    VkSubmitInfo2 submit = vkinit::submit_info(&cmdinfo, &signalInfo, &waitInfo);
    VK_CHECK(vkQueueSubmit2(_graphics_queue, 1, &submit, get_current_frame()._render_fence));
}

void VulkanEngine::dispatch_preview(VkCommandBuffer cmd) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _preview_pipeline);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _preview_pipeline_layout, 0, 1, &_draw_image_descriptors, 0, nullptr);
    VkDescriptorSet curr_cam_set = get_current_frame()._camera_data_descriptors;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _preview_pipeline_layout, 1, 1, &curr_cam_set, 0, nullptr);

    Vec3 sun = SolarPositionAlgorithm::compute(_scene.date.local_year, _scene.date.local_month, _scene.date.local_day,
        _scene.date.local_hour, _scene.date.local_minute, _scene.date.local_second);
    PreviewPushConstants pc = {glm::vec3(sun.x, sun.y, sun.z), _frame_number};

    vkCmdPushConstants(cmd, _preview_pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PreviewPushConstants), &pc);

    uint32_t group_x = (_draw_image.allocated_image.imageExtent.width + 15) / 16;
    uint32_t group_y = (_draw_image.allocated_image.imageExtent.height + 15) / 16;
    vkCmdDispatch(cmd, group_x, group_y, 1);
}

void VulkanEngine::dispatch_snapshot(VkCommandBuffer cmd) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _snapshot_pipeline);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _snapshot_pipeline_layout, 0, 1, &_snapshot_image_descriptors, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _snapshot_pipeline_layout, 1, 1, &_draw_image_descriptors, 0, nullptr);
    VkDescriptorSet curr_cam_set = get_current_frame()._camera_data_descriptors;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, _snapshot_pipeline_layout, 2, 1, &curr_cam_set, 0, nullptr);

    Vec3 sun = SolarPositionAlgorithm::compute(_scene.date.local_year, _scene.date.local_month, _scene.date.local_day,
        _scene.date.local_hour, _scene.date.local_minute, _scene.date.local_second);
    SnapshotPushConstants pc = {glm::vec3(sun.x, sun.y, sun.z), _frame_number, _scene.curr_sample};

    vkCmdPushConstants(cmd, _snapshot_pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(SnapshotPushConstants), &pc);
    
    uint32_t group_x = (_snapshot_image.allocated_image.imageExtent.width + 15) / 16;
    uint32_t group_y = (_snapshot_image.allocated_image.imageExtent.height + 15) / 16;
    vkCmdDispatch(cmd, group_x, group_y, 1);
}

void VulkanEngine::draw_imgui(VkCommandBuffer cmd, VkImageView targetImageView) {
    VkRenderingAttachmentInfo color_attachment = vkinit::attachment_info(targetImageView, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    color_attachment.resolveMode = VK_RESOLVE_MODE_NONE;

    VkRenderingInfo renderInfo = vkinit::rendering_info(_vk_swapchain._swapchain_extent, &color_attachment, nullptr);

    vkCmdBeginRendering(cmd, &renderInfo);
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
    vkCmdEndRendering(cmd);
}

void VulkanEngine::immediate_submit(std::function<void(VkCommandBuffer cmd)>&& function) {
    VK_CHECK(vkResetFences(_context.device, 1, &_imm_fence));
    VK_CHECK(vkResetCommandBuffer(_imm_command_buffer, 0));

    VkCommandBuffer cmd = _imm_command_buffer;
    VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

    VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));
    function(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));

    VkCommandBufferSubmitInfo cmdinfo = vkinit::command_buffer_submit_info(cmd);
    VkSubmitInfo2 submit = vkinit::submit_info(&cmdinfo, nullptr, nullptr);

    VK_CHECK(vkQueueSubmit2(_graphics_queue, 1, &submit, _imm_fence));
    VK_CHECK(vkWaitForFences(_context.device, 1, &_imm_fence, true, 9999999999));
}

void VulkanEngine::cleanup() {
    if (_is_initialized) {
        vkDeviceWaitIdle(_context.device);

        for (int i = 0; i < FRAME_OVERLAP; i++) {
            _frames[i]._deletion_queue.flush();
        }

        _main_deletion_queue.flush();
        _vk_swapchain.destroy_swapchain();

        vmaDestroyAllocator(_context.allocator);

        vkDestroySurfaceKHR(_context.instance, _context.surface, nullptr);
        vkDestroyDevice(_context.device, nullptr);

        vkb::destroy_debug_utils_messenger(_context.instance, _context.debug_messenger);
        vkDestroyInstance(_context.instance, nullptr);

        SDL_DestroyWindow(_context.window);
        SDL_Quit();
    }
}