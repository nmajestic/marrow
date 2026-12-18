#include "platform_internal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi) {
	if (v < lo) {
		return lo;
	}
	if (v > hi) {
		return hi;
	}
	return v;
}

static void destroy_swapchain_resources(MarrowPlatformContext *ctx) {
	if (ctx->device == VK_NULL_HANDLE) {
		return;
	}
	if (ctx->render_finished_semaphores) {
		for (uint32_t i = 0; i < ctx->swapchain_image_count; ++i) {
			if (ctx->render_finished_semaphores[i] != VK_NULL_HANDLE) {
				vkDestroySemaphore(ctx->device, ctx->render_finished_semaphores[i], NULL);
			}
		}
		free(ctx->render_finished_semaphores);
		ctx->render_finished_semaphores = NULL;
	}
	if (ctx->swapchain_image_views) {
		for (uint32_t i = 0; i < ctx->swapchain_image_count; ++i) {
			if (ctx->swapchain_image_views[i] != VK_NULL_HANDLE) {
				vkDestroyImageView(ctx->device, ctx->swapchain_image_views[i], NULL);
			}
		}
		free(ctx->swapchain_image_views);
		ctx->swapchain_image_views = NULL;
	}
	if (ctx->swapchain_images) {
		free(ctx->swapchain_images);
		ctx->swapchain_images = NULL;
	}
	if (ctx->swapchain != VK_NULL_HANDLE) {
		vkDestroySwapchainKHR(ctx->device, ctx->swapchain, NULL);
		ctx->swapchain = VK_NULL_HANDLE;
	}
	ctx->swapchain_image_count = 0;
}

static void destroy_offscreen_resources(MarrowPlatformContext *ctx) {
	if (ctx->device == VK_NULL_HANDLE) {
		return;
	}
	if (ctx->staging_buffer != VK_NULL_HANDLE) {
		vkDestroyBuffer(ctx->device, ctx->staging_buffer, NULL);
		ctx->staging_buffer = VK_NULL_HANDLE;
	}
	if (ctx->staging_memory != VK_NULL_HANDLE) {
		vkFreeMemory(ctx->device, ctx->staging_memory, NULL);
		ctx->staging_memory = VK_NULL_HANDLE;
	}
	if (ctx->offscreen_view != VK_NULL_HANDLE) {
		vkDestroyImageView(ctx->device, ctx->offscreen_view, NULL);
		ctx->offscreen_view = VK_NULL_HANDLE;
	}
	if (ctx->offscreen_image != VK_NULL_HANDLE) {
		vkDestroyImage(ctx->device, ctx->offscreen_image, NULL);
		ctx->offscreen_image = VK_NULL_HANDLE;
	}
	if (ctx->offscreen_memory != VK_NULL_HANDLE) {
		vkFreeMemory(ctx->device, ctx->offscreen_memory, NULL);
		ctx->offscreen_memory = VK_NULL_HANDLE;
	}
	ctx->offscreen_byte_size = 0;
	ctx->has_offscreen_frame = 0;
}

static int32_t create_offscreen_target(MarrowPlatformContext *ctx) {
	if (ctx->width == 0 || ctx->height == 0) {
		return MARROW_ERR_INVALID_ARG;
	}
	uint64_t bytes64 = (uint64_t)ctx->width * (uint64_t)ctx->height * 4u;
	if (bytes64 > UINT32_MAX) {
		return MARROW_ERR_INVALID_ARG;
	}
	ctx->offscreen_byte_size = (uint32_t)bytes64;
	ctx->offscreen_format = VK_FORMAT_R8G8B8A8_UNORM;

	VkImageCreateInfo img_info;
	memset(&img_info, 0, sizeof(img_info));
	img_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	img_info.imageType = VK_IMAGE_TYPE_2D;
	img_info.format = ctx->offscreen_format;
	img_info.extent.width = ctx->width;
	img_info.extent.height = ctx->height;
	img_info.extent.depth = 1;
	img_info.mipLevels = 1;
	img_info.arrayLayers = 1;
	img_info.samples = VK_SAMPLE_COUNT_1_BIT;
	img_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	img_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	img_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	img_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

	if (vkCreateImage(ctx->device, &img_info, NULL, &ctx->offscreen_image) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}

	VkMemoryRequirements img_reqs;
	vkGetImageMemoryRequirements(ctx->device, ctx->offscreen_image, &img_reqs);
	uint32_t img_mem_type = 0;
	int32_t rc = marrow_vk_find_memory_type(
		ctx->physical_device,
		img_reqs.memoryTypeBits,
		VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
		&img_mem_type);
	if (rc != MARROW_OK) {
		return rc;
	}

	VkMemoryAllocateInfo img_alloc;
	memset(&img_alloc, 0, sizeof(img_alloc));
	img_alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	img_alloc.allocationSize = img_reqs.size;
	img_alloc.memoryTypeIndex = img_mem_type;
	if (vkAllocateMemory(ctx->device, &img_alloc, NULL, &ctx->offscreen_memory) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}
	if (vkBindImageMemory(ctx->device, ctx->offscreen_image, ctx->offscreen_memory, 0) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}

	VkImageViewCreateInfo view_info;
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = ctx->offscreen_image;
	view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = ctx->offscreen_format;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.baseMipLevel = 0;
	view_info.subresourceRange.levelCount = 1;
	view_info.subresourceRange.baseArrayLayer = 0;
	view_info.subresourceRange.layerCount = 1;
	if (vkCreateImageView(ctx->device, &view_info, NULL, &ctx->offscreen_view) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}

	VkBufferCreateInfo buf_info;
	memset(&buf_info, 0, sizeof(buf_info));
	buf_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buf_info.size = ctx->offscreen_byte_size;
	buf_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	buf_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(ctx->device, &buf_info, NULL, &ctx->staging_buffer) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}

	VkMemoryRequirements buf_reqs;
	vkGetBufferMemoryRequirements(ctx->device, ctx->staging_buffer, &buf_reqs);
	uint32_t buf_mem_type = 0;
	rc = marrow_vk_find_memory_type(
		ctx->physical_device,
		buf_reqs.memoryTypeBits,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		&buf_mem_type);
	if (rc != MARROW_OK) {
		return rc;
	}

	VkMemoryAllocateInfo buf_alloc;
	memset(&buf_alloc, 0, sizeof(buf_alloc));
	buf_alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	buf_alloc.allocationSize = buf_reqs.size;
	buf_alloc.memoryTypeIndex = buf_mem_type;
	if (vkAllocateMemory(ctx->device, &buf_alloc, NULL, &ctx->staging_memory) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}
	if (vkBindBufferMemory(ctx->device, ctx->staging_buffer, ctx->staging_memory, 0) != VK_SUCCESS) {
		return MARROW_ERR_VK_OFFSCREEN;
	}

	return MARROW_OK;
}

static VkSurfaceFormatKHR choose_surface_format(VkPhysicalDevice dev, VkSurfaceKHR surface, int *ok) {
	VkSurfaceFormatKHR fallback;
	fallback.format = VK_FORMAT_B8G8R8A8_UNORM;
	fallback.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
	*ok = 0;

	uint32_t count = 0;
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(dev, surface, &count, NULL) != VK_SUCCESS || count == 0) {
		return fallback;
	}
	VkSurfaceFormatKHR *formats = (VkSurfaceFormatKHR *)calloc(count, sizeof(VkSurfaceFormatKHR));
	if (!formats) {
		return fallback;
	}
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(dev, surface, &count, formats) != VK_SUCCESS) {
		free(formats);
		return fallback;
	}

	VkSurfaceFormatKHR chosen = formats[0];
	for (uint32_t i = 0; i < count; ++i) {
		if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
			formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			chosen = formats[i];
			break;
		}
		if (formats[i].format == VK_FORMAT_R8G8B8A8_UNORM &&
			formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			chosen = formats[i];
		}
	}
	free(formats);
	*ok = 1;
	return chosen;
}

static int32_t create_swapchain_target(MarrowPlatformContext *ctx) {
	VkSurfaceCapabilitiesKHR caps;
	if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx->physical_device, ctx->surface, &caps) != VK_SUCCESS) {
		return MARROW_ERR_VK_SWAPCHAIN;
	}

	VkExtent2D extent;
	if (caps.currentExtent.width != UINT32_MAX) {
		extent = caps.currentExtent;
	} else {
		MarrowExtent2D px;
		int32_t rc = marrow_platform_get_pixel_size(ctx, &px);
		if (rc != MARROW_OK) {
			return rc;
		}
		extent.width = clamp_u32(px.width, caps.minImageExtent.width, caps.maxImageExtent.width);
		extent.height = clamp_u32(px.height, caps.minImageExtent.height, caps.maxImageExtent.height);
	}

	if (extent.width == 0 || extent.height == 0) {
		ctx->need_swapchain_recreate = 1;
		return MARROW_OK;
	}

	int fmt_ok = 0;
	VkSurfaceFormatKHR surface_format = choose_surface_format(ctx->physical_device, ctx->surface, &fmt_ok);
	if (!fmt_ok) {
		return MARROW_ERR_VK_SWAPCHAIN;
	}

	uint32_t image_count = caps.minImageCount + 1;
	if (caps.maxImageCount > 0 && image_count > caps.maxImageCount) {
		image_count = caps.maxImageCount;
	}

	uint32_t family_indices[2] = { ctx->graphics_family, ctx->present_family };

	VkSwapchainCreateInfoKHR sc_info;
	memset(&sc_info, 0, sizeof(sc_info));
	sc_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
	sc_info.surface = ctx->surface;
	sc_info.minImageCount = image_count;
	sc_info.imageFormat = surface_format.format;
	sc_info.imageColorSpace = surface_format.colorSpace;
	sc_info.imageExtent = extent;
	sc_info.imageArrayLayers = 1;
	sc_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	if (ctx->graphics_family != ctx->present_family) {
		sc_info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
		sc_info.queueFamilyIndexCount = 2;
		sc_info.pQueueFamilyIndices = family_indices;
	} else {
		sc_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
	}
	sc_info.preTransform = caps.currentTransform;
	sc_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	sc_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
	sc_info.clipped = VK_TRUE;

	if (vkCreateSwapchainKHR(ctx->device, &sc_info, NULL, &ctx->swapchain) != VK_SUCCESS) {
		return MARROW_ERR_VK_SWAPCHAIN;
	}

	ctx->swapchain_format = surface_format.format;
	ctx->swapchain_extent = extent;

	uint32_t actual_count = 0;
	if (vkGetSwapchainImagesKHR(ctx->device, ctx->swapchain, &actual_count, NULL) != VK_SUCCESS ||
		actual_count == 0) {
		return MARROW_ERR_VK_SWAPCHAIN;
	}
	ctx->swapchain_images = (VkImage *)calloc(actual_count, sizeof(VkImage));
	ctx->swapchain_image_views = (VkImageView *)calloc(actual_count, sizeof(VkImageView));
	ctx->render_finished_semaphores = (VkSemaphore *)calloc(actual_count, sizeof(VkSemaphore));
	if (!ctx->swapchain_images || !ctx->swapchain_image_views || !ctx->render_finished_semaphores) {
		return MARROW_ERR_ALLOC_FAILED;
	}
	ctx->swapchain_image_count = actual_count;

	if (vkGetSwapchainImagesKHR(ctx->device, ctx->swapchain, &actual_count, ctx->swapchain_images) != VK_SUCCESS) {
		return MARROW_ERR_VK_SWAPCHAIN;
	}

	VkSemaphoreCreateInfo sem_info;
	memset(&sem_info, 0, sizeof(sem_info));
	sem_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

	for (uint32_t i = 0; i < actual_count; ++i) {
		VkImageViewCreateInfo view_info;
		memset(&view_info, 0, sizeof(view_info));
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = ctx->swapchain_images[i];
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = ctx->swapchain_format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.baseMipLevel = 0;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.baseArrayLayer = 0;
		view_info.subresourceRange.layerCount = 1;
		if (vkCreateImageView(ctx->device, &view_info, NULL, &ctx->swapchain_image_views[i]) != VK_SUCCESS) {
			return MARROW_ERR_VK_SWAPCHAIN;
		}
		if (vkCreateSemaphore(ctx->device, &sem_info, NULL, &ctx->render_finished_semaphores[i]) != VK_SUCCESS) {
			return MARROW_ERR_VK_SYNC;
		}
	}

	ctx->need_swapchain_recreate = 0;
	return MARROW_OK;
}

int32_t marrow_vk_create_target(MarrowPlatformContext *ctx) {
	if (ctx->headless) {
		return create_offscreen_target(ctx);
	}
	return create_swapchain_target(ctx);
}

void marrow_vk_destroy_target(MarrowPlatformContext *ctx) {
	destroy_swapchain_resources(ctx);
	destroy_offscreen_resources(ctx);
}

int32_t marrow_vk_recreate_swapchain(MarrowPlatformContext *ctx) {
	if (ctx->headless) {
		return MARROW_OK;
	}
	MarrowExtent2D px;
	int32_t rc = marrow_platform_get_pixel_size(ctx, &px);
	if (rc != MARROW_OK) {
		return rc;
	}
	if (px.width == 0 || px.height == 0) {
		ctx->need_swapchain_recreate = 1;
		return MARROW_OK;
	}
	vkDeviceWaitIdle(ctx->device);
	destroy_swapchain_resources(ctx);
	return create_swapchain_target(ctx);
}

int32_t marrow_vk_create_sync_and_commands(MarrowPlatformContext *ctx) {
	VkCommandBufferAllocateInfo alloc_info;
	memset(&alloc_info, 0, sizeof(alloc_info));
	alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	alloc_info.commandPool = ctx->command_pool;
	alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	alloc_info.commandBufferCount = MARROW_MAX_FRAMES_IN_FLIGHT;
	if (vkAllocateCommandBuffers(ctx->device, &alloc_info, ctx->command_buffers) != VK_SUCCESS) {
		return MARROW_ERR_VK_SYNC;
	}

	VkSemaphoreCreateInfo sem_info;
	memset(&sem_info, 0, sizeof(sem_info));
	sem_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

	VkFenceCreateInfo fence_info;
	memset(&fence_info, 0, sizeof(fence_info));
	fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

	for (uint32_t i = 0; i < MARROW_MAX_FRAMES_IN_FLIGHT; ++i) {
		if (vkCreateSemaphore(ctx->device, &sem_info, NULL, &ctx->image_available_semaphores[i]) != VK_SUCCESS) {
			return MARROW_ERR_VK_SYNC;
		}
		if (vkCreateFence(ctx->device, &fence_info, NULL, &ctx->in_flight_fences[i]) != VK_SUCCESS) {
			return MARROW_ERR_VK_SYNC;
		}
	}
	return MARROW_OK;
}

void marrow_vk_destroy_sync_and_commands(MarrowPlatformContext *ctx) {
	if (ctx->device == VK_NULL_HANDLE) {
		return;
	}
	for (uint32_t i = 0; i < MARROW_MAX_FRAMES_IN_FLIGHT; ++i) {
		if (ctx->image_available_semaphores[i] != VK_NULL_HANDLE) {
			vkDestroySemaphore(ctx->device, ctx->image_available_semaphores[i], NULL);
			ctx->image_available_semaphores[i] = VK_NULL_HANDLE;
		}
		if (ctx->in_flight_fences[i] != VK_NULL_HANDLE) {
			vkDestroyFence(ctx->device, ctx->in_flight_fences[i], NULL);
			ctx->in_flight_fences[i] = VK_NULL_HANDLE;
		}
	}
}

static void record_image_barrier(
	VkCommandBuffer cmd,
	VkImage image,
	VkPipelineStageFlags2 src_stage,
	VkAccessFlags2 src_access,
	VkPipelineStageFlags2 dst_stage,
	VkAccessFlags2 dst_access,
	VkImageLayout old_layout,
	VkImageLayout new_layout) {
	VkImageMemoryBarrier2 barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
	barrier.srcStageMask = src_stage;
	barrier.srcAccessMask = src_access;
	barrier.dstStageMask = dst_stage;
	barrier.dstAccessMask = dst_access;
	barrier.oldLayout = old_layout;
	barrier.newLayout = new_layout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = 1;

	VkDependencyInfo dep;
	memset(&dep, 0, sizeof(dep));
	dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
	dep.imageMemoryBarrierCount = 1;
	dep.pImageMemoryBarriers = &barrier;
	vkCmdPipelineBarrier2(cmd, &dep);
}

int32_t marrow_platform_begin_clear(MarrowPlatformContext *ctx, const MarrowClearColor *color) {
	if (!ctx || !color) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (ctx->in_frame) {
		return MARROW_ERR_INVALID_STATE;
	}

	uint32_t frame = ctx->current_frame;
	if (vkWaitForFences(ctx->device, 1, &ctx->in_flight_fences[frame], VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
		return MARROW_ERR_VK_SYNC;
	}

	VkImage target_image = VK_NULL_HANDLE;
	VkImageView target_view = VK_NULL_HANDLE;
	VkExtent2D extent = { ctx->width, ctx->height };

	if (ctx->headless) {
		target_image = ctx->offscreen_image;
		target_view = ctx->offscreen_view;
	} else {
		if (ctx->need_swapchain_recreate || ctx->swapchain == VK_NULL_HANDLE) {
			int32_t rc = marrow_vk_recreate_swapchain(ctx);
			if (rc != MARROW_OK) {
				return rc;
			}
			if (ctx->swapchain == VK_NULL_HANDLE) {
				ctx->frame_skipped = 1;
				ctx->in_frame = 1;
				return MARROW_OK;
			}
		}

		VkResult acq = vkAcquireNextImageKHR(
			ctx->device,
			ctx->swapchain,
			UINT64_MAX,
			ctx->image_available_semaphores[frame],
			VK_NULL_HANDLE,
			&ctx->current_image_index);
		if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
			ctx->need_swapchain_recreate = 1;
			ctx->frame_skipped = 1;
			ctx->in_frame = 1;
			return MARROW_OK;
		}
		if (acq == VK_SUBOPTIMAL_KHR) {
			ctx->need_swapchain_recreate = 1;
		} else if (acq != VK_SUCCESS) {
			return MARROW_ERR_VK_SWAPCHAIN;
		}

		target_image = ctx->swapchain_images[ctx->current_image_index];
		target_view = ctx->swapchain_image_views[ctx->current_image_index];
		extent = ctx->swapchain_extent;
	}

	if (vkResetFences(ctx->device, 1, &ctx->in_flight_fences[frame]) != VK_SUCCESS) {
		return MARROW_ERR_VK_SYNC;
	}

	VkCommandBuffer cmd = ctx->command_buffers[frame];
	if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS) {
		return MARROW_ERR_VK_SUBMIT;
	}

	VkCommandBufferBeginInfo begin_info;
	memset(&begin_info, 0, sizeof(begin_info));
	begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(cmd, &begin_info) != VK_SUCCESS) {
		return MARROW_ERR_VK_SUBMIT;
	}

	record_image_barrier(
		cmd,
		target_image,
		VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,
		0,
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
		VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
		VK_IMAGE_LAYOUT_UNDEFINED,
		VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

	VkRenderingAttachmentInfo color_att;
	memset(&color_att, 0, sizeof(color_att));
	color_att.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	color_att.imageView = target_view;
	color_att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	color_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	color_att.clearValue.color.float32[0] = color->r;
	color_att.clearValue.color.float32[1] = color->g;
	color_att.clearValue.color.float32[2] = color->b;
	color_att.clearValue.color.float32[3] = color->a;

	VkRenderingInfo render_info;
	memset(&render_info, 0, sizeof(render_info));
	render_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	render_info.renderArea.offset.x = 0;
	render_info.renderArea.offset.y = 0;
	render_info.renderArea.extent = extent;
	render_info.layerCount = 1;
	render_info.colorAttachmentCount = 1;
	render_info.pColorAttachments = &color_att;

	vkCmdBeginRendering(cmd, &render_info);
	ctx->frame_skipped = 0;
	ctx->in_frame = 1;
	return MARROW_OK;
}

int32_t marrow_platform_end_frame(MarrowPlatformContext *ctx) {
	if (!ctx) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (!ctx->in_frame) {
		return MARROW_ERR_INVALID_STATE;
	}
	if (ctx->frame_skipped) {
		ctx->frame_skipped = 0;
		ctx->in_frame = 0;
		return MARROW_OK;
	}

	uint32_t frame = ctx->current_frame;
	VkCommandBuffer cmd = ctx->command_buffers[frame];
	vkCmdEndRendering(cmd);

	if (ctx->headless) {
		record_image_barrier(
			cmd,
			ctx->offscreen_image,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
			VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_COPY_BIT,
			VK_ACCESS_2_TRANSFER_READ_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

		VkBufferImageCopy region;
		memset(&region, 0, sizeof(region));
		region.bufferOffset = 0;
		region.bufferRowLength = 0;
		region.bufferImageHeight = 0;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = 0;
		region.imageSubresource.baseArrayLayer = 0;
		region.imageSubresource.layerCount = 1;
		region.imageExtent.width = ctx->width;
		region.imageExtent.height = ctx->height;
		region.imageExtent.depth = 1;
		vkCmdCopyImageToBuffer(
			cmd,
			ctx->offscreen_image,
			VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			ctx->staging_buffer,
			1,
			&region);

		VkBufferMemoryBarrier2 buf_barrier;
		memset(&buf_barrier, 0, sizeof(buf_barrier));
		buf_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
		buf_barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
		buf_barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		buf_barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
		buf_barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
		buf_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		buf_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		buf_barrier.buffer = ctx->staging_buffer;
		buf_barrier.offset = 0;
		buf_barrier.size = VK_WHOLE_SIZE;

		VkDependencyInfo dep;
		memset(&dep, 0, sizeof(dep));
		dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
		dep.bufferMemoryBarrierCount = 1;
		dep.pBufferMemoryBarriers = &buf_barrier;
		vkCmdPipelineBarrier2(cmd, &dep);

		if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
			ctx->in_frame = 0;
			return MARROW_ERR_VK_SUBMIT;
		}

		VkCommandBufferSubmitInfo cmd_info;
		memset(&cmd_info, 0, sizeof(cmd_info));
		cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
		cmd_info.commandBuffer = cmd;

		VkSubmitInfo2 submit;
		memset(&submit, 0, sizeof(submit));
		submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
		submit.commandBufferInfoCount = 1;
		submit.pCommandBufferInfos = &cmd_info;

		if (vkQueueSubmit2(ctx->graphics_queue, 1, &submit, ctx->in_flight_fences[frame]) != VK_SUCCESS) {
			ctx->in_frame = 0;
			return MARROW_ERR_VK_SUBMIT;
		}
		if (vkWaitForFences(ctx->device, 1, &ctx->in_flight_fences[frame], VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
			ctx->in_frame = 0;
			return MARROW_ERR_VK_SYNC;
		}

		ctx->has_offscreen_frame = 1;
		ctx->current_frame = (frame + 1u) % MARROW_MAX_FRAMES_IN_FLIGHT;
		ctx->in_frame = 0;
		return MARROW_OK;
	}

	uint32_t img_idx = ctx->current_image_index;
	record_image_barrier(
		cmd,
		ctx->swapchain_images[img_idx],
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
		VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
		VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
		0,
		VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

	if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
		ctx->in_frame = 0;
		return MARROW_ERR_VK_SUBMIT;
	}

	VkSemaphoreSubmitInfo wait_sem;
	memset(&wait_sem, 0, sizeof(wait_sem));
	wait_sem.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
	wait_sem.semaphore = ctx->image_available_semaphores[frame];
	wait_sem.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

	VkCommandBufferSubmitInfo cmd_info;
	memset(&cmd_info, 0, sizeof(cmd_info));
	cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
	cmd_info.commandBuffer = cmd;

	VkSemaphoreSubmitInfo sig_sem;
	memset(&sig_sem, 0, sizeof(sig_sem));
	sig_sem.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
	sig_sem.semaphore = ctx->render_finished_semaphores[img_idx];
	sig_sem.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

	VkSubmitInfo2 submit;
	memset(&submit, 0, sizeof(submit));
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
	submit.waitSemaphoreInfoCount = 1;
	submit.pWaitSemaphoreInfos = &wait_sem;
	submit.commandBufferInfoCount = 1;
	submit.pCommandBufferInfos = &cmd_info;
	submit.signalSemaphoreInfoCount = 1;
	submit.pSignalSemaphoreInfos = &sig_sem;

	if (vkQueueSubmit2(ctx->graphics_queue, 1, &submit, ctx->in_flight_fences[frame]) != VK_SUCCESS) {
		ctx->in_frame = 0;
		return MARROW_ERR_VK_SUBMIT;
	}

	VkPresentInfoKHR present;
	memset(&present, 0, sizeof(present));
	present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	present.waitSemaphoreCount = 1;
	present.pWaitSemaphores = &ctx->render_finished_semaphores[img_idx];
	present.swapchainCount = 1;
	present.pSwapchains = &ctx->swapchain;
	present.pImageIndices = &img_idx;

	VkResult pres_res = vkQueuePresentKHR(ctx->present_queue, &present);
	if (pres_res == VK_ERROR_OUT_OF_DATE_KHR || pres_res == VK_SUBOPTIMAL_KHR) {
		ctx->need_swapchain_recreate = 1;
	} else if (pres_res != VK_SUCCESS) {
		ctx->in_frame = 0;
		return MARROW_ERR_VK_SUBMIT;
	}

	ctx->current_frame = (frame + 1u) % MARROW_MAX_FRAMES_IN_FLIGHT;
	ctx->in_frame = 0;
	return MARROW_OK;
}

int32_t marrow_platform_readback_rgba(MarrowPlatformContext *ctx, uint8_t *out_rgba, uint32_t byte_len) {
	if (!ctx || !out_rgba) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (!ctx->headless || !ctx->has_offscreen_frame) {
		return MARROW_ERR_INVALID_STATE;
	}
	if (byte_len < ctx->offscreen_byte_size) {
		return MARROW_ERR_INVALID_ARG;
	}

	void *mapped = NULL;
	if (vkMapMemory(ctx->device, ctx->staging_memory, 0, ctx->offscreen_byte_size, 0, &mapped) != VK_SUCCESS ||
		!mapped) {
		return MARROW_ERR_VK_READBACK;
	}
	memcpy(out_rgba, mapped, ctx->offscreen_byte_size);
	vkUnmapMemory(ctx->device, ctx->staging_memory);
	return MARROW_OK;
}
