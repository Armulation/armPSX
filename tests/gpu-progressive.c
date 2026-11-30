/* Presentation options must not change emulated GPU command timing.
 * Build: cmake --build build --target gpu-progressive-test
 * Run: build/gpu-progressive-test
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include "psx.h"

struct Result { int time; uint64_t vram; unsigned pixels; };

static struct Result draw(unsigned displayMode, bool drawDisplayed, bool progressive, unsigned primitive) {
	struct Psx* p = psxCreate();
	p->mode = MODE_EXACT;
	p->gpu.progressive = progressive;
	psxReset(p);
	gpuWrite(p, 4, 0x08000000 | displayMode);
	gpuGp0(p, 0xE1000000 | (drawDisplayed ? 0x400 : 0));
	gpuGp0(p, 0xE3000000);
	gpuGp0(p, 0xE407FFFF);
	// Let the setup commands leave the FIFO, as CPU register writes would.
	p->cycles += 100;
	gpuRun(p);
	const uint32_t xy[] = { 32 | 32 << 16, 256 | 32 << 16, 32 | 256 << 16 };
	uint32_t command[6];
	unsigned count;
	if (primitive == 0x30) {
		uint32_t words[] = { 0x300000FF, xy[0], 0x0000FF00, xy[1], 0x00FF0000, xy[2] };
		for (unsigned i = 0; i < 6; i++) command[i] = words[i];
		count = 6;
	} else {
		command[0] = primitive << 24 | 255;
		for (unsigned i = 0; i < 3; i++) command[i + 1] = xy[i];
		count = 4;
	}
	gpuGp0Words(p, command, count);
	struct Result result = { p->gpu.drawTime, 0xcbf29ce484222325ull, 0 };
	const uint16_t* pixels = gpuVram(p);
	for (unsigned i = 0; i < 1024 * 512; i++) {
		result.vram = (result.vram ^ pixels[i]) * 0x100000001b3ull;
		result.pixels += (pixels[i] & 0x7fff) != 0;
	}
	gpuFree(p);
	spuFree(p);
	jitFree(p);
	psxDestroy(p);
	return result;
}

// Distinct field colors expose weaving into the progressive picture. Exact must
// duplicate the current field; the native and Fast presentations keep both rows.
static bool scanout(int mode, bool progressive, bool picture565) {
	struct Psx* p = psxCreate();
	p->mode = mode;
	p->picture565 = picture565;
	p->gpu.progressive = progressive;
	psxReset(p);
	for (unsigned y = 0; y < 512; y++) {
		for (unsigned x = 0; x < 1024; x++) p->gpu.vram[y * 1024 + x] = y & 1 ? 0x03e0 : 0x001f;
	}
	gpuWrite(p, 4, 0x08000027);
	gpuWrite(p, 4, 0x03000000);
	gpuWrite(p, 4, 0x05000000);
	gpuWrite(p, 4, 0x06000000 | 608 | 3168 << 12);
	gpuWrite(p, 4, 0x07000000 | 16 | 256 << 10);
	bool ok = true;
	for (unsigned field = 0; field < 3; field++) {
		p->gpu.frameDone = false;
		unsigned steps = 0;
		while (!p->gpu.frameDone && steps++ < 1000) {
			p->cycles += 1000;
			gpuRun(p);
		}
		// Native interlace needs its first two fields before both rows exist.
		if (!field && p->gpu.frameDone) continue;
		int width, height, pitch;
		const uint8_t* frame = gpuPicture(p, &width, &height, &pitch);
		unsigned y = 100, x = (unsigned) width / 2;
		uint32_t a = picture565 ? ((const uint16_t*) (frame + y * pitch))[x] : ((const uint32_t*) (frame + y * pitch))[x];
		uint32_t b = picture565 ? ((const uint16_t*) (frame + (y + 1) * pitch))[x] : ((const uint32_t*) (frame + (y + 1) * pitch))[x];
		bool duplicate = mode == MODE_EXACT && progressive;
		if (!p->gpu.frameDone || height != 480 || !a || !b || (a == b) != duplicate) {
			fprintf(stderr, "FAIL: scanout mode %d progressive %u RGB565 %u field %u: %dx%d colors %x/%x\n",
			        mode, progressive, picture565, field, width, height, a, b);
			ok = false;
			break;
		}
	}
	gpuFree(p);
	spuFree(p);
	jitFree(p);
	psxDestroy(p);
	return ok;
}

int main(void) {
	setenv("PSX_JIT", "0", 1);
	setenv("PSX_GPU_THREAD", "0", 1);
	const unsigned modes[] = { 0x03, 0x27 };
	const unsigned primitives[] = { 0x20, 0x22, 0x30 };
	unsigned cases = 0;
	for (unsigned m = 0; m < 2; m++) {
		for (unsigned displayed = 0; displayed < 2; displayed++) {
			for (unsigned prim = 0; prim < 3; prim++) {
				struct Result normal = draw(modes[m], displayed, false, primitives[prim]);
				struct Result progressive = draw(modes[m], displayed, true, primitives[prim]);
				if (normal.time >= 0 || !normal.pixels || normal.time != progressive.time || normal.vram != progressive.vram) {
					fprintf(stderr, "FAIL: mode %02x drawDisplayed %u primitive %02x: native time %d pixels %u VRAM %llx, progressive time %d pixels %u VRAM %llx\n",
					        modes[m], displayed, primitives[prim], normal.time, normal.pixels, (unsigned long long) normal.vram,
					        progressive.time, progressive.pixels, (unsigned long long) progressive.vram);
					return 1;
				}
				cases++;
			}
		}
	}
	printf("PASS: Exact progressive presentation preserves GPU timing and VRAM in %u primitive/display cases\n", cases);
	for (unsigned rgb565 = 0; rgb565 < 2; rgb565++) {
		if (!scanout(MODE_EXACT, true, rgb565) || !scanout(MODE_EXACT, false, rgb565) || !scanout(MODE_FAST, true, rgb565)) return 1;
	}
	puts("PASS: progressive scanout duplicates Exact fields in XRGB8888 and RGB565; native and Fast controls retain both fields");
	return 0;
}
