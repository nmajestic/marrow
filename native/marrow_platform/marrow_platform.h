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

enum MarrowInputEventKind {
	MARROW_INPUT_NONE = 0,
	MARROW_INPUT_KEY_DOWN = 1,
	MARROW_INPUT_KEY_UP = 2,
	MARROW_INPUT_MOUSE_BUTTON_DOWN = 3,
	MARROW_INPUT_MOUSE_BUTTON_UP = 4,
	MARROW_INPUT_MOUSE_MOTION = 5,
	MARROW_INPUT_MOUSE_WHEEL = 6,
	MARROW_INPUT_WINDOW_RESIZED = 7,
	MARROW_INPUT_WINDOW_FOCUS_LOST = 8,
	MARROW_INPUT_WINDOW_FOCUS_GAINED = 9,
	MARROW_INPUT_QUIT = 10
};

enum MarrowInputFlags {
	MARROW_INPUT_FLAG_REPEAT = 1u << 0
};

enum MarrowKeyCode {
	MARROW_KEY_UNKNOWN = 0,
	MARROW_KEY_A = 1,
	MARROW_KEY_B = 2,
	MARROW_KEY_C = 3,
	MARROW_KEY_D = 4,
	MARROW_KEY_E = 5,
	MARROW_KEY_F = 6,
	MARROW_KEY_G = 7,
	MARROW_KEY_H = 8,
	MARROW_KEY_I = 9,
	MARROW_KEY_J = 10,
	MARROW_KEY_K = 11,
	MARROW_KEY_L = 12,
	MARROW_KEY_M = 13,
	MARROW_KEY_N = 14,
	MARROW_KEY_O = 15,
	MARROW_KEY_P = 16,
	MARROW_KEY_Q = 17,
	MARROW_KEY_R = 18,
	MARROW_KEY_S = 19,
	MARROW_KEY_T = 20,
	MARROW_KEY_U = 21,
	MARROW_KEY_V = 22,
	MARROW_KEY_W = 23,
	MARROW_KEY_X = 24,
	MARROW_KEY_Y = 25,
	MARROW_KEY_Z = 26,
	MARROW_KEY_DIGIT_0 = 27,
	MARROW_KEY_DIGIT_1 = 28,
	MARROW_KEY_DIGIT_2 = 29,
	MARROW_KEY_DIGIT_3 = 30,
	MARROW_KEY_DIGIT_4 = 31,
	MARROW_KEY_DIGIT_5 = 32,
	MARROW_KEY_DIGIT_6 = 33,
	MARROW_KEY_DIGIT_7 = 34,
	MARROW_KEY_DIGIT_8 = 35,
	MARROW_KEY_DIGIT_9 = 36,
	MARROW_KEY_SPACE = 37,
	MARROW_KEY_ENTER = 38,
	MARROW_KEY_ESCAPE = 39,
	MARROW_KEY_TAB = 40,
	MARROW_KEY_BACKSPACE = 41,
	MARROW_KEY_DELETE = 42,
	MARROW_KEY_LEFT = 43,
	MARROW_KEY_RIGHT = 44,
	MARROW_KEY_UP = 45,
	MARROW_KEY_DOWN = 46,
	MARROW_KEY_LEFT_SHIFT = 47,
	MARROW_KEY_RIGHT_SHIFT = 48,
	MARROW_KEY_LEFT_CTRL = 49,
	MARROW_KEY_RIGHT_CTRL = 50,
	MARROW_KEY_LEFT_ALT = 51,
	MARROW_KEY_RIGHT_ALT = 52,
	MARROW_KEY_MINUS = 53,
	MARROW_KEY_EQUALS = 54,
	MARROW_KEY_LEFT_BRACKET = 55,
	MARROW_KEY_RIGHT_BRACKET = 56,
	MARROW_KEY_F1 = 57,
	MARROW_KEY_F2 = 58,
	MARROW_KEY_F3 = 59,
	MARROW_KEY_F4 = 60,
	MARROW_KEY_F5 = 61,
	MARROW_KEY_F6 = 62,
	MARROW_KEY_F7 = 63,
	MARROW_KEY_F8 = 64,
	MARROW_KEY_F9 = 65,
	MARROW_KEY_F10 = 66,
	MARROW_KEY_F11 = 67,
	MARROW_KEY_F12 = 68
};

enum MarrowMouseButton {
	MARROW_MOUSE_BUTTON_UNKNOWN = 0,
	MARROW_MOUSE_BUTTON_LEFT = 1,
	MARROW_MOUSE_BUTTON_RIGHT = 2,
	MARROW_MOUSE_BUTTON_MIDDLE = 3,
	MARROW_MOUSE_BUTTON_X1 = 4,
	MARROW_MOUSE_BUTTON_X2 = 5
};

/*
 * Canonical input event payload (exact 32 bytes):
 * - KEY_DOWN / KEY_UP: code = MarrowKeyCode, modifiers = SDL mod mask, flags = MARROW_INPUT_FLAG_REPEAT if repeated
 * - MOUSE_BUTTON_DOWN / UP: code = MarrowMouseButton, flags = click count, x/y = cursor position
 * - MOUSE_MOTION: x/y = cursor position, dx/dy = relative motion delta
 * - MOUSE_WHEEL: dx/dy = normalized scroll delta (flipped direction already negated), x/y = cursor position
 * - WINDOW_RESIZED: code = logical width, modifiers = logical height, x = (float)pixel width, y = (float)pixel height
 * - WINDOW_FOCUS_LOST / WINDOW_FOCUS_GAINED / QUIT: kind only
 */
typedef struct MarrowRawInputEvent {
	uint32_t kind;
	uint32_t code;
	uint32_t modifiers;
	uint32_t flags;
	float x;
	float y;
	float dx;
	float dy;
} MarrowRawInputEvent;

int32_t marrow_platform_create(const MarrowWindowDesc *desc, MarrowPlatformContext **out_ctx);
int32_t marrow_platform_destroy(MarrowPlatformContext *ctx);
int32_t marrow_platform_poll_events(MarrowPlatformContext *ctx);
int32_t marrow_platform_pop_event(MarrowPlatformContext *ctx, MarrowRawInputEvent *out_event);
uint32_t marrow_platform_pending_event_count(const MarrowPlatformContext *ctx);
uint32_t marrow_platform_dropped_event_count(const MarrowPlatformContext *ctx);
void marrow_platform_request_close(MarrowPlatformContext *ctx);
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
