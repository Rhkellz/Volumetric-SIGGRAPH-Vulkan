#pragma once 

#include <vulkan/vulkan.h>
#include "vk_types.h"

namespace vkutil {

	void transition_image(VkCommandBuffer cmd, VkImage image, VkImageLayout currentLayout, VkImageLayout newLayout);
	void copy_image_to_image(VkCommandBuffer cmd, VkImage source, VkImage destination, VkExtent2D srcSize, VkExtent2D dstSize);

	AllocatedImage create_image(const Context& context, VkExtent3D size, VkFormat format, VkImageUsageFlags usage);
	AllocatedImage create_image(const Context& context, void* data, VkExtent3D size, VkFormat format, VkImageUsageFlags usage);
	void destroy_image(const Context& context, AllocatedImage& img);

}