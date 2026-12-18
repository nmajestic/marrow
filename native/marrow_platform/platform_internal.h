#ifndef MARROW_PLATFORM_INTERNAL_H
#define MARROW_PLATFORM_INTERNAL_H

#include "marrow_platform.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#define MARROW_MAX_FRAMES_IN_FLIGHT 2u
#define MARROW_INPUT_RING_CAPACITY 256u

struct MarrowPlatformContext {
	int headless;
	int validation_enabled;
	int sdl_active;
	int should_close;
	int need_swapchain_recreate;
	int in_frame;
	int frame_skipped;
	int has_offscreen_frame;

	uint32_t width;
	uint32_t height;

	SDL_Window *window;

	VkInstance instance;
	VkDebugUtilsMessengerEXT debug_messenger;
	VkSurfaceKHR surface;
	VkPhysicalDevice physical_device;
	VkDevice device;

	uint32_t graphics_family;
	uint32_t present_family;
	VkQueue graphics_queue;
	VkQueue present_queue;
	VkCommandPool command_pool;

	VkSwapchainKHR swapchain;
	VkFormat swapchain_format;
	VkExtent2D swapchain_extent;
	uint32_t swapchain_image_count;
	VkImage *swapchain_images;
	VkImageView *swapchain_image_views;
	VkSemaphore *render_finished_semaphores;
	uint32_t current_image_index;

	VkCommandBuffer command_buffers[MARROW_MAX_FRAMES_IN_FLIGHT];
	VkSemaphore image_available_semaphores[MARROW_MAX_FRAMES_IN_FLIGHT];
	VkFence in_flight_fences[MARROW_MAX_FRAMES_IN_FLIGHT];
	uint32_t current_frame;

	VkImage offscreen_image;
	VkDeviceMemory offscreen_memory;
	VkImageView offscreen_view;
	VkFormat offscreen_format;
	VkBuffer staging_buffer;
	VkDeviceMemory staging_memory;
	uint32_t offscreen_byte_size;

	uint32_t validation_error_count;
	uint32_t validation_warning_count;

	MarrowRawInputEvent input_ring[MARROW_INPUT_RING_CAPACITY];
	uint32_t input_head;
	uint32_t input_count;
	uint32_t input_dropped;
};

int32_t marrow_sdl_open_window(MarrowPlatformContext *ctx, const char *title, uint32_t width, uint32_t height);
void marrow_sdl_close_window(MarrowPlatformContext *ctx);

int32_t marrow_vk_init_context(MarrowPlatformContext *ctx, int enable_validation);
void marrow_vk_destroy_context(MarrowPlatformContext *ctx);

int32_t marrow_vk_create_target(MarrowPlatformContext *ctx);
void marrow_vk_destroy_target(MarrowPlatformContext *ctx);
int32_t marrow_vk_create_sync_and_commands(MarrowPlatformContext *ctx);
void marrow_vk_destroy_sync_and_commands(MarrowPlatformContext *ctx);
int32_t marrow_vk_recreate_swapchain(MarrowPlatformContext *ctx);
int32_t marrow_vk_find_memory_type(
	VkPhysicalDevice physical_device,
	uint32_t type_filter,
	VkMemoryPropertyFlags properties,
	uint32_t *out_index);

#endif
