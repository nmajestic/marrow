#include "platform_internal.h"

#include <stdio.h>

static uint32_t g_sdl_ref_count = 0;

int32_t marrow_sdl_open_window(MarrowPlatformContext *ctx, const char *title, uint32_t width, uint32_t height) {
	if (!ctx || width == 0 || height == 0) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (g_sdl_ref_count == 0) {
		if (!SDL_Init(SDL_INIT_VIDEO)) {
			fprintf(stderr, "marrow_platform: SDL_Init failed: %s\n", SDL_GetError());
			return MARROW_ERR_SDL_INIT;
		}
	}
	g_sdl_ref_count += 1;
	ctx->sdl_active = 1;

	const char *window_title = (title && title[0] != '\0') ? title : "Marrow";
	SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	ctx->window = SDL_CreateWindow(window_title, (int)width, (int)height, flags);
	if (!ctx->window) {
		fprintf(stderr, "marrow_platform: SDL_CreateWindow failed: %s\n", SDL_GetError());
		marrow_sdl_close_window(ctx);
		return MARROW_ERR_SDL_WINDOW;
	}
	return MARROW_OK;
}

void marrow_sdl_close_window(MarrowPlatformContext *ctx) {
	if (!ctx) {
		return;
	}
	if (ctx->window) {
		SDL_DestroyWindow(ctx->window);
		ctx->window = NULL;
	}
	if (ctx->sdl_active) {
		ctx->sdl_active = 0;
		if (g_sdl_ref_count > 0) {
			g_sdl_ref_count -= 1;
			if (g_sdl_ref_count == 0) {
				SDL_Quit();
			}
		}
	}
}

int32_t marrow_platform_poll_events(MarrowPlatformContext *ctx) {
	if (!ctx) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (ctx->headless) {
		return MARROW_OK;
	}

	SDL_Event ev;
	while (SDL_PollEvent(&ev)) {
		switch (ev.type) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			ctx->should_close = 1;
			break;
		case SDL_EVENT_WINDOW_RESIZED:
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			ctx->need_swapchain_recreate = 1;
			break;
		default:
			break;
		}
	}
	return MARROW_OK;
}

int32_t marrow_platform_should_close(const MarrowPlatformContext *ctx) {
	if (!ctx) {
		return 1;
	}
	return ctx->should_close ? 1 : 0;
}

int32_t marrow_platform_get_size(const MarrowPlatformContext *ctx, MarrowExtent2D *out_size) {
	if (!ctx || !out_size) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (ctx->headless) {
		out_size->width = ctx->width;
		out_size->height = ctx->height;
		return MARROW_OK;
	}
	int w = 0;
	int h = 0;
	if (!SDL_GetWindowSize(ctx->window, &w, &h)) {
		return MARROW_ERR_INVALID_STATE;
	}
	out_size->width = w > 0 ? (uint32_t)w : 0u;
	out_size->height = h > 0 ? (uint32_t)h : 0u;
	return MARROW_OK;
}

int32_t marrow_platform_get_pixel_size(const MarrowPlatformContext *ctx, MarrowExtent2D *out_size) {
	if (!ctx || !out_size) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (ctx->headless) {
		out_size->width = ctx->width;
		out_size->height = ctx->height;
		return MARROW_OK;
	}
	int w = 0;
	int h = 0;
	if (!SDL_GetWindowSizeInPixels(ctx->window, &w, &h)) {
		return MARROW_ERR_INVALID_STATE;
	}
	out_size->width = w > 0 ? (uint32_t)w : 0u;
	out_size->height = h > 0 ? (uint32_t)h : 0u;
	return MARROW_OK;
}
