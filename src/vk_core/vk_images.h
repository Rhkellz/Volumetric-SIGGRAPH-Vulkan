#pragma once 

#include <vulkan/vulkan.h>
#include "common.h"

namespace vkutil {

	void transition_image(VkCommandBuffer cmd, VkImage image, VkImageLayout currentLayout, VkImageLayout newLayout);
	void copy_image_to_image(VkCommandBuffer cmd, VkImage source, VkImage destination, VkExtent2D srcSize, VkExtent2D dstSize);
	void copy_image_to_image_center(VkCommandBuffer cmd, VkImage source, VkImage destination, VkExtent2D srcSize, VkExtent2D dstSize, float margin_scale);

	AllocatedImage create_image(const Context& context, VkExtent3D size, VkFormat format, VkImageUsageFlags usage);
	AllocatedImage create_image(const Context& context, void* data, VkExtent3D size, VkFormat format, VkImageUsageFlags usage);
	void destroy_image(const Context& context, AllocatedImage& img);
	
	VkImageBlit2 generate_centered_blit(VkExtent2D srcSize, VkExtent2D dstSize, float scale);

}