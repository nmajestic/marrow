#ifndef MARROW_PLATFORM_H
#define MARROW_PLATFORM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MarrowPlatformContext MarrowPlatformContext;

enum MarrowPlatformError {
	MARROW_OK = 0,
	MARROW_ERR_INVALID_ARG = 1,
	MARROW_ERR_ALLOC_FAILED = 2,
	MARROW_ERR_SDL_INIT = 3,
	MARROW_ERR_SDL_WINDOW = 4,
	MARROW_ERR_VK_INSTANCE = 5,
	MARROW_ERR_VK_VALIDATION_UNAVAILABLE = 6,
	MARROW_ERR_VK_SURFACE = 7,
	MARROW_ERR_VK_DEVICE = 8,
	MARROW_ERR_VK_SWAPCHAIN = 9,
	MARROW_ERR_VK_OFFSCREEN = 10,
	MARROW_ERR_VK_SYNC = 11,
	MARROW_ERR_VK_SUBMIT = 12,
	MARROW_ERR_VK_READBACK = 13,
	MARROW_ERR_VK_VALIDATION_FAILED = 14,
	MARROW_ERR_INVALID_STATE = 15,
	MARROW_ERR_SIMULATED_FAILURE = 16
};

enum MarrowWindowFlags {
	MARROW_WINDOW_FLAG_HEADLESS = 1u << 0,
	MARROW_WINDOW_FLAG_VALIDATION = 1u << 1,
	MARROW_WINDOW_FLAG_SIMULATE_FAIL = 1u << 2
};

typedef struct MarrowWindowDesc {
	const char *title;
	uint32_t width;
	uint32_t height;
	uint32_t flags;
} MarrowWindowDesc;

typedef struct MarrowExtent2D {
	uint32_t width;
	uint32_t height;
} MarrowExtent2D;

typedef struct MarrowClearColor {
	float r;
	float g;
	float b;
	float a;
} MarrowClearColor;

int32_t marrow_platform_create(const MarrowWindowDesc *desc, MarrowPlatformContext **out_ctx);
int32_t marrow_platform_destroy(MarrowPlatformContext *ctx);
int32_t marrow_platform_poll_events(MarrowPlatformContext *ctx);
int32_t marrow_platform_should_close(const MarrowPlatformContext *ctx);
int32_t marrow_platform_get_size(const MarrowPlatformContext *ctx, MarrowExtent2D *out_size);
int32_t marrow_platform_get_pixel_size(const MarrowPlatformContext *ctx, MarrowExtent2D *out_size);
int32_t marrow_platform_begin_clear(MarrowPlatformContext *ctx, const MarrowClearColor *color);
int32_t marrow_platform_end_frame(MarrowPlatformContext *ctx);
int32_t marrow_platform_readback_rgba(MarrowPlatformContext *ctx, uint8_t *out_rgba, uint32_t byte_len);
uint32_t marrow_platform_validation_error_count(const MarrowPlatformContext *ctx);
uint32_t marrow_platform_validation_warning_count(const MarrowPlatformContext *ctx);
uint32_t marrow_platform_last_destroy_validation_issues(void);

#ifdef __cplusplus
}
#endif

#endif
