/* Real standalone Vulkan frontend + core, generated content only.
	* Checks GPU frames, scaling, orientation/colors, repeated unload and GL switching.
	*/
#define _GNU_SOURCE
#define discs coreDiscs
#define optionSet coreOptionSet
#define options coreOptions
#define categories coreCategories
#include "../libretro/libretro.c"
#undef discs
#undef optionSet
#undef options
#undef categories
#include "frontend.h"
#include <stdarg.h>

struct App app;
static const struct retro_core_option_v2_definition* definitions;
static const char* renderer = "Vulkan";
static const char* resolution = "1x";
static char folder[] = "/tmp/armpsx-vulkan-test-XXXXXX";
static unsigned hardwareFrames, widthSeen, heightSeen;
static Uint64 readbackTicks;
static uint32_t top, bottom;
#define CHECK(test, message) do { if (!(test)) { fprintf(stderr, "FAIL: %s\n", message); exit(1); } } while (0)
void osd(const char* fmt, ...) {
	va_list args; va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args); fputc('\n', stderr);
}
static void logging(enum retro_log_level level, const char* fmt, ...) {
	va_list args; va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args);
}
static bool environment(unsigned command, void* data) {
	switch (command) {
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*) data = 2; return true;
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
		definitions = ((const struct retro_core_options_v2*) data)->definitions; return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*) data)->log = logging; return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**) data = folder; return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable* var = data;
		var->value = NULL;
		if (!strcmp(var->key, "armpsx_renderer")) var->value = renderer;
		else if (!strcmp(var->key, "armpsx_resolution")) var->value = resolution;
		else if (!strcmp(var->key, "armpsx_colors")) var->value = "16-bit";
		else if (!strcmp(var->key, "armpsx_card1") || !strcmp(var->key, "armpsx_card2")) var->value = "Off";
		else for (const struct retro_core_option_v2_definition* d = definitions; d && d->key; d++) {
			if (!strcmp(var->key, d->key)) { var->value = d->default_value; break; }
		}
		return var->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*) data = true; return true;
	case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE: *(int*) data = 3; return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*) data = false; return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: return hwAsk(data);
	case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER: return hwPreferred(data);
	case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE:
	case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT:
	case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE:
		return hwVulkanEnvironment(command, data);
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: return hwResize(&((struct retro_system_av_info*) data)->geometry);
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return true;
	default: return false;
	}
}
static void video(const void* data, unsigned width, unsigned height, size_t pitch) {
	if (data != RETRO_HW_FRAME_BUFFER_VALID) return;
	Uint64 start = SDL_GetPerformanceCounter();
	const uint32_t* pixels = hwRead(width, height);
	readbackTicks += SDL_GetPerformanceCounter() - start;
	CHECK(pixels, "read the core's hardware image");
	widthSeen = width; heightSeen = height; hardwareFrames++;
	top = pixels[(height / 4) * width + width / 2] & 0xFFFFFF;
	bottom = pixels[(height * 3 / 4) * width + width / 2] & 0xFFFFFF;
}
static size_t audioOut(const int16_t* data, size_t frames) { return frames; }
static void poll(void) {}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) { return 0; }
static void asset(const char* name, const void* data, size_t size) {
	char path[4096]; snprintf(path, sizeof path, "%s/%s", folder, name);
	FILE* file = fopen(path, "wb"); CHECK(file, "create test asset");
	CHECK(fwrite(data, 1, size, file) == size && !fclose(file), "write test asset");
}
static void draw(void) {
	gpuWrite(psx, 4, 0x08000001); // 320 pixels, non-interlaced
	gpuWrite(psx, 4, 0x03000000);
	gpuWrite(psx, 4, 0x05000000);
	gpuWrite(psx, 4, 0x06000000 | 608 | 3168 << 12);
	gpuWrite(psx, 4, 0x07000000 | 16 | 256 << 10);
	// Two colors identify byte order and which end of the image is the top.
	uint32_t red[] = { 0x020000FF, 0, 320 | 120 << 16 };
	uint32_t blue[] = { 0x02FF0000, 120 << 16, 320 | 120 << 16 };
	gpuGp0Words(psx, red, 3); gpuGp0Words(psx, blue, 3);
}
int main(void) {
	setenv("PSX_JIT", "0", 1); setenv("PSX_GPU_THREAD", "0", 1);
	CHECK(!SDL_Init(SDL_INIT_VIDEO), "initialize SDL");
	app.window = SDL_CreateWindow("Vulkan frontend test", 0, 0, 32, 32, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
	CHECK(app.window, "create hidden test window");
	app.renderer = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_ACCELERATED);
	CHECK(app.renderer && mkdtemp(folder), "create renderer and asset folder");
	uint32_t* bios = calloc(1, 512 * 1024); CHECK(bios, "allocate test BIOS");
	bios[0] = 0x0bf00000; asset("scph5501.bin", bios, 512 * 1024); free(bios);
	uint8_t exe[2048] = "PS-X EXE"; asset("test.exe", exe, sizeof exe);
	retro_set_environment(environment); retro_set_video_refresh(video); retro_set_audio_sample_batch(audioOut);
	retro_set_input_poll(poll); retro_set_input_state(input); retro_init();
	char path[4096]; snprintf(path, sizeof path, "%s/test.exe", folder);
	struct retro_game_info game = { path, NULL, 0, NULL };
	const char* scales[] = { "1x", "2x", "4x", "1x", "3x" };
	// Vulkan reload, Vulkan -> GL -> Vulkan, and live resolution changes.
	const char* renderers[] = { "Vulkan", "Vulkan", "OpenGL", "Vulkan" };
	for (unsigned cycle = 0; cycle < 4; cycle++) {
		renderer = renderers[cycle]; resolution = "1x"; optionsForget();
		CHECK(retro_load_game(&game), "load generated content");
		struct retro_system_av_info av; retro_get_system_av_info(&av);
		CHECK(hwStart(&av.geometry) && psx->gpuGl, "core starts the selected GPU renderer");
		CHECK(hwVulkanRunning() == !strcmp(renderer, "Vulkan"), "selected backend is active");
		for (unsigned i = 0; i < 5; i++) {
			resolution = scales[i]; optionsForget(); hardwareFrames = 0; readbackTicks = 0;
			unsigned frames = getenv("ARMPSX_READBACK_BENCH") ? 24 : 4;
			for (unsigned frame = 0; frame < frames; frame++) { hwBegin(); draw(); retro_run(); hwEnd(); }
			unsigned scale = (unsigned) atoi(resolution);
			fprintf(stderr, "%s %s: %ux%u top=%06x bottom=%06x readback=%.3f ms/frame\n", renderer, resolution, widthSeen, heightSeen, top, bottom,
				1000.0 * readbackTicks / SDL_GetPerformanceFrequency() / hardwareFrames);
			CHECK(hardwareFrames && widthSeen == 320 * scale && heightSeen == 240 * scale, "GPU resolution changes apply at full scale");
			CHECK((top & 0xF80000) == 0xF80000 && !(top & 0x00F8F8), "red top retains color and orientation");
			CHECK((bottom & 0x0000F8) == 0x0000F8 && !(bottom & 0xF8F800), "blue bottom retains color and orientation");
		}
		hwBegin(); retro_unload_game(); hwStop();
		CHECK(!hwRunning(), "hardware resources stop on unload");
	}
	retro_deinit(); SDL_DestroyRenderer(app.renderer); SDL_DestroyWindow(app.window); SDL_Quit();
	puts("PASS: Vulkan/GL core rendering, 1x/2x/4x/1x/3x, RGB565 negotiation, colors/orientation and repeated teardown/switching");
	return 0;
}
