/* Controller-mode and on-screen-message regression using generated assets.
 * Build: cmake --build build --target controller-options-test
 * Run: build/controller-options-test
 */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "libretro.h"
#include "psx.h"

#define CHECK(test, message) do { if (!(test)) { fprintf(stderr, "FAIL: %s\n", message); exit(1); } } while (0)

static char folder[] = "/tmp/arq_psx-controller-options-XXXXXX";
static const struct retro_core_option_v2_definition* definitions;
static const char* selected = "Auto";
static const char* crop = "0";
static bool updated;
static unsigned openLoads;
static const char* startAnalog = "Off";
static const char* comboTiming = "On";
static const char* region = "Auto";
static bool comboHeld;
static unsigned messages;
static char lastMessage[256];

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
		if (!strcmp(variable->key, "arq_psx_analog_start")) variable->value = startAnalog;
		else if (!strcmp(variable->key, "arq_psx_analog_combo")) variable->value = comboTiming;
		else if (!strcmp(variable->key, "arq_psx_region")) variable->value = region;
		else if (!strcmp(variable->key, "arq_psx_stick_calibration")) variable->value = "Off";
		else if (!strcmp(variable->key, "arq_psx_bios")) variable->value = selected;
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
		return true;
	case RETRO_ENVIRONMENT_SET_MESSAGE:
		snprintf(lastMessage, sizeof lastMessage, "%s", ((struct retro_message*) data)->msg);
		messages++;
		return true;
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
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
	if (port) return 0;
	if (device == RETRO_DEVICE_JOYPAD) return comboHeld && (id == RETRO_DEVICE_ID_JOYPAD_L3 || id == RETRO_DEVICE_ID_JOYPAD_R3);
	if (device == RETRO_DEVICE_ANALOG) return index == RETRO_DEVICE_INDEX_ANALOG_LEFT ? (id ? -32768 : 32767) : (id ? 32767 : -32768);
	return 0;
}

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

static struct Psx* core(void) {
	return (struct Psx*) ((uint8_t*) retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) - offsetof(struct Psx, ram));
}

static void transfer(const uint8_t* request, uint8_t* reply, unsigned size) {
	struct Psx* p = core();
	sioWrite(p, 0x1f80104a, 0, 2);
	sioWrite(p, 0x1f801048, 0x0d, 2);
	sioWrite(p, 0x1f80104e, 0x88, 2);
	sioWrite(p, 0x1f80104a, 3, 2);
	for (unsigned i = 0; i < size; i++) {
		sioWrite(p, 0x1f801040, request[i], 1);
		p->cycles += 2000;
		sioRun(p);
		CHECK(sioRead(p, 0x1f801044, 4) & 2, "controller serial reply is available");
		reply[i] = (uint8_t) sioRead(p, 0x1f801040, 1);
	}
	sioWrite(p, 0x1f80104a, 0, 2);
}

static uint8_t pollPad(void) {
	const uint8_t request[9] = { 1, 0x42 };
	uint8_t reply[9];
	transfer(request, reply, sizeof reply);
	if (reply[1] == 0x73) {
		CHECK(reply[5] == 0 && reply[6] == 255 && reply[7] == 255 && reply[8] == 0, "both sticks reach the game in right/left, X/Y order");
	}
	return reply[1];
}

static void frames(unsigned count) { while (count--) retro_run(); }

static void gameMode(bool analog, bool locked) {
	uint8_t request[9] = { 1, 0x43, 0, 1 };
	uint8_t reply[9];
	transfer(request, reply, sizeof reply);
	CHECK(core()->sio.pad[0].config, "game enters DualShock configuration mode");
	request[1] = 0x44; request[3] = analog; request[4] = locked ? 3 : 2;
	transfer(request, reply, sizeof reply);
	request[1] = 0x43; request[3] = request[4] = 0;
	transfer(request, reply, sizeof reply);
}

int main(void) {
	setenv("PSX_GPU_THREAD", "0", 1);
	CHECK(mkdtemp(folder), "create generated test asset folder");
	makeBios("scph5501.bin", 0x55015501);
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
	const unsigned dualshock = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0);
	const unsigned dualanalog = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 3);
	const unsigned digital = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 4);
	for (const struct retro_core_option_v2_definition* d = definitions; d && d->key; d++) {
		if (!strcmp(d->key, "arq_psx_analog_start")) CHECK(!strcmp(d->default_value, "Off"), "DualShock's advertised startup default is Digital");
	}
	retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
	CHECK(retro_load_game(&game), "load generated test content");
	frames(1);
	CHECK(core()->sio.pad[0].dualShock, "the frontend's default RetroPad selects a DualShock");
	CHECK(pollPad() == 0x41, "Starts in Analog Off boots a digital-mode DualShock");
	startAnalog = "On";
	retro_set_controller_port_device(0, digital);
	frames(1);
	CHECK(!core()->sio.pad[0].dualShock && pollPad() == 0x41, "the original PlayStation controller remains explicitly selectable");
	retro_set_controller_port_device(0, dualshock);
	frames(1);
	CHECK(pollPad() == 0x73, "selecting DualShock live applies its analog-start option");
	CHECK(strstr(lastMessage, "DualShock Analog mode"), "live selection displays its actual mode");
	unsigned before = messages;
	frames(5);
	CHECK(messages == before, "unchanged modes do not repeat messages");
	comboHeld = true;
	frames(1);
	CHECK(pollPad() == 0x41, "Analog button changes the game's poll ID on the first frame");
	CHECK(messages == before + 1 && strstr(lastMessage, "DualShock Digital mode"), "digital switch message appears once");
	frames(120);
	CHECK(messages == before + 1, "holding the combo does not repeatedly switch or notify");
	comboHeld = false; frames(1);
	comboHeld = true; frames(1);
	CHECK(pollPad() == 0x73 && strstr(lastMessage, "DualShock Analog mode"), "released and pressed combo restores analog sticks and message");
	comboHeld = false; frames(1);
	comboTiming = "Hold 1 second";
	before = messages;
	comboHeld = true; frames(59);
	CHECK(pollPad() == 0x73 && messages == before, "optional NTSC hold waits one second");
	frames(1);
	CHECK(pollPad() == 0x41 && messages == before + 1, "NTSC hold switches on frame 60");
	frames(120);
	CHECK(messages == before + 1, "holding past the delay does not repeat the toggle");
	comboHeld = false; frames(1);
	comboHeld = true; frames(60);
	CHECK(pollPad() == 0x73, "released hold can toggle back to analog");
	comboHeld = false; frames(1);
	comboTiming = "Off";
	before = messages;
	comboHeld = true; frames(120);
	CHECK(pollPad() == 0x73 && messages == before, "Off disables the combo");
	comboHeld = false; frames(1);
	comboTiming = "On";
	gameMode(false, true);
	frames(1);
	CHECK(pollPad() == 0x41 && strstr(lastMessage, "DualShock Digital mode"), "game-command mode changes are reported");
	before = messages;
	comboHeld = true; frames(1);
	CHECK(pollPad() == 0x41 && core()->sio.pad[0].analogLocked, "Analog button respects a game lock");
	CHECK(messages == before + 1 && strstr(lastMessage, "locked in Digital mode by game"), "locked mode is explained on screen");
	frames(20);
	CHECK(messages == before + 1, "lock warning appears once per combo press");
	retro_set_controller_port_device(0, dualshock);
	CHECK(core()->sio.pad[0].analogLocked, "reapplying the same controller does not bypass a game lock");
	comboHeld = false; frames(1);
	retro_set_controller_port_device(0, dualanalog);
	frames(1);
	CHECK(pollPad() == 0x73 && strstr(lastMessage, "Dual Analog Analog mode"), "Dual Analog remains distinct and supplies stick bytes");
	retro_set_controller_port_device(0, dualshock);
	frames(1);
	CHECK(pollPad() == 0x73 && !core()->sio.pad[0].analogLocked && !core()->sio.pad[0].config, "a newly connected DualShock forgets the old controller's lock/configuration");
	before = messages;
	sioWrite(core(), 0x1f80104a, 3, 2);
	comboHeld = true; frames(1);
	CHECK(core()->sio.pad[0].analogMode && messages == before, "a busy controller defers the Analog button and its message");
	sioWrite(core(), 0x1f80104a, 0, 2);
	frames(1);
	CHECK(pollPad() == 0x41 && messages == before + 1 && strstr(lastMessage, "DualShock Digital mode"), "deferred switch is reported when its serial transaction ends");
	comboHeld = false; frames(1);
	retro_unload_game();
	startAnalog = "Off";
	region = "PAL";
	CHECK(retro_load_game(&game), "reload generated content");
	frames(1);
	CHECK(pollPad() == 0x41 && strstr(lastMessage, "DualShock Digital mode"), "mode tracking resets on content reload");
	comboTiming = "Hold 1 second";
	before = messages;
	comboHeld = true; frames(49);
	CHECK(pollPad() == 0x41 && messages == before, "optional PAL hold waits one second");
	frames(1);
	CHECK(pollPad() == 0x73 && messages == before + 1, "PAL hold switches on frame 50");
	retro_unload_game();
	retro_deinit();
	const char* files[] = { "scph5501.bin", "test.exe" };
	for (unsigned i = 0; i < sizeof files / sizeof *files; i++) {
		snprintf(path, sizeof path, "%s/%s", folder, files[i]); unlink(path);
	}
	snprintf(path, sizeof path, "%s/arqPSX/cache", folder); rmdir(path);
	snprintf(path, sizeof path, "%s/arqPSX", folder); rmdir(path);
	rmdir(folder);
	puts("PASS: live DualShock selection, serial stick bytes, analog/digital messages, game lock, held-combo debounce, and reload");
	return 0;
}
