#pragma once

#include "common.h"
#include "vulkan/vulkan_core.h"

class ManagedImage {
public:
    void init(Context context);
    void create_image(VkFormat format, uint32_t width, uint32_t height);
    void destroy_image();
    bool resize_image(uint32_t width, uint32_t height);
    AllocatedImage allocated_image;
private:
    Context _context;
    VkFormat _format;
};