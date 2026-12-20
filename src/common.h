#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <span>
#include <array>
#include <functional>
#include <deque>
#include <thread>
#include <chrono>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>
#include <vk_mem_alloc.h>

#include <fmt/core.h>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

#define VK_CHECK(x)                                                          \
    do {                                                                     \
        VkResult err = x;                                                    \
        if (err) {                                                           \
            fmt::print("Detected Vulkan error: {}\n", string_VkResult(err)); \
            abort();                                                         \
        }                                                                    \
    } while (0)

struct DeletionQueue {
    std::deque<std::function<void()>> deletors;

    void push_function(std::function<void()>&& function) {
        deletors.push_back(function);
    }

    void flush() {
        for (auto it = deletors.rbegin(); it != deletors.rend(); it++) {
            (*it)();
        }
        deletors.clear();
    }
};

struct Context {
    VkInstance instance;
    VkDebugUtilsMessengerEXT debug_messenger;
    VkPhysicalDevice chosen_GPU;
    VkDevice device;
    VkSurfaceKHR surface;
    VmaAllocator allocator;
    std::function<void(const std::function<void(VkCommandBuffer)>&)> immediate_submit;

    VkExtent2D window_extent;
    struct SDL_Window* window;
};

struct AllocatedImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkExtent3D imageExtent = {};
    VkFormat imageFormat = VK_FORMAT_UNDEFINED;
};

struct AllocatedBuffer {
    VkBuffer buffer;
    VmaAllocation allocation;
    VmaAllocationInfo info;
};

struct PreviewPushConstants {
    glm::vec3 sun_dir;
    unsigned int frame;
};

struct SnapshotPushConstants {
    glm::vec3 sun_dir;
    unsigned int frame;
    unsigned int curr_sample;
};

struct CameraData {
    glm::vec3 camera_pos;
    float pad1 = 0.0;
    glm::vec3 camera_forward;
    float pad2 = 0.0;
    glm::vec3 camera_up;
    float pad3 = 0.0;
    glm::vec3 camera_right;
    float FOV;
};

struct SunDate {
    int local_year;
    int local_month;
    int local_day;
    int local_hour;
    int local_minute;
    double local_second;
};

struct Scene {
    bool lmb_held = false; 

    SunDate date;

    int sample_amt = 1;
    unsigned int curr_sample = 0;
    bool snapshot_mode = false;

    uint32_t snapshot_dim[2];

    bool snapshot_frame = true;
};