#include "engine_utils.h"
#include "common.h"
#include "vk_core/vk_images.h"
#include "vulkan/vulkan_core.h"

void ManagedImage::init(Context context) {
    _context = context;
}

void ManagedImage::create_image(VkFormat format, uint32_t width, uint32_t height) {
    VkExtent3D extent = {width, height, 1};
    _format = format;

    VkImageUsageFlags image_flags{};
    image_flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    image_flags |= VK_IMAGE_USAGE_STORAGE_BIT;

    allocated_image = vkutil::create_image(_context, extent, format, image_flags);
}

void ManagedImage::destroy_image() {
    vkutil::destroy_image(_context, allocated_image);
}

bool ManagedImage::resize_image(uint32_t width, uint32_t height) {
    if (width == allocated_image.imageExtent.width && height == allocated_image.imageExtent.height) {
        return false;
    }
    destroy_image();
    create_image(_format, width, height);
    return true;
}