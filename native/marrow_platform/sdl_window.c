#include "platform_internal.h"

#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(MarrowRawInputEvent) == 32, "MarrowRawInputEvent must be 32 bytes");

static uint32_t g_sdl_ref_count = 0;

static void marrow_input_ring_push(MarrowPlatformContext *ctx, const MarrowRawInputEvent *ev) {
	if (!ctx || !ev) {
		return;
	}
	if (ctx->input_count == MARROW_INPUT_RING_CAPACITY) {
		ctx->input_head = (ctx->input_head + 1u) % MARROW_INPUT_RING_CAPACITY;
		ctx->input_count -= 1u;
		ctx->input_dropped += 1u;
	}
	uint32_t tail = (ctx->input_head + ctx->input_count) % MARROW_INPUT_RING_CAPACITY;
	ctx->input_ring[tail] = *ev;
	ctx->input_count += 1u;
}

static uint32_t marrow_translate_scancode(SDL_Scancode sc) {
	switch (sc) {
	case SDL_SCANCODE_A: return MARROW_KEY_A;
	case SDL_SCANCODE_B: return MARROW_KEY_B;
	case SDL_SCANCODE_C: return MARROW_KEY_C;
	case SDL_SCANCODE_D: return MARROW_KEY_D;
	case SDL_SCANCODE_E: return MARROW_KEY_E;
	case SDL_SCANCODE_F: return MARROW_KEY_F;
	case SDL_SCANCODE_G: return MARROW_KEY_G;
	case SDL_SCANCODE_H: return MARROW_KEY_H;
	case SDL_SCANCODE_I: return MARROW_KEY_I;
	case SDL_SCANCODE_J: return MARROW_KEY_J;
	case SDL_SCANCODE_K: return MARROW_KEY_K;
	case SDL_SCANCODE_L: return MARROW_KEY_L;
	case SDL_SCANCODE_M: return MARROW_KEY_M;
	case SDL_SCANCODE_N: return MARROW_KEY_N;
	case SDL_SCANCODE_O: return MARROW_KEY_O;
	case SDL_SCANCODE_P: return MARROW_KEY_P;
	case SDL_SCANCODE_Q: return MARROW_KEY_Q;
	case SDL_SCANCODE_R: return MARROW_KEY_R;
	case SDL_SCANCODE_S: return MARROW_KEY_S;
	case SDL_SCANCODE_T: return MARROW_KEY_T;
	case SDL_SCANCODE_U: return MARROW_KEY_U;
	case SDL_SCANCODE_V: return MARROW_KEY_V;
	case SDL_SCANCODE_W: return MARROW_KEY_W;
	case SDL_SCANCODE_X: return MARROW_KEY_X;
	case SDL_SCANCODE_Y: return MARROW_KEY_Y;
	case SDL_SCANCODE_Z: return MARROW_KEY_Z;
	case SDL_SCANCODE_0: return MARROW_KEY_DIGIT_0;
	case SDL_SCANCODE_1: return MARROW_KEY_DIGIT_1;
	case SDL_SCANCODE_2: return MARROW_KEY_DIGIT_2;
	case SDL_SCANCODE_3: return MARROW_KEY_DIGIT_3;
	case SDL_SCANCODE_4: return MARROW_KEY_DIGIT_4;
	case SDL_SCANCODE_5: return MARROW_KEY_DIGIT_5;
	case SDL_SCANCODE_6: return MARROW_KEY_DIGIT_6;
	case SDL_SCANCODE_7: return MARROW_KEY_DIGIT_7;
	case SDL_SCANCODE_8: return MARROW_KEY_DIGIT_8;
	case SDL_SCANCODE_9: return MARROW_KEY_DIGIT_9;
	case SDL_SCANCODE_SPACE: return MARROW_KEY_SPACE;
	case SDL_SCANCODE_RETURN: return MARROW_KEY_ENTER;
	case SDL_SCANCODE_ESCAPE: return MARROW_KEY_ESCAPE;
	case SDL_SCANCODE_TAB: return MARROW_KEY_TAB;
	case SDL_SCANCODE_BACKSPACE: return MARROW_KEY_BACKSPACE;
	case SDL_SCANCODE_DELETE: return MARROW_KEY_DELETE;
	case SDL_SCANCODE_LEFT: return MARROW_KEY_LEFT;
	case SDL_SCANCODE_RIGHT: return MARROW_KEY_RIGHT;
	case SDL_SCANCODE_UP: return MARROW_KEY_UP;
	case SDL_SCANCODE_DOWN: return MARROW_KEY_DOWN;
	case SDL_SCANCODE_LSHIFT: return MARROW_KEY_LEFT_SHIFT;
	case SDL_SCANCODE_RSHIFT: return MARROW_KEY_RIGHT_SHIFT;
	case SDL_SCANCODE_LCTRL: return MARROW_KEY_LEFT_CTRL;
	case SDL_SCANCODE_RCTRL: return MARROW_KEY_RIGHT_CTRL;
	case SDL_SCANCODE_LALT: return MARROW_KEY_LEFT_ALT;
	case SDL_SCANCODE_RALT: return MARROW_KEY_RIGHT_ALT;
	case SDL_SCANCODE_MINUS: return MARROW_KEY_MINUS;
	case SDL_SCANCODE_EQUALS: return MARROW_KEY_EQUALS;
	case SDL_SCANCODE_LEFTBRACKET: return MARROW_KEY_LEFT_BRACKET;
	case SDL_SCANCODE_RIGHTBRACKET: return MARROW_KEY_RIGHT_BRACKET;
	case SDL_SCANCODE_F1: return MARROW_KEY_F1;
	case SDL_SCANCODE_F2: return MARROW_KEY_F2;
	case SDL_SCANCODE_F3: return MARROW_KEY_F3;
	case SDL_SCANCODE_F4: return MARROW_KEY_F4;
	case SDL_SCANCODE_F5: return MARROW_KEY_F5;
	case SDL_SCANCODE_F6: return MARROW_KEY_F6;
	case SDL_SCANCODE_F7: return MARROW_KEY_F7;
	case SDL_SCANCODE_F8: return MARROW_KEY_F8;
	case SDL_SCANCODE_F9: return MARROW_KEY_F9;
	case SDL_SCANCODE_F10: return MARROW_KEY_F10;
	case SDL_SCANCODE_F11: return MARROW_KEY_F11;
	case SDL_SCANCODE_F12: return MARROW_KEY_F12;
	default: return MARROW_KEY_UNKNOWN;
	}
}

static uint32_t marrow_translate_mouse_button(uint8_t button) {
	switch (button) {
	case SDL_BUTTON_LEFT: return MARROW_MOUSE_BUTTON_LEFT;
	case SDL_BUTTON_RIGHT: return MARROW_MOUSE_BUTTON_RIGHT;
	case SDL_BUTTON_MIDDLE: return MARROW_MOUSE_BUTTON_MIDDLE;
	case SDL_BUTTON_X1: return MARROW_MOUSE_BUTTON_X1;
	case SDL_BUTTON_X2: return MARROW_MOUSE_BUTTON_X2;
	default: return MARROW_MOUSE_BUTTON_UNKNOWN;
	}
}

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
		MarrowRawInputEvent raw;
		memset(&raw, 0, sizeof(raw));

		switch (ev.type) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			ctx->should_close = 1;
			raw.kind = MARROW_INPUT_QUIT;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_WINDOW_RESIZED:
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
			ctx->need_swapchain_recreate = 1;
			int lw = 0;
			int lh = 0;
			int pw = 0;
			int ph = 0;
			if (ctx->window) {
				SDL_GetWindowSize(ctx->window, &lw, &lh);
				SDL_GetWindowSizeInPixels(ctx->window, &pw, &ph);
			}
			uint32_t logical_w = lw > 0 ? (uint32_t)lw : 0u;
			uint32_t logical_h = lh > 0 ? (uint32_t)lh : 0u;
			uint32_t pixel_w = pw > 0 ? (uint32_t)pw : 0u;
			uint32_t pixel_h = ph > 0 ? (uint32_t)ph : 0u;
			raw.kind = MARROW_INPUT_WINDOW_RESIZED;
			raw.code = logical_w;
			raw.modifiers = logical_h;
			raw.x = (float)pixel_w;
			raw.y = (float)pixel_h;
			marrow_input_ring_push(ctx, &raw);
			break;
		}
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			raw.kind = MARROW_INPUT_WINDOW_FOCUS_LOST;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			raw.kind = MARROW_INPUT_WINDOW_FOCUS_GAINED;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_KEY_DOWN:
			raw.kind = MARROW_INPUT_KEY_DOWN;
			raw.code = marrow_translate_scancode(ev.key.scancode);
			raw.modifiers = (uint32_t)ev.key.mod;
			raw.flags = ev.key.repeat ? MARROW_INPUT_FLAG_REPEAT : 0u;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_KEY_UP:
			raw.kind = MARROW_INPUT_KEY_UP;
			raw.code = marrow_translate_scancode(ev.key.scancode);
			raw.modifiers = (uint32_t)ev.key.mod;
			raw.flags = 0u;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			raw.kind = MARROW_INPUT_MOUSE_BUTTON_DOWN;
			raw.code = marrow_translate_mouse_button(ev.button.button);
			raw.flags = (uint32_t)ev.button.clicks;
			raw.x = ev.button.x;
			raw.y = ev.button.y;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_MOUSE_BUTTON_UP:
			raw.kind = MARROW_INPUT_MOUSE_BUTTON_UP;
			raw.code = marrow_translate_mouse_button(ev.button.button);
			raw.flags = (uint32_t)ev.button.clicks;
			raw.x = ev.button.x;
			raw.y = ev.button.y;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_MOUSE_MOTION:
			raw.kind = MARROW_INPUT_MOUSE_MOTION;
			raw.x = ev.motion.x;
			raw.y = ev.motion.y;
			raw.dx = ev.motion.xrel;
			raw.dy = ev.motion.yrel;
			marrow_input_ring_push(ctx, &raw);
			break;
		case SDL_EVENT_MOUSE_WHEEL: {
			float wx = ev.wheel.x;
			float wy = ev.wheel.y;
			if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
				wx = -wx;
				wy = -wy;
			}
			raw.kind = MARROW_INPUT_MOUSE_WHEEL;
			raw.x = ev.wheel.mouse_x;
			raw.y = ev.wheel.mouse_y;
			raw.dx = wx;
			raw.dy = wy;
			marrow_input_ring_push(ctx, &raw);
			break;
		}
		default:
			break;
		}
	}
	return MARROW_OK;
}

int32_t marrow_platform_pop_event(MarrowPlatformContext *ctx, MarrowRawInputEvent *out_event) {
	if (!ctx || !out_event) {
		return MARROW_ERR_INVALID_ARG;
	}
	if (ctx->input_count == 0u) {
		memset(out_event, 0, sizeof(*out_event));
		out_event->kind = MARROW_INPUT_NONE;
		return MARROW_OK;
	}
	*out_event = ctx->input_ring[ctx->input_head];
	ctx->input_head = (ctx->input_head + 1u) % MARROW_INPUT_RING_CAPACITY;
	ctx->input_count -= 1u;
	return MARROW_OK;
}

uint32_t marrow_platform_pending_event_count(const MarrowPlatformContext *ctx) {
	return ctx ? ctx->input_count : 0u;
}

uint32_t marrow_platform_dropped_event_count(const MarrowPlatformContext *ctx) {
	return ctx ? ctx->input_dropped : 0u;
}

void marrow_platform_request_close(MarrowPlatformContext *ctx) {
	if (!ctx) {
		return;
	}
	ctx->should_close = 1;
	MarrowRawInputEvent raw;
	memset(&raw, 0, sizeof(raw));
	raw.kind = MARROW_INPUT_QUIT;
	marrow_input_ring_push(ctx, &raw);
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
