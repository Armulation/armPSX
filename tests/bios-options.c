/* Live BIOS option regression, using synthetic ROMs and the public libretro API.
 * Build: cmake --build build --target bios-options-test
 * Run: build/bios-options-test
 */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "libretro.h"

#define CHECK(test, message) do { if (!(test)) { fprintf(stderr, "FAIL: %s\n", message); exit(1); } } while (0)

static char folder[] = "/tmp/arq_psx-bios-options-XXXXXX";
static const struct retro_core_option_v2_definition* definitions;
static const char* selected = "Auto";
static const char* crop = "0";
static bool updated;
static unsigned openLoads;

static void logging(enum retro_log_level level, const char* fmt, ...) {
	char line[8192];
	va_list args;
	va_start(args, fmt);
	vsnprintf(line, sizeof line, fmt, args);
	va_end(args);
	if (strstr(line, "arqPSX: open BIOS")) openLoads++;
}

static bool environment(unsigned command, void* data) {
	switch (command) {
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
		*(unsigned*) data = 2;
		return true;
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
		definitions = ((const struct retro_core_options_v2*) data)->definitions;
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback*) data)->log = logging;
		return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char**) data = folder;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable* variable = data;
		if (!strcmp(variable->key, "arq_psx_bios")) variable->value = selected;
		else if (!strcmp(variable->key, "arq_psx_crop_top")) variable->value = crop;
		else if (!strcmp(variable->key, "arq_psx_card1")) variable->value = "Libretro save";
		else {
			variable->value = NULL;
			for (const struct retro_core_option_v2_definition* d = definitions; d && d->key; d++) {
				if (!strcmp(variable->key, d->key)) {
					variable->value = d->default_value;
					break;
				}
			}
		}
		return variable->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool*) data = updated;
		updated = false;
		return true;
	case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
		*(int*) data = 3;
		return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*(bool*) data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
	case RETRO_ENVIRONMENT_SET_MESSAGE:
	case RETRO_ENVIRONMENT_SET_ROTATION:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
		return true;
	default:
		return false;
	}
}

static void video(const void* data, unsigned width, unsigned height, size_t pitch) {}
static size_t audio(const int16_t* data, size_t frames) { return frames; }
static void poll(void) {}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) { return 0; }

static void writeFile(const char* name, const void* data, size_t size) {
	char path[4096];
	snprintf(path, sizeof path, "%s/%s", folder, name);
	FILE* stream = fopen(path, "wb");
	CHECK(stream, "create synthetic test asset");
	CHECK(fwrite(data, 1, size, stream) == size, "write synthetic test asset");
	CHECK(!fclose(stream), "close synthetic test asset");
}

static void makeBios(const char* name, uint32_t marker) {
	uint32_t* image = calloc(1, 512 * 1024);
	CHECK(image, "allocate synthetic BIOS");
	image[0] = 0x3c088001;                  /* lui t0,0x8001 */
	image[1] = 0x3c090000 | (marker >> 16); /* lui t1,marker_hi */
	image[2] = 0x35290000 | (marker & 65535);/* ori t1,t1,marker_lo */
	image[3] = 0xad090000;                  /* sw t1,0(t0) */
	image[4] = 0x0bf00004;                  /* j 0xbfc00010 */
	writeFile(name, image, 512 * 1024);
	free(image);
}

static uint32_t marker(void) {
	uint32_t value;
	memcpy(&value, (uint8_t*) retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) + 0x10000, 4);
	return value;
}

int main(void) {
	CHECK(mkdtemp(folder), "create temporary test directory");
	makeBios("scph5501.bin", 0x55015501);
	makeBios("scph5502.bin", 0x55025502);
	uint8_t exe[2048] = "PS-X EXE";
	writeFile("test.exe", exe, sizeof exe);
	retro_set_environment(environment);
	retro_set_video_refresh(video);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll);
	retro_set_input_state(input);
	retro_init();
	char path[4096];
	snprintf(path, sizeof path, "%s/test.exe", folder);
	struct retro_game_info game = { path, NULL, 0, NULL };
	CHECK(retro_load_game(&game), "load test content");
	retro_run();
	CHECK(marker() == 0x55015501, "Auto boots the region BIOS");
	uint8_t* ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
	uint8_t* card = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
	CHECK(ram && card, "RAM and memory card exposed");
	card[0x4000] = 0x73;
	ram[0x170000] = 0x39;
	crop = "1";
	updated = true;
	retro_run();
	CHECK(ram[0x170000] == 0x39, "unrelated options do not restart the game");
	selected = "scph5502.bin";
	updated = true;
	retro_run();
	CHECK(marker() == 0x55025502, "BIOS selection applies on the next frame, including JIT invalidation");
	CHECK(ram[0x170000] == 0, "BIOS selection restarts the game");
	CHECK(card[0x4000] == 0x73, "BIOS switch preserves memory-card data");
	ram[0x170000] = 0x51;
	updated = true;
	retro_run();
	CHECK(ram[0x170000] == 0x51, "unchanged BIOS does not cause repeated resets");
	selected = "Open BIOS";
	updated = true;
	retro_run();
	CHECK(openLoads == 1, "Open BIOS is loaded immediately");
	CHECK(marker() != 0x55025502, "old retail BIOS code is not still running");
	CHECK(ram[0x170000] == 0, "Open BIOS selection restarts immediately");
	CHECK(card[0x4000] == 0x73, "Open BIOS switch preserves memory-card data");
	selected = "Auto";
	updated = true;
	retro_run();
	CHECK(marker() == 0x55015501, "switching back to Auto immediately boots the region BIOS");
	CHECK(card[0x4000] == 0x73, "returning to Auto preserves memory-card data");
	retro_unload_game();
	selected = "Open BIOS";
	CHECK(retro_load_game(&game), "load a second game without stale BIOS-option state");
	CHECK(openLoads == 2, "a new game loads its selected BIOS");
	selected = "Auto";
	updated = true;
	retro_run();
	CHECK(marker() == 0x55015501, "live switching still works after unloading and loading content");
	retro_unload_game();
	retro_deinit();
	const char* files[] = { "scph5501.bin", "scph5502.bin", "test.exe" };
	for (unsigned i = 0; i < sizeof files / sizeof *files; i++) {
		snprintf(path, sizeof path, "%s/%s", folder, files[i]);
		unlink(path);
	}
	/* The core may create its empty cache directories in the system folder. */
	snprintf(path, sizeof path, "%s/arqPSX/cache", folder); rmdir(path);
	snprintf(path, sizeof path, "%s/arqPSX", folder); rmdir(path);
	rmdir(folder);
	puts("PASS: live BIOS switching, reset boundaries, JIT invalidation, memory-card preservation, and reload");
	return 0;
}
