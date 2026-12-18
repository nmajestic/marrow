#include "platform_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const kValidationLayerName = "VK_LAYER_KHRONOS_validation";
static uint32_t g_last_destroy_validation_issues = 0;

static VKAPI_ATTR VkBool32 VKAPI_CALL marrow_debug_callback(
	VkDebugUtilsMessageSeverityFlagBitsEXT severity,
	VkDebugUtilsMessageTypeFlagsEXT types,
	const VkDebugUtilsMessengerCallbackDataEXT *callback_data,
	void *user_data) {
	(void)types;
	MarrowPlatformContext *ctx = (MarrowPlatformContext *)user_data;
	if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
		if (ctx) {
			ctx->validation_error_count += 1;
		}
		fprintf(stderr, "marrow_vk [ERROR]: %s\n", callback_data->pMessage);
	} else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
		if (ctx) {
			ctx->validation_warning_count += 1;
		}
		fprintf(stderr, "marrow_vk [WARNING]: %s\n", callback_data->pMessage);
	}
	return VK_FALSE;
}

static int validation_layer_available(void) {
	uint32_t count = 0;
	if (vkEnumerateInstanceLayerProperties(&count, NULL) != VK_SUCCESS || count == 0) {
		return 0;
	}
	VkLayerProperties *layers = (VkLayerProperties *)calloc(count, sizeof(VkLayerProperties));
	if (!layers) {
		return 0;
	}
	int found = 0;
	if (vkEnumerateInstanceLayerProperties(&count, layers) == VK_SUCCESS) {
		for (uint32_t i = 0; i < count; ++i) {
			if (strcmp(layers[i].layerName, kValidationLayerName) == 0) {
				found = 1;
				break;
			}
		}
	}
	free(layers);
	return found;
}

static int device_has_swapchain_extension(VkPhysicalDevice dev) {
	uint32_t count = 0;
	if (vkEnumerateDeviceExtensionProperties(dev, NULL, &count, NULL) != VK_SUCCESS || count == 0) {
		return 0;
	}
	VkExtensionProperties *exts = (VkExtensionProperties *)calloc(count, sizeof(VkExtensionProperties));
	if (!exts) {
		return 0;
	}
	int found = 0;
	if (vkEnumerateDeviceExtensionProperties(dev, NULL, &count, exts) == VK_SUCCESS) {
		for (uint32_t i = 0; i < count; ++i) {
			if (strcmp(exts[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
				found = 1;
				break;
			}
		}
	}
	free(exts);
	return found;
}

static int check_device_suitable(
	VkPhysicalDevice dev,
	VkSurfaceKHR surface,
	int headless,
	uint32_t *out_graphics,
	uint32_t *out_present,
	int *out_is_hardware) {
	VkPhysicalDeviceProperties props;
	vkGetPhysicalDeviceProperties(dev, &props);
	if (props.apiVersion < VK_API_VERSION_1_3) {
		return 0;
	}

	VkPhysicalDeviceVulkan13Features features13;
	memset(&features13, 0, sizeof(features13));
	features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;

	VkPhysicalDeviceFeatures2 features2;
	memset(&features2, 0, sizeof(features2));
	features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
	features2.pNext = &features13;
	vkGetPhysicalDeviceFeatures2(dev, &features2);

	if (!features13.dynamicRendering || !features13.synchronization2) {
		return 0;
	}

	if (!headless && !device_has_swapchain_extension(dev)) {
		return 0;
	}

	uint32_t qcount = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, NULL);
	if (qcount == 0) {
		return 0;
	}
	VkQueueFamilyProperties *qprops = (VkQueueFamilyProperties *)calloc(qcount, sizeof(VkQueueFamilyProperties));
	if (!qprops) {
		return 0;
	}

	int has_graphics = 0;
	int has_present = 0;
	uint32_t graphics_idx = 0;
	uint32_t present_idx = 0;

	vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, qprops);
	for (uint32_t i = 0; i < qcount; ++i) {
		if ((qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && !has_graphics) {
			graphics_idx = i;
			has_graphics = 1;
		}
		if (!headless && !has_present) {
			VkBool32 supported = VK_FALSE;
			if (vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, surface, &supported) == VK_SUCCESS && supported) {
				present_idx = i;
				has_present = 1;
			}
		}
	}
	free(qprops);

	if (headless) {
		present_idx = graphics_idx;
		has_present = has_graphics;
	}

	if (!has_graphics || !has_present) {
		return 0;
	}

	*out_graphics = graphics_idx;
	*out_present = present_idx;
	*out_is_hardware = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
		props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);
	return 1;
}

static VkDebugUtilsMessengerCreateInfoEXT make_debug_messenger_info(MarrowPlatformContext *ctx) {
	VkDebugUtilsMessengerCreateInfoEXT info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
	info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
		VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
	info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
		VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
		VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
	info.pfnUserCallback = marrow_debug_callback;
	info.pUserData = ctx;
	return info;
}

static int32_t create_instance(MarrowPlatformContext *ctx, int enable_validation) {
	if (enable_validation && !validation_layer_available()) {
		fprintf(stderr, "marrow_vk: %s requested but not available\n", kValidationLayerName);
		return MARROW_ERR_VK_VALIDATION_UNAVAILABLE;
	}

	uint32_t sdl_ext_count = 0;
	const char *const *sdl_exts = NULL;
	if (!ctx->headless) {
		sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
		if (!sdl_exts) {
			fprintf(stderr, "marrow_vk: SDL_Vulkan_GetInstanceExtensions failed: %s\n", SDL_GetError());
			return MARROW_ERR_VK_INSTANCE;
		}
	}

	uint32_t ext_cap = sdl_ext_count + (enable_validation ? 1u : 0u);
	const char **exts = NULL;
	uint32_t ext_count = 0;
	if (ext_cap > 0) {
		exts = (const char **)calloc(ext_cap, sizeof(const char *));
		if (!exts) {
			return MARROW_ERR_ALLOC_FAILED;
		}
		for (uint32_t i = 0; i < sdl_ext_count; ++i) {
			exts[ext_count++] = sdl_exts[i];
		}
		if (enable_validation) {
			exts[ext_count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
		}
	}

	VkApplicationInfo app_info;
	memset(&app_info, 0, sizeof(app_info));
	app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	app_info.pApplicationName = "Marrow";
	app_info.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
	app_info.pEngineName = "Marrow";
	app_info.engineVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
	app_info.apiVersion = VK_API_VERSION_1_3;

	VkDebugUtilsMessengerCreateInfoEXT debug_info = make_debug_messenger_info(ctx);

	VkInstanceCreateInfo create_info;
	memset(&create_info, 0, sizeof(create_info));
	create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	create_info.pApplicationInfo = &app_info;
	create_info.enabledExtensionCount = ext_count;
	create_info.ppEnabledExtensionNames = exts;
	if (enable_validation) {
		create_info.enabledLayerCount = 1;
		create_info.ppEnabledLayerNames = &kValidationLayerName;
		create_info.pNext = &debug_info;
	}

	VkResult res = vkCreateInstance(&create_info, NULL, &ctx->instance);
	free(exts);
	if (res != VK_SUCCESS) {
		fprintf(stderr, "marrow_vk: vkCreateInstance failed (%d)\n", (int)res);
		return MARROW_ERR_VK_INSTANCE;
	}

	if (enable_validation) {
		PFN_vkCreateDebugUtilsMessengerEXT create_fn =
			(PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
				ctx->instance, "vkCreateDebugUtilsMessengerEXT");
		if (!create_fn) {
			return MARROW_ERR_VK_VALIDATION_UNAVAILABLE;
		}
		if (create_fn(ctx->instance, &debug_info, NULL, &ctx->debug_messenger) != VK_SUCCESS) {
			return MARROW_ERR_VK_VALIDATION_UNAVAILABLE;
		}
	}

	return MARROW_OK;
}

static int32_t select_device_and_create(MarrowPlatformContext *ctx) {
	uint32_t dev_count = 0;
	if (vkEnumeratePhysicalDevices(ctx->instance, &dev_count, NULL) != VK_SUCCESS || dev_count == 0) {
		return MARROW_ERR_VK_DEVICE;
	}
	VkPhysicalDevice *devs = (VkPhysicalDevice *)calloc(dev_count, sizeof(VkPhysicalDevice));
	if (!devs) {
		return MARROW_ERR_ALLOC_FAILED;
	}
	if (vkEnumeratePhysicalDevices(ctx->instance, &dev_count, devs) != VK_SUCCESS) {
		free(devs);
		return MARROW_ERR_VK_DEVICE;
	}

	VkPhysicalDevice chosen = VK_NULL_HANDLE;
	uint32_t chosen_graphics = 0;
	uint32_t chosen_present = 0;
	int chosen_hw = 0;

	for (uint32_t i = 0; i < dev_count; ++i) {
		uint32_t g = 0;
		uint32_t p = 0;
		int is_hw = 0;
		if (!check_device_suitable(devs[i], ctx->surface, ctx->headless, &g, &p, &is_hw)) {
			continue;
		}
		if (chosen == VK_NULL_HANDLE || (is_hw && !chosen_hw)) {
			chosen = devs[i];
			chosen_graphics = g;
			chosen_present = p;
			chosen_hw = is_hw;
			if (chosen_hw) {
				break;
			}
		}
	}
	free(devs);

	if (chosen == VK_NULL_HANDLE) {
		return MARROW_ERR_VK_DEVICE;
	}

	ctx->physical_device = chosen;
	ctx->graphics_family = chosen_graphics;
	ctx->present_family = chosen_present;

	float priority = 1.0f;
	VkDeviceQueueCreateInfo queue_infos[2];
	memset(queue_infos, 0, sizeof(queue_infos));
	uint32_t queue_info_count = 0;

	queue_infos[queue_info_count].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue_infos[queue_info_count].queueFamilyIndex = ctx->graphics_family;
	queue_infos[queue_info_count].queueCount = 1;
	queue_infos[queue_info_count].pQueuePriorities = &priority;
	queue_info_count += 1;

	if (ctx->present_family != ctx->graphics_family) {
		queue_infos[queue_info_count].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
		queue_infos[queue_info_count].queueFamilyIndex = ctx->present_family;
		queue_infos[queue_info_count].queueCount = 1;
		queue_infos[queue_info_count].pQueuePriorities = &priority;
		queue_info_count += 1;
	}

	VkPhysicalDeviceVulkan13Features features13;
	memset(&features13, 0, sizeof(features13));
	features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
	features13.dynamicRendering = VK_TRUE;
	features13.synchronization2 = VK_TRUE;

	const char *const device_exts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

	VkDeviceCreateInfo dev_info;
	memset(&dev_info, 0, sizeof(dev_info));
	dev_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	dev_info.pNext = &features13;
	dev_info.queueCreateInfoCount = queue_info_count;
	dev_info.pQueueCreateInfos = queue_infos;
	if (!ctx->headless) {
		dev_info.enabledExtensionCount = 1;
		dev_info.ppEnabledExtensionNames = device_exts;
	}

	if (vkCreateDevice(ctx->physical_device, &dev_info, NULL, &ctx->device) != VK_SUCCESS) {
		return MARROW_ERR_VK_DEVICE;
	}

	vkGetDeviceQueue(ctx->device, ctx->graphics_family, 0, &ctx->graphics_queue);
	vkGetDeviceQueue(ctx->device, ctx->present_family, 0, &ctx->present_queue);

	VkCommandPoolCreateInfo pool_info;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool_info.queueFamilyIndex = ctx->graphics_family;
	if (vkCreateCommandPool(ctx->device, &pool_info, NULL, &ctx->command_pool) != VK_SUCCESS) {
		return MARROW_ERR_VK_DEVICE;
	}

	return MARROW_OK;
}

int32_t marrow_vk_init_context(MarrowPlatformContext *ctx, int enable_validation) {
	ctx->validation_enabled = enable_validation;
	int32_t rc = create_instance(ctx, enable_validation);
	if (rc != MARROW_OK) {
		return rc;
	}

	if (!ctx->headless) {
		if (!SDL_Vulkan_CreateSurface(ctx->window, ctx->instance, NULL, &ctx->surface)) {
			fprintf(stderr, "marrow_vk: SDL_Vulkan_CreateSurface failed: %s\n", SDL_GetError());
			return MARROW_ERR_VK_SURFACE;
		}
	}

	return select_device_and_create(ctx);
}

void marrow_vk_destroy_context(MarrowPlatformContext *ctx) {
	if (!ctx) {
		return;
	}
	if (ctx->device != VK_NULL_HANDLE) {
		vkDeviceWaitIdle(ctx->device);
	}
	marrow_vk_destroy_sync_and_commands(ctx);
	marrow_vk_destroy_target(ctx);
	if (ctx->command_pool != VK_NULL_HANDLE && ctx->device != VK_NULL_HANDLE) {
		vkDestroyCommandPool(ctx->device, ctx->command_pool, NULL);
		ctx->command_pool = VK_NULL_HANDLE;
	}
	if (ctx->device != VK_NULL_HANDLE) {
		vkDestroyDevice(ctx->device, NULL);
		ctx->device = VK_NULL_HANDLE;
	}
	if (ctx->surface != VK_NULL_HANDLE && ctx->instance != VK_NULL_HANDLE) {
		SDL_Vulkan_DestroySurface(ctx->instance, ctx->surface, NULL);
		ctx->surface = VK_NULL_HANDLE;
	}
	if (ctx->debug_messenger != VK_NULL_HANDLE && ctx->instance != VK_NULL_HANDLE) {
		PFN_vkDestroyDebugUtilsMessengerEXT destroy_fn =
			(PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
				ctx->instance, "vkDestroyDebugUtilsMessengerEXT");
		if (destroy_fn) {
			destroy_fn(ctx->instance, ctx->debug_messenger, NULL);
		}
		ctx->debug_messenger = VK_NULL_HANDLE;
	}
	if (ctx->instance != VK_NULL_HANDLE) {
		vkDestroyInstance(ctx->instance, NULL);
		ctx->instance = VK_NULL_HANDLE;
	}
}

int32_t marrow_vk_find_memory_type(
	VkPhysicalDevice physical_device,
	uint32_t type_filter,
	VkMemoryPropertyFlags properties,
	uint32_t *out_index) {
	VkPhysicalDeviceMemoryProperties mem_props;
	vkGetPhysicalDeviceMemoryProperties(physical_device, &mem_props);
	for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
		if ((type_filter & (1u << i)) &&
			(mem_props.memoryTypes[i].propertyFlags & properties) == properties) {
			*out_index = i;
			return MARROW_OK;
		}
	}
	return MARROW_ERR_VK_OFFSCREEN;
}

int32_t marrow_platform_create(const MarrowWindowDesc *desc, MarrowPlatformContext **out_ctx) {
	if (!desc || !out_ctx) {
		return MARROW_ERR_INVALID_ARG;
	}
	*out_ctx = NULL;

	if (desc->flags & MARROW_WINDOW_FLAG_SIMULATE_FAIL) {
		return MARROW_ERR_SIMULATED_FAILURE;
	}
	if (desc->width == 0 || desc->height == 0) {
		return MARROW_ERR_INVALID_ARG;
	}

	MarrowPlatformContext *ctx = (MarrowPlatformContext *)calloc(1, sizeof(MarrowPlatformContext));
	if (!ctx) {
		return MARROW_ERR_ALLOC_FAILED;
	}
	ctx->headless = (desc->flags & MARROW_WINDOW_FLAG_HEADLESS) ? 1 : 0;
	ctx->width = desc->width;
	ctx->height = desc->height;

	int enable_validation = (desc->flags & MARROW_WINDOW_FLAG_VALIDATION) ? 1 : 0;
	const char *env_val = getenv("MARROW_VK_VALIDATION");
	if (env_val && strcmp(env_val, "1") == 0) {
		enable_validation = 1;
	}

	int32_t rc = MARROW_OK;
	if (!ctx->headless) {
		rc = marrow_sdl_open_window(ctx, desc->title, desc->width, desc->height);
		if (rc != MARROW_OK) {
			free(ctx);
			return rc;
		}
	}

	rc = marrow_vk_init_context(ctx, enable_validation);
	if (rc != MARROW_OK) {
		marrow_vk_destroy_context(ctx);
		marrow_sdl_close_window(ctx);
		free(ctx);
		return rc;
	}

	rc = marrow_vk_create_target(ctx);
	if (rc != MARROW_OK) {
		marrow_vk_destroy_context(ctx);
		marrow_sdl_close_window(ctx);
		free(ctx);
		return rc;
	}

	rc = marrow_vk_create_sync_and_commands(ctx);
	if (rc != MARROW_OK) {
		marrow_vk_destroy_context(ctx);
		marrow_sdl_close_window(ctx);
		free(ctx);
		return rc;
	}

	*out_ctx = ctx;
	return MARROW_OK;
}

int32_t marrow_platform_destroy(MarrowPlatformContext *ctx) {
	if (!ctx) {
		g_last_destroy_validation_issues = 0;
		return MARROW_OK;
	}
	marrow_vk_destroy_context(ctx);
	marrow_sdl_close_window(ctx);

	uint32_t issues = ctx->validation_error_count + ctx->validation_warning_count;
	g_last_destroy_validation_issues = issues;
	free(ctx);

	return (issues > 0) ? MARROW_ERR_VK_VALIDATION_FAILED : MARROW_OK;
}

uint32_t marrow_platform_validation_error_count(const MarrowPlatformContext *ctx) {
	return ctx ? ctx->validation_error_count : 0u;
}

uint32_t marrow_platform_validation_warning_count(const MarrowPlatformContext *ctx) {
	return ctx ? ctx->validation_warning_count : 0u;
}

uint32_t marrow_platform_last_destroy_validation_issues(void) {
	return g_last_destroy_validation_issues;
}
