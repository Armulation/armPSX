/* Copyright (c) 2026 Magnominus
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "glr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gles.h"
#include "texrep.h"

typedef unsigned GLenum;
typedef unsigned GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned GLbitfield;
typedef unsigned char GLboolean;
typedef intptr_t GLsizeiptr;

enum {
	GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE0 = 0x84C0, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_MAG_FILTER = 0x2800,
	GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803, GL_NEAREST = 0x2600, GL_CLAMP_TO_EDGE = 0x812F,
	GL_RGBA = 0x1908, GL_RGBA8 = 0x8058, GL_UNSIGNED_BYTE = 0x1401,
	GL_LINEAR = 0x2601, GL_UNSIGNED_SHORT = 0x1403, GL_SHORT = 0x1402, GL_UNSIGNED_INT = 0x1405, GL_FLOAT = 0x1406, GL_FALSE = 0, GL_FRAMEBUFFER = 0x8D40, GL_READ_FRAMEBUFFER = 0x8CA8,
	GL_DRAW_FRAMEBUFFER = 0x8CA9, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
	GL_COLOR_BUFFER_BIT = 0x4000, GL_SCISSOR_TEST = 0x0C11, GL_BLEND = 0x0BE2, GL_FUNC_ADD = 0x8006,
	GL_FUNC_REVERSE_SUBTRACT = 0x800B, GL_ZERO = 0, GL_ONE = 1, GL_DST_ALPHA = 0x0304, GL_ONE_MINUS_DST_ALPHA = 0x0305,
	GL_CONSTANT_COLOR = 0x8001, GL_ARRAY_BUFFER = 0x8892, GL_STREAM_DRAW = 0x88E0, GL_TRIANGLES = 0x0004,
	GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS = 0x8B82,
	GL_RENDERBUFFER = 0x8D41, GL_DEPTH24_STENCIL8 = 0x88F0, GL_DEPTH_STENCIL_ATTACHMENT = 0x821A, GL_DEPTH_TEST = 0x0B71,
	GL_DEPTH_BUFFER_BIT = 0x0100, GL_LEQUAL = 0x0203, GL_ALWAYS = 0x0207, GL_TRUE = 1,
	GL_PACK_ALIGNMENT = 0x0D05, GL_UNPACK_ALIGNMENT = 0x0CF5, GL_SYNC_GPU_COMMANDS_COMPLETE = 0x9117,
	GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02, GL_PROGRAM_BINARY_LENGTH = 0x8741, GL_PROGRAM_BINARY_RETRIEVABLE_HINT = 0x8257,
};

struct Gl {
	void (*GenTextures)(GLsizei, GLuint*);
	void (*DeleteTextures)(GLsizei, const GLuint*);
	void (*BindTexture)(GLenum, GLuint);
	void (*ActiveTexture)(GLenum);
	void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
	void (*TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
	void (*TexParameteri)(GLenum, GLenum, GLint);
	void (*GenFramebuffers)(GLsizei, GLuint*);
	void (*DeleteFramebuffers)(GLsizei, const GLuint*);
	void (*BindFramebuffer)(GLenum, GLuint);
	void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
	GLenum (*CheckFramebufferStatus)(GLenum);
	void (*BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
	void (*Viewport)(GLint, GLint, GLsizei, GLsizei);
	void (*Scissor)(GLint, GLint, GLsizei, GLsizei);
	void (*Enable)(GLenum);
	void (*Disable)(GLenum);
	void (*ClearColor)(float, float, float, float);
	void (*Clear)(GLbitfield);
	void (*BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
	void (*BlendEquationSeparate)(GLenum, GLenum);
	void (*BlendColor)(float, float, float, float);
	GLuint (*CreateShader)(GLenum);
	void (*ShaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
	void (*CompileShader)(GLuint);
	void (*GetShaderiv)(GLuint, GLenum, GLint*);
	void (*GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, char*);
	void (*DeleteShader)(GLuint);
	GLuint (*CreateProgram)(void);
	void (*AttachShader)(GLuint, GLuint);
	void (*LinkProgram)(GLuint);
	void (*GetProgramiv)(GLuint, GLenum, GLint*);
	void (*GetProgramBinary)(GLuint, GLsizei, GLsizei*, GLenum*, void*);
	void (*ProgramBinary)(GLuint, GLenum, const void*, GLsizei);
	void (*ProgramParameteri)(GLuint, GLenum, GLint);
	const unsigned char* (*GetString)(GLenum);
	void (*GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, char*);
	void (*UseProgram)(GLuint);
	void (*DeleteProgram)(GLuint);
	GLint (*GetUniformLocation)(GLuint, const char*);
	void (*Uniform1i)(GLint, GLint);
	void (*Uniform4iv)(GLint, GLsizei, const GLint*);
	void (*Uniform1f)(GLint, float);
	void (*GenVertexArrays)(GLsizei, GLuint*);
	void (*DeleteVertexArrays)(GLsizei, const GLuint*);
	void (*BindVertexArray)(GLuint);
	void (*GenBuffers)(GLsizei, GLuint*);
	void (*DeleteBuffers)(GLsizei, const GLuint*);
	void (*BindBuffer)(GLenum, GLuint);
	void (*BufferData)(GLenum, GLsizeiptr, const void*, GLenum);
	void (*VertexAttribIPointer)(GLuint, GLint, GLenum, GLsizei, const void*);
	void (*GenRenderbuffers)(GLsizei, GLuint*);
	void (*DeleteRenderbuffers)(GLsizei, const GLuint*);
	void (*BindRenderbuffer)(GLenum, GLuint);
	void (*RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
	void (*RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
	void (*FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
	void (*DepthFunc)(GLenum);
	void (*DepthMask)(GLboolean);
	void (*ClearDepthf)(float);
	void (*VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
	void (*EnableVertexAttribArray)(GLuint);
	void (*DrawArrays)(GLenum, GLint, GLsizei);
	void (*PixelStorei)(GLenum, GLint);
	void (*ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
	void* (*FenceSync)(GLenum, GLbitfield);
	void (*WaitSync)(void*, GLbitfield, uint64_t);
	void (*DeleteSync)(void*);
	void (*Flush)(void);
};

// A vertex: position in 1/16 VRAM pixels; the texture's page, CLUT and window (u and v: mask |
// offset << 5); flags; and the primitive's planes (u, v, red, green, blue: bases, then x steps, then
// y steps), the same at its every vertex.
struct Vertex {
	int16_t x, y;
	uint16_t page, clut, winU, winV, flags;
	uint32_t plane[16];
	// PGXP's: texture coordinates and w at the vertex, the triangle's coordinates' bounds, its color
	float uvw[3], bounds[4], rgb[3];
};

// The Fast shader's vertex: the same without the planes it doesn't read (half the size, for a tiling
// GPU that writes each vertex's outputs out and reads them back for every tile).
struct FastVertex {
	int16_t x, y;
	uint16_t page, clut, winU, winV, flags, pad;
	float uvw[3], bounds[4], rgb[3];
};

enum { F_TEXTURED = 1, F_RAW = 2, F_DITHER = 4, F_MASK = 8, F_OPAQUE_TEXELS = 16, F_SEMI_TEXELS = 32, F_SCALED = 64, F_SKIP = 128, F_SKIP_ODD = 256, F_QUARTER = 512,
       F_PRECISE = 1024, F_PERSPECTIVE = 2048, F_DEPTH = 4096 };
// Blending: none, the four semi-transparent modes, keeping masked pixels (the mask test without
// semi-transparency), and the modes with the mask test (BLEND_MASKED + mode; not mode 0).
enum { BLEND_NONE = -1, BLEND_KEEP_MASKED = 4, BLEND_MASKED = 5 };

// depth: what a run does with the PGXP depth buffer (DEPTH_*)
enum { DEPTH_FAR, DEPTH_TEST_WRITE, DEPTH_TEST };
struct Run {
	int first, count, blend, depth, kind;  // (kind: the drawing program, untextured or a texture's depth)
	int32_t clip[4];
};

// (a batch goes to GL at VERTICES, small so that the driver's work overlaps the game's when drawing has a
// thread of its own)
enum { VERTICES = 768, RUNS = 4096, TILE_W = 64, TILE_H = 16, BLITS = 8 };

// VRAM's 5-bit channels are kept as value * 8 in 8 bits, as the picture shows them: blending such
// values (halves, sums, differences, quarters) gives the GPU's results. Colors go out a quarter step
// over, so a conversion to 8 bits that truncates lands on the same value, and two steps over where
// they are halved by the blend constant, which drivers keep in 8 bits (127 or 128 / 255).
struct Glr {
	struct Gles* gles;
	struct Gl gl;
	int scale;
	GLuint target, targetFb, sample, sampleFb, words, picture, pictureFb;
	// (words is the one of these written last: a driver may wait for the GPU before writing one it still reads)
	GLuint wordsRing[4];
	int wordsAt;
	GLuint depth;  // the PGXP depth buffer, at scale, beside the target (0: none yet)
	int32_t depthClip[4];  // the drawing area its depth is for: another starts with none
	// MSAA: polygons are drawn into a multisampled VRAM (msaaFb), resolved into the target after each
	// batch; what else writes the target (stale tiles) goes into it before the next batch
	GLuint msaaColor, msaaFb;
	int samples;
	uint32_t stale[512 / TILE_H];
	// Texture replacement: the folders, and the replacements made into textures (most recent first)
	struct Texrep* texrep;
	struct { uint64_t hash; int32_t w, h; GLuint texture; } replaced[64];
	int replacedCount;
	int pictureW, pictureH;
	GLuint full, fullFb;  // downsampling: the picture at scale, before it's averaged down
	int fullW, fullH;
	// The shaders built for the scale and the options as constants (a tiling GPU spills and runs fewer
	// threads with every path in one): the drawing's, and the blit's for each of its kinds
	// (the drawing's in 4 kinds: untextured, and textured from 4-, 8- and 15-bit pages)
	GLuint draw[4], blit[BLITS], vao, buffer, fastVao, fastBuffer;
	struct FastVertex* packed;
	GLint blitMask[BLITS], blitRect[BLITS], blitFlip[BLITS];
	// The picture made where the frontend asks for it (glrPictureInto): the last one's place and kind,
	// until it is; and the framebuffer it's drawn into there
	bool later, pending;
	int32_t pictureX, pictureY;
	bool picture24, pictureOff;
	GLuint intoFb;
	int options;  // GLR_* for the drawing
	struct Vertex* vertices;
	int vertexCount;
	uint32_t* staging;  // CPU words on their way up, in VRAM's colors
	struct Run runs[RUNS];
	int runCount;
	// VRAM tiles drawn since the sample copy was made
	uint32_t dirty[512 / TILE_H];
	uint64_t stats[GLR_STATS];
};

static const char* drawVertex =
	"#version 300 es\n"
	"layout(location = 0) in ivec2 aPos;\n"
	"layout(location = 1) in uvec4 aInfo;\n"
	"layout(location = 2) in uint aFlags;\n"
	"#if !FAST\n"
	"layout(location = 3) in uvec4 aPlane0;\n"
	"layout(location = 4) in uvec4 aPlane1;\n"
	"layout(location = 5) in uvec4 aPlane2;\n"
	"layout(location = 6) in uvec4 aPlane3;\n"
	"#endif\n"
	"layout(location = 7) in vec3 aUVW;\n"
	"layout(location = 8) in vec4 aBounds;\n"
	"layout(location = 9) in vec3 aRGB;\n"
	"uniform float uZoom;\n"
	"flat out ivec4 vPage;\n"  // (the texture page's and the CLUT's place in VRAM)
	"flat out ivec4 vWindow;\n"  // (u and v each kept by and, then given or)

	"#if !FAST\n"
	"flat out uvec4 vPlane0;\n"
	"flat out uvec4 vPlane1;\n"
	"flat out uvec4 vPlane2;\n"
	"flat out uvec4 vPlane3;\n"
	"#endif\n"
	"flat out uint vFlags;\n"
	"out vec2 vUV;\n"
	"out vec3 vRGB;\n"
	"flat out vec4 vBounds;\n"
	"void main() {\n"
	// Pixels are sampled at their top-left corners, as the GPU does
	"	vec2 p = (vec2(aPos) / 16.0 * uZoom + 0.5) / (vec2(1024.0, 512.0) * uZoom) * 2.0 - 1.0;\n"
	// PGXP's w gives perspective-correct texture coordinates, and the depth buffer's depth (anything
	// else as far as it goes)
	"	float w = (aFlags & 2048u) != 0u ? aUVW.z : 1.0;\n"
	"	float z = (aFlags & 4096u) != 0u ? clamp(aUVW.z / 65536.0, 0.0, 1.0) * 2.0 - 1.0 : 1.0;\n"
	"	gl_Position = vec4(p * w, z * w, w);\n"
	"	vUV = aUVW.xy;\n"
	"	vRGB = aRGB;\n"
	"	vBounds = aBounds;\n"
	"	int page = int(aInfo.x), clut = int(aInfo.y), wu = int(aInfo.z), wv = int(aInfo.w);\n"
	"	vPage = ivec4((page & 15) * 64, ((page >> 4) & 1) * 256, (clut & 63) * 16, (clut >> 6) & 511);\n"
	"	vWindow = ivec4(~((wu & 31) << 3) & 255, ((wu >> 5) & wu & 31) << 3, ~((wv & 31) << 3) & 255, ((wv >> 5) & wv & 31) << 3);\n"
	"	vFlags = aFlags;\n"
	"#if !FAST\n"
	"	vPlane0 = aPlane0;\n"
	"	vPlane1 = aPlane1;\n"
	"	vPlane2 = aPlane2;\n"
	"	vPlane3 = aPlane3;\n"
	"#endif\n"
	"}\n";

static const char* drawFragment =
	"#version 300 es\n"
	"precision highp float;\n"
	"precision highp int;\n"
	"uniform highp sampler2D uVram;\n"
	"flat in ivec4 vPage;\n"
	"flat in ivec4 vWindow;\n"
	"#if !FAST\n"
	"flat in uvec4 vPlane0;\n"
	"flat in uvec4 vPlane1;\n"
	"flat in uvec4 vPlane2;\n"
	"flat in uvec4 vPlane3;\n"
	"#endif\n"
	"flat in uint vFlags;\n"
	"in vec2 vUV;\n"
	"in vec3 vRGB;\n"
	"flat in vec4 vBounds;\n"
	"out vec4 oColor;\n"
	// The same 4x4 PSX matrix without a varying-index constant-array lookup.
	"int ditherAt(ivec2 p) {\n"
	"	return (((p.x ^ p.y) & 1) << 2) + ((p.y & 1) << 1) + (((p.x ^ p.y) >> 1) & 1) - 4;\n"
	"}\n"
	"ivec4 channels(int x, int y) {\n"
	"	vec4 c = texelFetch(uVram, ivec2((x & 1023) * uScale + uScale / 2, (y & 511) * uScale + uScale / 2), 0);\n"
	"	return ivec4(round(c * 255.0)) >> ivec4(3, 3, 3, 7);\n"
	"}\n"
	"int word(int x, int y) {\n"
	"	ivec4 q = channels(x, y);\n"
	"	return q.r | q.g << 5 | q.b << 10 | q.a << 15;\n"
	"}\n"
	// With 2048 (high textures): a 16-bit texel's word at the scaled-up pixel sub within it
	"ivec2 sub16;\n"
	"ivec4 channels16(int x, int y) {\n"
	"	if ((uOptions & 2048) == 0) return channels(x, y);\n"
	"	vec4 c = texelFetch(uVram, ivec2((x & 1023) * uScale + sub16.x, (y & 511) * uScale + sub16.y), 0);\n"
	"	return ivec4(round(c * 255.0)) >> ivec4(3, 3, 3, 7);\n"
	"}\n"
	// A plane's value at VRAM pixel p (and, scaled up, the fraction sub / uScale past it)
	"#if !FAST\n"
	"uint plane(uint base, uint dx, uint dy, ivec2 p, ivec2 sub) {\n"
	"	return base + dx * uint(p.x) + dy * uint(p.y) + uint(int(dx) / uScale * sub.x + int(dy) / uScale * sub.y);\n"
	"}\n"
	"int at(uint base, uint dx, uint dy, ivec2 p, ivec2 sub) {\n"
	"	return int(plane(base, dx, dy, p, sub) >> 24);\n"
	"}\n"
	// The same with its fraction, for filtering
	"float atf(uint base, uint dx, uint dy, ivec2 p, ivec2 sub) {\n"
	"	return float(plane(base, dx, dy, p, sub) >> 8) / 65536.0;\n"
	"}\n"
	"#endif\n"
	// The texel at uv as r, g, b and its semi-transparency bit: the window, then the page (through the
	// CLUT for 4- and 8-bit)
	"ivec4 texel(ivec2 uv) {\n"
	"	uv = (uv & vWindow.xz) | vWindow.yw;\n"
	"	int px = vPage.x, py = vPage.y, cx = vPage.z, cy = vPage.w, mode = KIND - 1;\n"
	"	if (mode == 0) {\n"
	"		int w = word(px + (uv.x >> 2), py + uv.y);\n"
	"		return channels(cx + ((w >> ((uv.x & 3) * 4)) & 15), cy);\n"
	"	}\n"
	"	if (mode == 1) {\n"
	"		int w = word(px + (uv.x >> 1), py + uv.y);\n"
	"		return channels(cx + ((w >> ((uv.x & 1) * 8)) & 255), cy);\n"
	"	}\n"
	"	return channels16(px + uv.x, py + uv.y);\n"
	"}\n"
	// A texel's colour (5-bit values) and whether it's drawn at all (not 0)
	"vec4 texc(ivec2 uv) {\n"
	"	ivec4 s = texel(clamp(uv, ivec2(vBounds.xy), ivec2(vBounds.zw)));\n"
	"	return vec4(vec3(s.rgb), s != ivec4(0) ? 1.0 : 0.0);\n"
	"}\n"
	// The filters' texels, fetched in one loop so the compiler makes one copy of texel(): bilinear's
	// 2x2 and JINC2's 4x4 around, each weighted as it comes (the transparent ones left out), or xBR's
	// twelve kept for its edge tests.
	"const ivec2 xbrAt[12] = ivec2[12](ivec2(0, 0), ivec2(1, 0), ivec2(0, 1), ivec2(1, 1), ivec2(0, -1), ivec2(-1, 0),\n"
	"                                  ivec2(1, -1), ivec2(-1, 1), ivec2(2, 0), ivec2(2, 1), ivec2(0, 2), ivec2(1, 2));\n"
	// xBR's colour difference, by luma most
	"float diff(vec4 a, vec4 b) {\n"
	"	const mat3 yuv = mat3(0.299, -0.169, 0.5, 0.587, -0.331, -0.419, 0.114, 0.5, -0.081);\n"
	"	vec3 d = abs(yuv * (a.rgb - b.rgb));\n"
	"	return dot(d, vec3(48.0, 7.0, 6.0)) + (a.a != b.a ? 1000.0 : 0.0);\n"
	"}\n"
	"vec3 filtered(vec2 uvf, vec3 nearest) {\n"
	"	bool jinc = (uOptions & 64) != 0, xbr = !jinc && (uOptions & 128) != 0;\n"
	"	const float wa = 0.44 * 3.14159265, wb = 0.82 * 3.14159265;\n"
	"	vec2 g = uvf - 0.5, fr = fract(g), fp = fract(uvf);\n"
	"	ivec2 b = ivec2(floor(g)), e = ivec2(floor(uvf)), dir = ivec2(fp.x < 0.5 ? -1 : 1, fp.y < 0.5 ? -1 : 1);\n"
	"	int size = jinc ? 4 : 2, n = xbr ? 12 : size * size, back = jinc ? 1 : 0;\n"
	"	vec4 sum = vec4(0.0), t[12];\n"
	"	vec3 lo = vec3(31.0), hi = vec3(0.0);\n"
	"	for (int k = 0; k < n; k++) {\n"
	"		ivec2 o = ivec2(k % size, k / size) - back;\n"
	"		vec4 s = texc(xbr ? e + xbrAt[k] * dir : b + o);\n"
	"		if (xbr) {\n"
	"			t[k] = s;\n"
	"			continue;\n"
	"		}\n"
	"		if (s.a == 0.0) continue;\n"
	"		float w;\n"
	// JINC2: a windowed jinc of the distance (sin(a x) sin(b x) / x^2), the nearest four's range kept
	"		if (jinc) {\n"
	"			float x = distance(vec2(o), fr);\n"
	"			w = x < 1e-4 ? wa * wb : sin(x * wa) * sin(x * wb) / (x * x);\n"
	"			if (o.x >= 0 && o.x <= 1 && o.y >= 0 && o.y <= 1) { lo = min(lo, s.rgb); hi = max(hi, s.rgb); }\n"
	"		} else {\n"
	"			w = (o.x == 1 ? fr.x : 1.0 - fr.x) * (o.y == 1 ? fr.y : 1.0 - fr.y);\n"
	"		}\n"
	"		sum += vec4(s.rgb, 1.0) * w;\n"
	"	}\n"
	"	if (!jinc && !xbr) return sum.rgb / sum.w;\n"
	// JINC2's result pulled halfway into the nearest four's range (less ringing)
	"	if (jinc) {\n"
	"		if (sum.w <= 0.0 || hi.r < lo.r) return nearest;\n"
	"		vec3 c = sum.rgb / sum.w;\n"
	"		return clamp(mix(c, clamp(c, lo, hi), 0.5), 0.0, 31.0);\n"
	"	}\n"
	// xBR (level 1): the texel's quarter nearest the corner it lies toward takes the colour of the
	// neighbour across an edge found there, the edge judged by the colour differences around it
	"	vec4 E = t[0], F = t[1], H = t[2], I = t[3], B = t[4], D = t[5], C = t[6], G = t[7], F4 = t[8], I4 = t[9], H5 = t[10], I5 = t[11];\n"
	"	vec2 q = vec2(dir.x > 0 ? fp.x : 1.0 - fp.x, dir.y > 0 ? fp.y : 1.0 - fp.y);\n"
	"	float across = diff(E, C) + diff(E, G) + diff(I, F4) + diff(I, H5) + 4.0 * diff(H, F);\n"
	"	float along = diff(H, D) + diff(H, I5) + diff(F, I4) + diff(F, B) + 4.0 * diff(E, I);\n"
	"	if (!(across < along) || diff(E, F) == 0.0 || diff(E, H) == 0.0) return nearest;\n"
	"	vec4 px = diff(E, F) <= diff(E, H) ? F : H;\n"
	"	if (px.a == 0.0) return nearest;\n"
	"	float a = clamp((q.x + q.y - 1.5) / 0.1 + 0.5, 0.0, 1.0);\n"
	"	return mix(nearest, px.rgb, a);\n"
	"}\n"
	"void main() {\n"
	"	ivec2 f = ivec2(gl_FragCoord.xy), p = f / uScale, sub = f - p * uScale;\n"
	"	int flags = int(vFlags);\n"
	"	if ((flags & 128) != 0 && (p.y & 1) == ((flags >> 8) & 1)) discard;\n"
	// Options: 1 bilinear filtering, 2 the dither pattern at the scaled-up pixels, 4 no dithering, 8 true color
	"	ivec2 dp = (uOptions & 2) != 0 ? f : p;\n"
	"	int d = (flags & 4) != 0 && (uOptions & 4) == 0 ? ditherAt(dp) : 0;\n"
	// (FAST: everything as interpolated, as PGXP's precise primitives are)
	"#if FAST\n"
	"	flags |= 1024;\n"
	"	ivec3 c = ivec3(clamp(vRGB, 0.0, 255.0));\n"
	"#else\n"
	"	ivec3 c = (flags & 1024) != 0 ? ivec3(clamp(vRGB, 0.0, 255.0)) :\n"
	"	          ivec3(at(vPlane0.z, vPlane1.w, vPlane3.x, p, sub), at(vPlane0.w, vPlane2.x, vPlane3.y, p, sub), at(vPlane1.x, vPlane2.y, vPlane3.z, p, sub));\n"
	"#endif\n"
	"	int mask = (flags >> 3) & 1;\n"
	"	bool trueColor = (uOptions & 8) != 0;\n"
	"	vec3 o8;\n"  // the result as the target keeps it: 5-bit values times 8
	"#if KIND != 0\n"
	"	{\n"
	"#if FAST\n"
	"		vec2 uvf = clamp(vUV, vBounds.xy, vBounds.zw);\n"
	"#else\n"
	"		vec2 uvf = (flags & 1024) != 0 ? clamp(vUV, vBounds.xy, vBounds.zw) :\n"
	"		           vec2(atf(vPlane0.x, vPlane1.y, vPlane2.z, p, sub), atf(vPlane0.y, vPlane1.z, vPlane2.w, p, sub));\n"
	"#endif\n"
	"		sub16 = ivec2(fract(uvf) * float(uScale));\n"
	"		ivec4 t = texel(ivec2(floor(uvf)));\n"
	"		sub16 = ivec2(uScale / 2);\n"
	"		bool semi = t.a != 0;\n"
	"		if (t == ivec4(0)) discard;\n"
	"		if (((flags & 16) != 0 && semi) || ((flags & 32) != 0 && !semi)) discard;\n"
	"		vec3 tc = vec3(t.rgb);\n"
	// Options: 1 bilinear, 64 JINC2, 128 xBR
	"		if ((uOptions & 193) != 0) tc = filtered(uvf, tc);\n"
	"		if ((flags & 2) != 0) o8 = tc * 8.0;\n"
	"		else if (trueColor) o8 = clamp(tc * vec3(c) / 16.0, 0.0, 255.0);\n"
	"		else o8 = vec3(clamp((((ivec3(round(tc)) * c) >> 4) + d) >> 3, 0, 31)) * 8.0;\n"
	"		mask |= t.a;\n"
	"	}\n"
	"#else\n"
	"	o8 = trueColor ? vec3(c) : vec3(clamp((c + d) >> 3, 0, 31)) * 8.0;\n"
	"#endif\n"
	"	vec3 value = (flags & 512) != 0 ? o8 / 4.0 + 0.25 : o8 + ((flags & 64) != 0 ? 2.0 : 0.25);\n"
	"	oColor = vec4(value / 255.0, float(mask));\n"
	"}\n";

static const char* blitVertex =
	"#version 300 es\n"
	"void main() {\n"
	"	vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
	"	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
	"}\n";

// Kinds: 0 the CPU's words (uWords: VRAM-sized, in VRAM's colors) into VRAM, 1 a copy within VRAM, 2
// the 15-bit picture, 3 the 24-bit one.
static const char* blitFragment =
	"#version 300 es\n"
	"precision highp float;\n"
	"precision highp int;\n"
	"uniform highp sampler2D uWords;\n"
	"uniform highp sampler2D uVram;\n"
	"uniform int uMask, uFlip;\n"
	"uniform ivec4 uRect;\n"
	"out vec4 oColor;\n"
	"int word(int x, int y) {\n"
	"	vec4 c = texelFetch(uVram, ivec2((x & 1023) * uScale + uScale / 2, (y & 511) * uScale + uScale / 2), 0);\n"
	"	ivec4 q = ivec4(round(c * 255.0)) >> 3;\n"
	"	return q.r | q.g << 5 | q.b << 10 | (q.a >> 4) << 15;\n"
	"}\n"
	// A 24-bit picture's pixel r
	"vec3 rgb24(ivec2 r) {\n"
	"	int byte = uRect.z * 2 + r.x * 3, y = uRect.w + r.y;\n"
	"	int v = (word(byte >> 1, y) | word((byte >> 1) + 1, y) << 16) >> ((byte & 1) * 8);\n"
	"	return vec3(ivec3(v, v >> 8, v >> 16) & 255) / 255.0;\n"
	"}\n"
	"void main() {\n"
	"	ivec2 d = ivec2(gl_FragCoord.xy), uOrigin = uRect.xy, uSrc = uRect.zw;\n"
	// (a picture drawn upside down, uFlip lines high)
	"	if (uFlip > 0) d.y = uFlip - 1 - d.y;\n"
	"	ivec2 size = ivec2(1024, 512) * uScale;\n"
	"	if (uKind == 0) {\n"
	"		vec4 w = texelFetch(uWords, d / uScale, 0);\n"
	"		oColor = vec4(w.rgb, max(w.a, float(uMask)));\n"
	"	} else if (uKind == 1) {\n"
	"		ivec2 s = (uSrc * uScale + d - uOrigin) % size;\n"
	"		vec4 c = texelFetch(uVram, s, 0);\n"
	"		oColor = vec4(c.rgb, max(c.a, float(uMask)));\n"
	"	} else if (uKind == 2 || uKind == 7) {\n"
	"		ivec2 s = uSrc * uScale + d - uOrigin;\n"
	"		if (uKind == 2) s %= size;\n"
	"		oColor = vec4(texelFetch(uVram, s, 0).rgb, 1.0);\n"
	"	} else if (uKind == 6) {\n"
	// A replacement (uVram here, filtered) over a rectangle uRect.zw big at scale: its colour, the
	// semi-transparency bit the game's own word has there (uWords), and nothing where it's clear
	"		vec4 c = texture(uVram, (vec2(d - uOrigin) + 0.5) / vec2(uRect.zw));\n"
	"		vec4 w = texelFetch(uWords, d / uScale, 0);\n"
	// (as VRAM keeps colours: 5 bits each)
	"		vec3 rgb = floor(c.rgb * 255.0 / 8.0) * 8.0 / 255.0;\n"
	// (black with the bit clear would be no texel at all: the darkest red instead)
	"		if (w.a < 0.5 && all(lessThan(rgb, vec3(8.0 / 255.0)))) rgb.r = 8.0 / 255.0;\n"
	"		oColor = c.a < 0.5 ? vec4(0.0) : vec4(rgb, w.a);\n"
	"	} else if (uKind == 5) {\n"
	// Downsampling: the average of the scale-by-scale pixels the picture at scale has for this one
	"		vec4 sum = vec4(0.0);\n"
	"		for (int j = 0; j < uScale; j++)\n"
	"			for (int i = 0; i < uScale; i++) sum += texelFetch(uVram, d * uScale + ivec2(i, j), 0);\n"
	"		oColor = vec4(sum.rgb / float(uScale * uScale), 1.0);\n"
	"	} else if (uKind == 3) {\n"
	"		oColor = vec4(rgb24((d - uOrigin) / uScale), 1.0);\n"
	"	} else {\n"
	// Chroma smoothing: the pixel's brightness, its and its neighbours' color (BT.601)
	"		ivec2 r = (d - uOrigin) / uScale;\n"
	"		const vec3 luma = vec3(0.299, 0.587, 0.114);\n"
	"		vec3 c = rgb24(r);\n"
	"		vec3 sum = c * 4.0 + rgb24(r + ivec2(-1, 0)) + rgb24(r + ivec2(1, 0)) + rgb24(r + ivec2(0, -1)) + rgb24(r + ivec2(0, 1));\n"
	"		vec3 avg = sum / 8.0;\n"
	"		oColor = vec4(clamp(avg + dot(c - avg, luma), 0.0, 1.0), 1.0);\n"
	"	}\n"
	"}\n";

static GLuint shader(struct Gl* gl, GLenum type, const char* source, char* error, size_t errorSize) {
	GLuint s = gl->CreateShader(type);
	gl->ShaderSource(s, 1, &source, NULL);
	gl->CompileShader(s);
	GLint ok = 0;
	gl->GetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[512] = "";
		gl->GetShaderInfoLog(s, sizeof log, NULL, log);
		snprintf(error, errorSize, "shader: %s", log);
		gl->DeleteShader(s);
		return 0;
	}
	return s;
}

// Compiled programs kept on disk (glesCacheDir) by their sources and the driver, as armN64 keeps them:
// some drivers (Android's) take long to compile and keep nothing themselves.
static bool cachePath(struct Gl* gl, const char* vertex, const char* fragment, char* path, size_t size) {
	if (!glesCacheDirectory()[0] || !gl->ProgramBinary) return false;
	const char* parts[4] = { (const char*) gl->GetString(GL_RENDERER), (const char*) gl->GetString(GL_VERSION), vertex, fragment };
	uint64_t h = 14695981039346656037ull;
	for (int i = 0; i < 4; i++) {
		for (const char* c = parts[i] ? parts[i] : ""; *c; c++) h = (h ^ (uint8_t) *c) * 1099511628211ull;
	}
	snprintf(path, size, "%s/%016llx.bin", glesCacheDirectory(), (unsigned long long) h);
	return true;
}

static GLuint cachedProgram(struct Gl* gl, const char* path) {
	FILE* f = fopen(path, "rb");
	if (!f) return 0;
	GLenum format = 0;
	void* binary = NULL;
	long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) - (long) sizeof format : -1;
	GLuint p = 0;
	if (size > 0 && fseek(f, 0, SEEK_SET) == 0 && fread(&format, sizeof format, 1, f) == 1 && (binary = malloc((size_t) size)) &&
	    fread(binary, 1, (size_t) size, f) == (size_t) size) {
		p = gl->CreateProgram();
		gl->ProgramBinary(p, format, binary, (GLsizei) size);
		GLint ok = 0;
		gl->GetProgramiv(p, GL_LINK_STATUS, &ok);
		if (!ok) {
			gl->DeleteProgram(p);
			p = 0;
		}
	}
	free(binary);
	fclose(f);
	return p;
}

static void saveProgram(struct Gl* gl, GLuint p, const char* path) {
	GLint size = 0;
	gl->GetProgramiv(p, GL_PROGRAM_BINARY_LENGTH, &size);
	void* binary = size > 0 ? malloc((size_t) size) : NULL;
	GLenum format = 0;
	GLsizei length = 0;
	if (binary) gl->GetProgramBinary(p, size, &length, &format, binary);
	char temporary[4200];
	snprintf(temporary, sizeof temporary, "%s.tmp", path);
	FILE* f = length > 0 ? fopen(temporary, "wb") : NULL;
	if (f) {
		bool ok = fwrite(&format, sizeof format, 1, f) == 1 && fwrite(binary, 1, (size_t) length, f) == (size_t) length;
		if (fclose(f) == 0 && ok) rename(temporary, path);
		else remove(temporary);
	}
	free(binary);
}

// A shader's source with defines after its first line (#version).
static char* withDefines(const char* text, const char* defines) {
	const char* rest = strchr(text, '\n') + 1;
	size_t first = (size_t) (rest - text);
	char* source = malloc(first + strlen(defines) + strlen(rest) + 1);
	if (!source) return NULL;
	memcpy(source, text, first);
	strcpy(source + first, defines);
	strcat(source, rest);
	return source;
}

static GLuint program(struct Gl* gl, const char* vertexText, const char* fragmentText, const char* defines, char* error, size_t errorSize) {
	char* vertex = withDefines(vertexText, defines);
	char* source = withDefines(fragmentText, defines);
	if (!vertex || !source) {
		free(vertex);
		free(source);
		return 0;
	}
	char path[4200];
	bool keep = cachePath(gl, vertex, source, path, sizeof path);
	GLuint cached = keep ? cachedProgram(gl, path) : 0;
	if (cached) {
		free(vertex);
		free(source);
		return cached;
	}
	GLuint vs = shader(gl, GL_VERTEX_SHADER, vertex, error, errorSize);
	GLuint fs = vs ? shader(gl, GL_FRAGMENT_SHADER, source, error, errorSize) : 0;
	free(vertex);
	free(source);
	if (!fs) {
		if (vs) gl->DeleteShader(vs);
		return 0;
	}
	GLuint p = gl->CreateProgram();
	gl->AttachShader(p, vs);
	gl->AttachShader(p, fs);
	if (keep) gl->ProgramParameteri(p, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
	gl->LinkProgram(p);
	gl->DeleteShader(vs);
	gl->DeleteShader(fs);
	GLint ok = 0;
	gl->GetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok) {
		char log[512] = "";
		gl->GetProgramInfoLog(p, sizeof log, NULL, log);
		snprintf(error, errorSize, "program: %s", log);
		gl->DeleteProgram(p);
		return 0;
	}
	if (keep) saveProgram(gl, p, path);
	return p;
}

#define LOAD(name) (*(void**) &r->gl.name = glesProc(r->gles, "gl" #name), r->gl.name != NULL)

static bool load(struct Glr* r) {
	// Only for a context sharing the renderer's (glrPictureShared)
	(void) (LOAD(FenceSync) && LOAD(WaitSync) && LOAD(DeleteSync) && LOAD(Flush));
	// Only for the PGXP depth buffer
	if (!(LOAD(GenRenderbuffers) && LOAD(DeleteRenderbuffers) && LOAD(BindRenderbuffer) && LOAD(RenderbufferStorage) &&
	      LOAD(FramebufferRenderbuffer) && LOAD(DepthFunc) && LOAD(DepthMask) && LOAD(ClearDepthf))) r->gl.ClearDepthf = NULL;
	// Only for MSAA
	(void) LOAD(RenderbufferStorageMultisample);
	// Only for keeping compiled programs (glesCacheDir)
	if (!(LOAD(GetProgramBinary) && LOAD(ProgramBinary) && LOAD(ProgramParameteri) && LOAD(GetString))) r->gl.ProgramBinary = NULL;
	return LOAD(GenTextures) && LOAD(DeleteTextures) && LOAD(BindTexture) && LOAD(ActiveTexture) && LOAD(TexImage2D) &&
	       LOAD(TexSubImage2D) && LOAD(TexParameteri) && LOAD(GenFramebuffers) && LOAD(DeleteFramebuffers) &&
	       LOAD(BindFramebuffer) && LOAD(FramebufferTexture2D) && LOAD(CheckFramebufferStatus) && LOAD(BlitFramebuffer) &&
	       LOAD(Viewport) && LOAD(Scissor) && LOAD(Enable) && LOAD(Disable) && LOAD(ClearColor) && LOAD(Clear) &&
	       LOAD(BlendFuncSeparate) && LOAD(BlendEquationSeparate) && LOAD(BlendColor) && LOAD(CreateShader) &&
	       LOAD(ShaderSource) && LOAD(CompileShader) && LOAD(GetShaderiv) && LOAD(GetShaderInfoLog) && LOAD(DeleteShader) &&
	       LOAD(CreateProgram) && LOAD(AttachShader) && LOAD(LinkProgram) && LOAD(GetProgramiv) && LOAD(GetProgramInfoLog) &&
	       LOAD(UseProgram) && LOAD(DeleteProgram) && LOAD(GetUniformLocation) && LOAD(Uniform1i) && LOAD(Uniform4iv) &&
	       LOAD(Uniform1f) && LOAD(GenVertexArrays) && LOAD(DeleteVertexArrays) && LOAD(BindVertexArray) &&
	       LOAD(GenBuffers) && LOAD(DeleteBuffers) && LOAD(BindBuffer) && LOAD(BufferData) && LOAD(VertexAttribIPointer) && LOAD(VertexAttribPointer) &&
	       LOAD(EnableVertexAttribArray) && LOAD(DrawArrays) && LOAD(PixelStorei) && LOAD(ReadPixels);
}

static GLuint texture(struct Gl* gl, GLint internal, int w, int h, GLenum format, GLenum type) {
	GLuint t;
	gl->GenTextures(1, &t);
	gl->BindTexture(GL_TEXTURE_2D, t);
	gl->TexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, NULL);
	gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return t;
}

static GLuint framebuffer(struct Gl* gl, GLuint t) {
	GLuint f;
	gl->GenFramebuffers(1, &f);
	gl->BindFramebuffer(GL_FRAMEBUFFER, f);
	gl->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
	return f;
}

// The drawing's shaders for the scale and options now; the old ones kept if they can't all be built.
static bool drawProgram(struct Glr* r, char* error, size_t errorSize) {
	struct Gl* gl = &r->gl;
	GLuint made[4];
	for (int k = 0; k < 4; k++) {
		char defines[128];
		snprintf(defines, sizeof defines, "#define uScale %d\n#define uOptions %d\n#define FAST %d\n#define KIND %d\n", r->scale, r->options,
		         (r->options & GLR_FAST) != 0, k);
		made[k] = program(gl, drawVertex, drawFragment, defines, error, errorSize);
		if (!made[k]) {
			while (k-- > 0) gl->DeleteProgram(made[k]);
			return false;
		}
	}
	for (int k = 0; k < 4; k++) {
		if (r->draw[k]) gl->DeleteProgram(r->draw[k]);
		GLuint p = r->draw[k] = made[k];
		gl->UseProgram(p);
		gl->Uniform1i(gl->GetUniformLocation(p, "uVram"), 0);
		gl->Uniform1f(gl->GetUniformLocation(p, "uZoom"), (float) r->scale);
	}
	return true;
}

static bool blitPrograms(struct Glr* r, char* error, size_t errorSize) {
	struct Gl* gl = &r->gl;
	for (int k = 0; k < BLITS; k++) {
		char defines[64];
		snprintf(defines, sizeof defines, "#define uScale %d\n#define uKind %d\n", r->scale, k);
		GLuint p = r->blit[k] = program(gl, blitVertex, blitFragment, defines, error, errorSize);
		if (!p) return false;
		r->blitMask[k] = gl->GetUniformLocation(p, "uMask");
		r->blitRect[k] = gl->GetUniformLocation(p, "uRect");
		r->blitFlip[k] = gl->GetUniformLocation(p, "uFlip");
		gl->UseProgram(p);
		gl->Uniform1i(gl->GetUniformLocation(p, "uWords"), 1);
		gl->Uniform1i(gl->GetUniformLocation(p, "uVram"), 0);
	}
	return true;
}

// Each program used once on a 1x1 framebuffer, so that a driver building its shaders at their first
// draw does it now rather than in the middle of a game.
static void warmUp(struct Glr* r, bool blits) {
	struct Gl* gl = &r->gl;
	GLuint t = texture(gl, GL_RGBA8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE), fb = framebuffer(gl, t);
	static const struct Vertex none[3];  // (a triangle with no area)
	gl->Viewport(0, 0, 1, 1);
	gl->ActiveTexture(GL_TEXTURE0 + 1);
	gl->BindTexture(GL_TEXTURE_2D, r->words);
	gl->ActiveTexture(GL_TEXTURE0);
	gl->BindTexture(GL_TEXTURE_2D, r->sample);
	gl->BindVertexArray(r->vao);
	gl->BindBuffer(GL_ARRAY_BUFFER, r->buffer);
	gl->BufferData(GL_ARRAY_BUFFER, sizeof none, none, GL_STREAM_DRAW);
	for (int k = 0; k < 4; k++) {
		gl->UseProgram(r->draw[k]);
		gl->DrawArrays(GL_TRIANGLES, 0, 3);
	}
	for (int k = 0; blits && k < BLITS; k++) {
		gl->UseProgram(r->blit[k]);
		gl->DrawArrays(GL_TRIANGLES, 0, 3);
	}
	gl->DeleteFramebuffers(1, &fb);
	gl->DeleteTextures(1, &t);
}

struct Glr* glrCreate(struct Gles* gles, int scale, char* error, size_t errorSize) {
	struct Glr* r = calloc(1, sizeof *r);
	if (!r) return NULL;
	r->gles = gles;
	r->scale = scale < 1 ? 1 : scale > 16 ? 16 : scale;
	r->vertices = malloc(VERTICES * sizeof *r->vertices);
	r->packed = malloc(VERTICES * sizeof *r->packed);
	r->staging = malloc(1024 * 512 * 4);
	if (!r->vertices || !r->packed || !r->staging || !load(r)) {
		snprintf(error, errorSize, "incomplete GLES 3.0");
		glrDestroy(r);
		return NULL;
	}
	struct Gl* gl = &r->gl;
	if (!drawProgram(r, error, errorSize) || !blitPrograms(r, error, errorSize)) {
		glrDestroy(r);
		return NULL;
	}
	int w = 1024 * r->scale, h = 512 * r->scale;
	r->target = texture(gl, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE);
	r->targetFb = framebuffer(gl, r->target);
	r->sample = texture(gl, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE);
	r->sampleFb = framebuffer(gl, r->sample);
	if (gl->CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		snprintf(error, errorSize, "no %dx%d framebuffer", w, h);
		glrDestroy(r);
		return NULL;
	}
	for (int i = 0; i < 4; i++) r->wordsRing[i] = texture(gl, GL_RGBA8, 1024, 512, GL_RGBA, GL_UNSIGNED_BYTE);
	r->words = r->wordsRing[0];
	gl->ClearColor(0, 0, 0, 0);
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->targetFb);
	gl->Clear(GL_COLOR_BUFFER_BIT);
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->sampleFb);
	gl->Clear(GL_COLOR_BUFFER_BIT);

	gl->GenVertexArrays(1, &r->vao);
	gl->BindVertexArray(r->vao);
	gl->GenBuffers(1, &r->buffer);
	gl->BindBuffer(GL_ARRAY_BUFFER, r->buffer);
	GLsizei stride = sizeof(struct Vertex);
	gl->VertexAttribIPointer(0, 2, GL_SHORT, stride, (void*) offsetof(struct Vertex, x));
	gl->VertexAttribIPointer(1, 4, GL_UNSIGNED_SHORT, stride, (void*) offsetof(struct Vertex, page));
	gl->VertexAttribIPointer(2, 1, GL_UNSIGNED_SHORT, stride, (void*) offsetof(struct Vertex, flags));
	for (int i = 0; i < 4; i++) gl->VertexAttribIPointer(3 + i, 4, GL_UNSIGNED_INT, stride, (void*) (offsetof(struct Vertex, plane) + i * 16));
	gl->VertexAttribPointer(7, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct Vertex, uvw));
	gl->VertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct Vertex, bounds));
	gl->VertexAttribPointer(9, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct Vertex, rgb));
	for (int i = 0; i < 10; i++) gl->EnableVertexAttribArray(i);
	gl->GenVertexArrays(1, &r->fastVao);
	gl->BindVertexArray(r->fastVao);
	gl->GenBuffers(1, &r->fastBuffer);
	gl->BindBuffer(GL_ARRAY_BUFFER, r->fastBuffer);
	stride = sizeof(struct FastVertex);
	gl->VertexAttribIPointer(0, 2, GL_SHORT, stride, (void*) offsetof(struct FastVertex, x));
	gl->VertexAttribIPointer(1, 4, GL_UNSIGNED_SHORT, stride, (void*) offsetof(struct FastVertex, page));
	gl->VertexAttribIPointer(2, 1, GL_UNSIGNED_SHORT, stride, (void*) offsetof(struct FastVertex, flags));
	gl->VertexAttribPointer(7, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct FastVertex, uvw));
	gl->VertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct FastVertex, bounds));
	gl->VertexAttribPointer(9, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(struct FastVertex, rgb));
	for (int i = 0; i < 10; i++) {
		if (i < 3 || i > 6) gl->EnableVertexAttribArray(i);
	}
	warmUp(r, true);
	return r;
}

void glrDestroy(struct Glr* r) {
	if (!r) return;
	struct Gl* gl = &r->gl;
	if (gl->DeleteProgram) {
		GLuint textures[] = { r->target, r->sample, r->picture, r->full };
		GLuint framebuffers[] = { r->targetFb, r->sampleFb, r->pictureFb, r->fullFb, r->intoFb };
		gl->DeleteTextures(4, textures);
		gl->DeleteTextures(4, r->wordsRing);
		gl->DeleteFramebuffers(r->intoFb ? 5 : 4, framebuffers);
		if (r->depth) gl->DeleteRenderbuffers(1, &r->depth);
		if (r->msaaColor) gl->DeleteRenderbuffers(1, &r->msaaColor);
		if (r->msaaFb) gl->DeleteFramebuffers(1, &r->msaaFb);
		if (r->buffer) gl->DeleteBuffers(1, &r->buffer);
		if (r->vao) gl->DeleteVertexArrays(1, &r->vao);
		if (r->fastBuffer) gl->DeleteBuffers(1, &r->fastBuffer);
		if (r->fastVao) gl->DeleteVertexArrays(1, &r->fastVao);
		for (int k = 0; k < 4; k++) {
			if (r->draw[k]) gl->DeleteProgram(r->draw[k]);
		}
		for (int k = 0; k < BLITS; k++) {
			if (r->blit[k]) gl->DeleteProgram(r->blit[k]);
		}
	}
	for (int i = 0; i < r->replacedCount; i++) gl->DeleteTextures(1, &r->replaced[i].texture);
	texrepDestroy(r->texrep);
	free(r->vertices);
	free(r->packed);
	free(r->staging);
	free(r);
}

// Dirty tiles: VRAM drawn since the sample copy (what textures are read from) was made.

static void markDirty(struct Glr* r, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > 1024) x1 = 1024;
	if (y1 > 512) y1 = 512;
	if (x1 <= x0 || y1 <= y0) return;
	uint32_t bits = (uint32_t) ((1ull << ((x1 + TILE_W - 1) / TILE_W)) - (1ull << (x0 / TILE_W)));
	for (int32_t ty = y0 / TILE_H; ty < (y1 + TILE_H - 1) / TILE_H; ty++) r->dirty[ty] |= bits;
}

static void flush(struct Glr* r);
static void depthCleared(struct Glr* r, int32_t x, int32_t y, int32_t w, int32_t h);

// The sample copy brought up to date over the dirty tiles a rectangle (which may wrap around VRAM's
// edges) touches, and the dirty tiles between them.
static void needSample(struct Glr* r, int32_t x, int32_t y, int32_t w, int32_t h) {
	int32_t tx0 = (x & 1023) / TILE_W, tx1 = ((x & 1023) + w - 1) / TILE_W, ty0 = (y & 511) / TILE_H, ty1 = ((y & 511) + h - 1) / TILE_H;
	int32_t x0 = 16, x1 = -1, y0 = 32, y1 = -1;
	for (int32_t ty = ty0; ty <= ty1; ty++) {
		uint32_t row = r->dirty[ty & (512 / TILE_H - 1)];
		if (!row) continue;
		for (int32_t tx = tx0; tx <= tx1; tx++) {
			if (!(row >> (tx & 15) & 1)) continue;
			if ((tx & 15) < x0) x0 = tx & 15;
			if ((tx & 15) > x1) x1 = tx & 15;
			if ((ty & (512 / TILE_H - 1)) < y0) y0 = ty & (512 / TILE_H - 1);
			if ((ty & (512 / TILE_H - 1)) > y1) y1 = ty & (512 / TILE_H - 1);
		}
	}
	if (y1 < 0) return;
	flush(r);
	r->stats[GLR_SYNCS]++;
	uint32_t bits = (2u << x1) - (1u << x0);
	for (int32_t ty = y0; ty <= y1; ty++) r->dirty[ty] &= ~bits;
	struct Gl* gl = &r->gl;
	int s = r->scale;
	int bx0 = x0 * TILE_W * s, by0 = y0 * TILE_H * s, bx1 = (x1 + 1) * TILE_W * s, by1 = (y1 + 1) * TILE_H * s;
	gl->Disable(GL_SCISSOR_TEST);
	gl->BindFramebuffer(GL_READ_FRAMEBUFFER, r->targetFb);
	gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, r->sampleFb);
	gl->BlitFramebuffer(bx0, by0, bx1, by1, bx0, by0, bx1, by1, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

static void setBlend(struct Gl* gl, int blend) {
	if (blend == BLEND_NONE) {
		gl->Disable(GL_BLEND);
		return;
	}
	gl->Enable(GL_BLEND);
	// The mask bit (alpha) is written as drawn, except over a kept pixel
	switch (blend) {
	case 0:
		gl->BlendColor(0.5f, 0.5f, 0.5f, 0.5f);
		gl->BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_CONSTANT_COLOR, GL_CONSTANT_COLOR, GL_ONE, GL_ZERO);
		break;
	case 1:
		gl->BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
		break;
	case 2:
		gl->BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
		break;
	case 3:  // the shader gives a quarter of the color
		gl->BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
		break;
	// With the mask test: what is drawn is added (subtracted) where the mask bit is clear
	case BLEND_MASKED + 1:
	case BLEND_MASKED + 3:
		gl->BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ONE_MINUS_DST_ALPHA, GL_ONE);
		break;
	case BLEND_MASKED + 2:
		gl->BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ONE_MINUS_DST_ALPHA, GL_ONE);
		break;
	default:
		gl->BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		gl->BlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_ALPHA);
		break;
	}
}

// Where polygons are drawn: the multisampled VRAM with MSAA, otherwise the target
static GLuint drawFb(const struct Glr* r) {
	return r->msaaFb ? r->msaaFb : r->targetFb;
}

static int pieces(int32_t x, int32_t y, int32_t w, int32_t h, int32_t out[4][4]);

// The target written other than by drawing: the multisampled VRAM takes it before the next batch.
static void markStale(struct Glr* r, int32_t x, int32_t y, int32_t w, int32_t h) {
	if (!r->msaaFb) return;
	int32_t p[4][4];
	for (int i = pieces(x, y, w, h, p); i-- > 0;) {
		uint32_t bits = (uint32_t) ((1ull << ((p[i][0] + p[i][2] + TILE_W - 1) / TILE_W)) - (1ull << (p[i][0] / TILE_W)));
		for (int32_t ty = p[i][1] / TILE_H; ty < (p[i][1] + p[i][3] + TILE_H - 1) / TILE_H; ty++) r->stale[ty] |= bits;
	}
}

static void useBlit(struct Glr* r, GLuint fb);
static void blitPass(struct Glr* r, int kind, int32_t x, int32_t y, int32_t w, int32_t h, int32_t sx, int32_t sy, bool mask);

// The stale tiles copied from the target into the multisampled VRAM (each sample the pixel's colour).
static void msaaSync(struct Glr* r) {
	struct Gl* gl = &r->gl;
	bool any = false;
	for (int ty = 0; ty < 512 / TILE_H && !any; ty++) any = r->stale[ty] != 0;
	if (!any) return;
	useBlit(r, r->msaaFb);
	gl->BindTexture(GL_TEXTURE_2D, r->target);
	for (int ty = 0; ty < 512 / TILE_H; ty++) {
		for (int tx = 0; tx < 16; tx++) {
			if (!(r->stale[ty] >> tx & 1)) continue;
			int t0 = tx;
			while (tx + 1 < 16 && r->stale[ty] >> (tx + 1) & 1) tx++;
			blitPass(r, 1, t0 * TILE_W, ty * TILE_H, (tx - t0 + 1) * TILE_W, TILE_H, t0 * TILE_W, ty * TILE_H, false);
		}
		r->stale[ty] = 0;
	}
	gl->BindTexture(GL_TEXTURE_2D, r->sample);
}

static void flush(struct Glr* r) {
	if (!r->vertexCount) return;
	struct Gl* gl = &r->gl;
	int s = r->scale;
	if (r->msaaFb) msaaSync(r);
	gl->BindFramebuffer(GL_FRAMEBUFFER, drawFb(r));
	gl->Viewport(0, 0, 1024 * s, 512 * s);
	gl->ActiveTexture(GL_TEXTURE0);
	gl->BindTexture(GL_TEXTURE_2D, r->sample);
	if (r->options & GLR_FAST) {
		for (int i = 0; i < r->vertexCount; i++) {
			const struct Vertex* v = &r->vertices[i];
			struct FastVertex* f = &r->packed[i];
			f->x = v->x, f->y = v->y, f->page = v->page, f->clut = v->clut, f->winU = v->winU, f->winV = v->winV, f->flags = v->flags;
			memcpy(f->uvw, v->uvw, sizeof f->uvw + sizeof f->bounds + sizeof f->rgb);
		}
		gl->BindVertexArray(r->fastVao);
		gl->BindBuffer(GL_ARRAY_BUFFER, r->fastBuffer);
		gl->BufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (r->vertexCount * sizeof(struct FastVertex)), r->packed, GL_STREAM_DRAW);
	} else {
		gl->BindVertexArray(r->vao);
		gl->BindBuffer(GL_ARRAY_BUFFER, r->buffer);
		gl->BufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (r->vertexCount * sizeof(struct Vertex)), r->vertices, GL_STREAM_DRAW);
	}
	r->stats[GLR_FLUSHES]++;
	r->stats[GLR_VERTICES] += (uint64_t) r->vertexCount;
	r->stats[GLR_DRAWS] += (uint64_t) r->runCount;
	gl->Enable(GL_SCISSOR_TEST);
	int blend = -2, depth = -1, kind = -1;
	if (r->depth) gl->Enable(GL_DEPTH_TEST);
	for (int i = 0; i < r->runCount; i++) {
		const struct Run* run = &r->runs[i];
		if (run->kind != kind) gl->UseProgram(r->draw[kind = run->kind]);
		if (run->blend != blend) setBlend(gl, blend = run->blend);
		if (r->depth && run->depth != depth) {
			// PGXP's 3D drawn in front of what's nearer is hidden; anything else goes over all and is far
			depth = run->depth;
			gl->DepthFunc(depth == DEPTH_FAR ? GL_ALWAYS : GL_LEQUAL);
			gl->DepthMask(depth != DEPTH_TEST);
		}
		gl->Scissor(run->clip[0] * s, run->clip[1] * s, (run->clip[2] - run->clip[0]) * s, (run->clip[3] - run->clip[1]) * s);
		gl->DrawArrays(GL_TRIANGLES, run->first, run->count);
	}
	gl->Disable(GL_BLEND);
	gl->Disable(GL_SCISSOR_TEST);
	if (r->depth) gl->Disable(GL_DEPTH_TEST);
	if (r->msaaFb) {
		// Resolved into the target over the batch's drawing areas
		int32_t x0 = 1024, y0 = 512, x1 = 0, y1 = 0;
		for (int i = 0; i < r->runCount; i++) {
			const int32_t* c = r->runs[i].clip;
			if (c[0] < x0) x0 = c[0];
			if (c[1] < y0) y0 = c[1];
			if (c[2] > x1) x1 = c[2];
			if (c[3] > y1) y1 = c[3];
		}
		if (x1 > x0 && y1 > y0) {
			gl->BindFramebuffer(GL_READ_FRAMEBUFFER, r->msaaFb);
			gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, r->targetFb);
			gl->BlitFramebuffer(x0 * s, y0 * s, x1 * s, y1 * s, x0 * s, y0 * s, x1 * s, y1 * s, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}
	}
	r->vertexCount = 0;
	r->runCount = 0;
}

// Room for n vertices drawn with blend inside the clip rectangle (x0, y0, x1, y1 exclusive).
static struct Vertex* add(struct Glr* r, int n, int blend, int depth, int kind, const int32_t clip[4]) {
	if (r->vertexCount + n > VERTICES || r->runCount == RUNS) flush(r);
	struct Run* last = r->runCount ? &r->runs[r->runCount - 1] : NULL;
	if (!last || last->blend != blend || last->depth != depth || last->kind != kind || memcmp(last->clip, clip, sizeof last->clip)) {
		last = &r->runs[r->runCount++];
		last->first = r->vertexCount;
		last->count = 0;
		last->blend = blend;
		last->depth = depth;
		last->kind = kind;
		memcpy(last->clip, clip, sizeof last->clip);
	}
	last->count += n;
	struct Vertex* v = &r->vertices[r->vertexCount];
	r->vertexCount += n;
	return v;
}

FILE* glrLogFile;

static void clipOf(const struct GlrState* s, int32_t clip[4]) {
	clip[0] = s->clipX0;
	clip[1] = s->clipY0;
	clip[2] = s->clipX1 + 1;
	clip[3] = s->clipY1 + 1;
}

static void texInfo(const struct GlrState* s, struct Vertex* v) {
	v->page = (uint16_t) ((s->texPageX / 64) | (s->texPageY / 256) << 4 | s->texMode << 5);
	v->clut = (uint16_t) s->clut;
	v->winU = (uint16_t) (s->tww | s->twx << 5);
	v->winV = (uint16_t) (s->twh | s->twy << 5);
}

// The texels a primitive reads (u0, v0 to u1, v1 in its page) and its CLUT are read from the sample copy:
// brought up to date first if drawn on. (One texel more each side for filtering; with a texture window,
// the page's whole width or height.)
static void needTexture(struct Glr* r, const struct GlrState* s, int32_t u0, int32_t v0, int32_t u1, int32_t v1) {
	if (s->tww) u0 = 0, u1 = 255;
	if (s->twh) v0 = 0, v1 = 255;
	int shift = s->texMode < 2 ? 2 - (int) s->texMode : 0;
	int32_t x0 = (u0 > 0 ? u0 - 1 : 0) >> shift, x1 = ((u1 < 255 ? u1 + 1 : 255) >> shift) + 1;
	int32_t y0 = v0 > 0 ? v0 - 1 : 0, y1 = (v1 < 255 ? v1 + 1 : 255) + 1;
	needSample(r, (int32_t) s->texPageX + x0, (int32_t) s->texPageY + y0, x1 - x0, y1 - y0);
	if (s->texMode < 2) needSample(r, (int32_t) (s->clut & 63) * 16, (int32_t) (s->clut >> 6) & 511, s->texMode ? 256 : 16, 1);
}

// Semi-transparent textured primitives go twice: opaque texels unblended, then the semi-transparent
// ones blended. Without semi-transparency, the mask test keeps masked pixels.
static void emit(struct Glr* r, const struct GlrState* s, const struct Vertex* v, int n, bool textured, int32_t bx0, int32_t by0,
                 int32_t bx1, int32_t by1) {
	int32_t clip[4];
	clipOf(s, clip);
	if (glrLogFile) {
		fprintf(glrLogFile, "prim n=%d bbox %d,%d-%d,%d flags %x blend %d maskEval %d page %d,%d mode %u clut %x win %u,%u,%u,%u clip %d,%d-%d,%d\n", n, bx0, by0, bx1, by1,
		        v[0].flags, s->blend, s->maskEval, s->texPageX, s->texPageY, s->texMode, s->clut, s->tww, s->twh, s->twx, s->twy,
		        clip[0], clip[1], clip[2], clip[3]);
		for (int i = 0; i < n; i++) {
			fprintf(glrLogFile, "  v %d,%d planes", v[i].x / 16, v[i].y / 16);
			for (int k = 0; k < 15; k++) fprintf(glrLogFile, " %08x", v[i].plane[k]);
			fprintf(glrLogFile, "\n");
		}
	}
	int opaque = s->maskEval ? BLEND_KEEP_MASKED : BLEND_NONE;
	if (r->depth && memcmp(clip, r->depthClip, sizeof r->depthClip)) {
		// A new drawing area (the next frame's, mostly): nothing in it is near yet
		flush(r);
		memcpy(r->depthClip, clip, sizeof r->depthClip);
		depthCleared(r, clip[0], clip[1], clip[2] - clip[0], clip[3] - clip[1]);
	}
	// PGXP's 3D: opaque texels write their depth, blended ones only test it
	bool deep = (v[0].flags & F_DEPTH) != 0;
	int depthOpaque = deep ? DEPTH_TEST_WRITE : DEPTH_FAR, depthBlend = deep ? DEPTH_TEST : DEPTH_FAR;
	int kind = textured ? 1 + (s->texMode < 2 ? s->texMode : 2) : 0;
	struct Vertex skipped[6];
	if (s->skip >= 0) {
		memcpy(skipped, v, (size_t) n * sizeof *v);
		for (int i = 0; i < n; i++) skipped[i].flags |= F_SKIP | (s->skip ? F_SKIP_ODD : 0);
		v = skipped;
	}
	if (s->blend < 0) {
		memcpy(add(r, n, opaque, depthOpaque, kind, clip), v, (size_t) n * sizeof *v);
	} else {
		// Mode 0 with the mask test isn't done: it blends without
		int blend = s->maskEval && s->blend ? BLEND_MASKED + s->blend : s->blend;
		uint16_t semi = (uint16_t) ((textured ? F_SEMI_TEXELS : 0) | (s->blend == 0 ? F_SCALED : 0) | (s->blend == 3 ? F_QUARTER : 0));
		if (textured) {
			struct Vertex* o = add(r, n, opaque, depthOpaque, kind, clip);
			memcpy(o, v, (size_t) n * sizeof *v);
			for (int i = 0; i < n; i++) o[i].flags |= F_OPAQUE_TEXELS;
		}
		struct Vertex* t = add(r, n, blend, depthBlend, kind, clip);
		memcpy(t, v, (size_t) n * sizeof *v);
		for (int i = 0; i < n; i++) t[i].flags |= semi;
	}
	if (bx0 < clip[0]) bx0 = clip[0];
	if (by0 < clip[1]) by0 = clip[1];
	if (bx1 > clip[2]) bx1 = clip[2];
	if (by1 > clip[3]) by1 = clip[3];
	markDirty(r, bx0, by0, bx1, by1);
}

static void setPlanes(struct Vertex* v, const struct GlrPlane planes[5]) {
	for (int i = 0; i < 5; i++) {
		v->plane[i] = planes[i].base;
		v->plane[5 + i] = planes[i].dx;
		v->plane[10 + i] = planes[i].dy;
	}
	v->plane[15] = 0;
}

// The Fast shader's values a little past the exact ones, so that a value falling on a whole number
// (as a scaled-up texel's edge does) comes out on the same side as the console's after interpolation.
#define FAST_BIAS (1.0f / 512)

// A plane's value at VRAM pixel x, y (its fraction too), for the Fast shader's interpolated values.
static float planeAt(const struct GlrPlane* plane, int32_t x, int32_t y) {
	return (float) (plane->base + plane->dx * (uint32_t) x + plane->dy * (uint32_t) y) / 16777216.0f + FAST_BIAS;
}

void glrTriangle(struct Glr* r, const struct GlrState* s, const int32_t xy[3][2], const struct GlrPlane planes[5], const int32_t uvRect[4],
                 bool textured, bool raw, bool dither, const struct GlrPrecise* precise) {
	if (textured) needTexture(r, s, uvRect[0], uvRect[1], uvRect[2], uvRect[3]);
	struct Vertex v[3];
	uint16_t flags = (uint16_t) ((textured ? F_TEXTURED : 0) | (raw ? F_RAW : 0) | (dither ? F_DITHER : 0) | (s->maskSet ? F_MASK : 0) |
	                             (precise ? F_PRECISE : 0));
	int32_t x0 = xy[0][0], x1 = xy[0][0], y0 = xy[0][1], y1 = xy[0][1];
	float bounds[4] = { (float) uvRect[0], (float) uvRect[1], (float) uvRect[2], (float) uvRect[3] };
	for (int i = 0; i < 3; i++) {
		int32_t px = xy[i][0], py = xy[i][1];
		v[i].x = (int16_t) (px * 16);
		v[i].y = (int16_t) (py * 16);
		v[i].uvw[0] = v[i].uvw[1] = 0;
		v[i].uvw[2] = 1;
		v[i].rgb[0] = v[i].rgb[1] = v[i].rgb[2] = 0;
		if (precise) {
			v[i].x = (int16_t) lroundf(precise->x[i] * 16);
			v[i].y = (int16_t) lroundf(precise->y[i] * 16);
			v[i].uvw[0] = precise->u[i];
			v[i].uvw[1] = precise->v[i];
			v[i].uvw[2] = precise->w[i];
			v[i].flags = flags | (precise->perspective ? F_PERSPECTIVE : 0) | (precise->depth && r->depth ? F_DEPTH : 0);
			memcpy(v[i].rgb, precise->rgb[i], sizeof v[i].rgb);
			px = (int32_t) floorf(precise->x[i]);
			py = (int32_t) floorf(precise->y[i]);
		}
		memcpy(v[i].bounds, bounds, sizeof bounds);
		if (!precise) v[i].flags = flags;
		if (!precise && (r->options & GLR_FAST)) {
			v[i].flags |= F_PRECISE;
			v[i].uvw[0] = planeAt(&planes[0], px, py);
			v[i].uvw[1] = planeAt(&planes[1], px, py);
			for (int k = 0; k < 3; k++) v[i].rgb[k] = planeAt(&planes[2 + k], px, py);
		}
		texInfo(s, &v[i]);
		setPlanes(&v[i], planes);
		if (px < x0) x0 = px;
		if (px > x1) x1 = px;
		if (py < y0) y0 = py;
		if (py > y1) y1 = py;
	}
	emit(r, s, v, 3, textured, x0, y0, x1 + 2, y1 + 2);
}

// A constant's plane.
static struct GlrPlane flat(uint32_t value) {
	return (struct GlrPlane) { value << 24 | 1u << 23, 0, 0 };
}

void glrSprite(struct Glr* r, const struct GlrState* s, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t u, uint32_t v, uint32_t color,
               bool flipX, bool flipY, bool textured, bool raw) {
	if (w <= 0 || h <= 0) return;
	// u steps by one a pixel across (down with a flip, from u | 1), v by one a line
	uint32_t u0 = flipX ? (u | 1) : u, du = flipX ? ~0u : 1, dv = flipY ? ~0u : 1;
	struct GlrPlane planes[5] = { { ((u0 - du * (uint32_t) x) << 24) | 1u << 23, du << 24, 0 },
	                              { ((v - dv * (uint32_t) y) << 24) | 1u << 23, 0, dv << 24 },
	                              flat(color & 0xFF), flat(color >> 8 & 0xFF), flat(color >> 16 & 0xFF) };
	struct Vertex q = { 0 };
	q.flags = (uint16_t) ((textured ? F_TEXTURED : 0) | (raw ? F_RAW : 0) | (s->maskSet ? F_MASK : 0));
	// (the texels it covers, for filtering)
	uint32_t ue = u0 + du * (uint32_t) (w - 1), ve = v + dv * (uint32_t) (h - 1);
	q.bounds[0] = (float) ((flipX ? ue : u0) & 255);
	q.bounds[1] = (float) ((flipY ? ve : v) & 255);
	q.bounds[2] = (float) ((flipX ? u0 : ue) & 255);
	q.bounds[3] = (float) ((flipY ? v : ve) & 255);
	// (a sprite past its page's edge wraps to its start: all of that side is read)
	if (textured) {
		bool wrapU = q.bounds[2] < q.bounds[0], wrapV = q.bounds[3] < q.bounds[1];
		needTexture(r, s, wrapU ? 0 : (int32_t) q.bounds[0], wrapV ? 0 : (int32_t) q.bounds[1], wrapU ? 255 : (int32_t) q.bounds[2],
		            wrapV ? 255 : (int32_t) q.bounds[3]);
	}
	if (q.bounds[2] < q.bounds[0]) q.bounds[2] = 255;
	if (q.bounds[3] < q.bounds[1]) q.bounds[3] = 255;
	q.uvw[2] = 1;
	texInfo(s, &q);
	setPlanes(&q, planes);
	struct Vertex c[4];
	for (int i = 0; i < 4; i++) {
		c[i] = q;
		c[i].x = (int16_t) ((i & 1 ? x + w : x) * 16);
		c[i].y = (int16_t) ((i & 2 ? y + h : y) * 16);
		if (r->options & GLR_FAST) {
			// (u and v counted with their signs, so that a flipped sprite's coordinates below 0 interpolate)
			c[i].flags |= F_PRECISE;
			c[i].uvw[0] = (float) ((int32_t) u0 + (flipX ? -1 : 1) * (i & 1 ? w : 0)) + 0.5f + FAST_BIAS;
			c[i].uvw[1] = (float) ((int32_t) v + (flipY ? -1 : 1) * (i & 2 ? h : 0)) + 0.5f + FAST_BIAS;
			for (int k = 0; k < 3; k++) c[i].rgb[k] = (float) (color >> 8 * k & 0xFF) + 0.5f + FAST_BIAS;
		}
	}
	struct Vertex t[6] = { c[0], c[1], c[2], c[1], c[3], c[2] };
	emit(r, s, t, 6, textured, x, y, x + w, y + h);
}

void glrLine(struct Glr* r, const struct GlrState* s, const struct GlrVertex in[2], bool dither) {
	struct GlrVertex p[2] = { in[0], in[1] };
	int32_t adx = abs(p[1].x - p[0].x), ady = abs(p[1].y - p[0].y), k = adx > ady ? adx : ady;
	if (adx >= 1024 || ady >= 512) return;
	if (p[0].x >= p[1].x && k) {
		struct GlrVertex t = p[0];
		p[0] = p[1];
		p[1] = t;
	}
	// The GPU's color steps (12 fraction bits) along the line, as planes over the major axis
	bool xMajor = adx >= ady && adx;
	int32_t dir = xMajor ? 1 : (p[1].y >= p[0].y ? 1 : -1), origin = xMajor ? p[0].x : p[0].y;
	uint32_t c0[3] = { p[0].r, p[0].g, p[0].b }, c1[3] = { p[1].r, p[1].g, p[1].b };
	struct GlrPlane planes[5] = { flat(0), flat(0) };
	for (int i = 0; i < 3; i++) {
		uint32_t step = k ? (uint32_t) ((int32_t) ((c1[i] - c0[i]) << 12) / k) : 0, start = c0[i] << 12 | 1u << 11;
		uint32_t d = (uint32_t) dir * (step << 12);
		planes[2 + i] = (struct GlrPlane) { (start << 12) - d * (uint32_t) origin, xMajor ? d : 0, xMajor ? 0 : d };
	}
	struct Vertex q = { 0 };
	q.uvw[2] = 1;
	q.flags = (uint16_t) ((dither ? F_DITHER : 0) | (s->maskSet ? F_MASK : 0));
	texInfo(s, &q);
	setPlanes(&q, planes);
	// A quad a pixel thick around the line, across its minor axis, ending half a pixel past its ends
	int32_t dx = p[1].x - p[0].x, dy = p[1].y - p[0].y;
	bool wide = adx >= ady;
	int32_t ex = k ? dx * 8 / k : 8, ey = k ? dy * 8 / k : 0;
	struct Vertex c[4];
	for (int i = 0; i < 4; i++) {
		const struct GlrVertex* e = &p[i >> 1];
		int32_t along = i >> 1 ? 1 : -1, side = (i & 1) ? 8 : -8;
		c[i] = q;
		c[i].x = (int16_t) (e->x * 16 + along * ex + (wide ? 0 : side));
		c[i].y = (int16_t) (e->y * 16 + along * ey + (wide ? side : 0));
		if (r->options & GLR_FAST) {
			c[i].flags |= F_PRECISE;
			c[i].rgb[0] = (float) e->r + 0.5f + FAST_BIAS;
			c[i].rgb[1] = (float) e->g + 0.5f + FAST_BIAS;
			c[i].rgb[2] = (float) e->b + 0.5f + FAST_BIAS;
		}
	}
	struct Vertex t[6] = { c[0], c[1], c[2], c[1], c[3], c[2] };
	int32_t x0 = p[0].x < p[1].x ? p[0].x : p[1].x, y0 = p[0].y < p[1].y ? p[0].y : p[1].y;
	emit(r, s, t, 6, false, x0, y0, x0 + adx + 1, y0 + ady + 1);
}

// A rectangle split where it wraps around VRAM's edges: up to 4 pieces (x, y, w, h).
static int pieces(int32_t x, int32_t y, int32_t w, int32_t h, int32_t out[4][4]) {
	int n = 0;
	x &= 1023;
	y &= 511;
	for (int py = 0; py < 2; py++) {
		int32_t ys = py ? 0 : y, hs = py ? y + h - 512 : (y + h > 512 ? 512 - y : h);
		if (hs <= 0) continue;
		for (int px = 0; px < 2; px++) {
			int32_t xs = px ? 0 : x, ws = px ? x + w - 1024 : (x + w > 1024 ? 1024 - x : w);
			if (ws <= 0) continue;
			out[n][0] = xs;
			out[n][1] = ys;
			out[n][2] = ws;
			out[n][3] = hs;
			n++;
		}
	}
	return n;
}

// VRAM written other than by drawing: its depth is as far as it goes (the target framebuffer is bound,
// the scissor test on)
static void clearDepth(struct Glr* r, const int32_t p[4]) {
	struct Gl* gl = &r->gl;
	int s = r->scale;
	if (!r->depth) return;
	gl->ClearDepthf(1.0f);
	gl->Scissor(p[0] * s, p[1] * s, p[2] * s, p[3] * s);
	gl->Clear(GL_DEPTH_BUFFER_BIT);
}

void glrFill(struct Glr* r, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, int skip) {
	if (glrLogFile) fprintf(glrLogFile, "fill %d,%d %dx%d %06x skip %d\n", x, y, w, h, color, skip);
	r->stats[GLR_FILLS]++;
	if (skip >= 0) {
		// Every other line: drawn as rectangles, without the clip area or the mask
		struct GlrState s = { 0, 0, 1023, 511, 0, 0, 0, 0, 0, 0, 0, false, false, false, -1, 0, skip };
		int32_t p[4][4];
		for (int i = pieces(x, y, w, h, p); i-- > 0;) glrSprite(r, &s, p[i][0], p[i][1], p[i][2], p[i][3], 0, 0, color & 0xF8F8F8, false, false, false, true);
		return;
	}
	flush(r);
	struct Gl* gl = &r->gl;
	int s = r->scale;
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->targetFb);
	gl->ClearColor(((float) (color & 0xF8) + 0.25f) / 255.0f, ((float) (color >> 8 & 0xF8) + 0.25f) / 255.0f, ((float) (color >> 16 & 0xF8) + 0.25f) / 255.0f, 0);
	gl->Enable(GL_SCISSOR_TEST);
	int32_t p[4][4];
	for (int i = pieces(x, y, w, h, p); i-- > 0;) {
		gl->Scissor(p[i][0] * s, p[i][1] * s, p[i][2] * s, p[i][3] * s);
		gl->Clear(GL_COLOR_BUFFER_BIT);
		markDirty(r, p[i][0], p[i][1], p[i][0] + p[i][2], p[i][1] + p[i][3]);
	}
	gl->Disable(GL_SCISSOR_TEST);
	depthCleared(r, x, y, w, h);
	markStale(r, x, y, w, h);
}

// A blit program pass over the target pixels of rectangle (x, y, w, h) in VRAM pixels.
static void blitKind(struct Glr* r, int kind, bool mask, int flip) {
	struct Gl* gl = &r->gl;
	gl->UseProgram(r->blit[kind]);
	gl->Uniform1i(r->blitMask[kind], mask);
	gl->Uniform1i(r->blitFlip[kind], flip);
}

static void blitPass(struct Glr* r, int kind, int32_t x, int32_t y, int32_t w, int32_t h, int32_t sx, int32_t sy, bool mask) {
	struct Gl* gl = &r->gl;
	int s = r->scale;
	gl->Viewport(x * s, y * s, w * s, h * s);
	blitKind(r, kind, mask, 0);
	gl->Uniform4iv(r->blitRect[kind], 1, (const GLint[4]) { x * s, y * s, sx, sy });
	gl->DrawArrays(GL_TRIANGLES, 0, 3);
}

static void useBlit(struct Glr* r, GLuint fb) {
	struct Gl* gl = &r->gl;
	gl->BindFramebuffer(GL_FRAMEBUFFER, fb);
	gl->ActiveTexture(GL_TEXTURE0 + 1);
	gl->BindTexture(GL_TEXTURE_2D, r->words);
	gl->ActiveTexture(GL_TEXTURE0);
	gl->BindTexture(GL_TEXTURE_2D, r->sample);
	gl->BindVertexArray(r->vao);
}

static void depthCleared(struct Glr* r, int32_t x, int32_t y, int32_t w, int32_t h) {
	if (!r->depth) return;
	struct Gl* gl = &r->gl;
	gl->BindFramebuffer(GL_FRAMEBUFFER, drawFb(r));
	gl->Enable(GL_SCISSOR_TEST);
	int32_t p[4][4];
	for (int i = pieces(x, y, w, h, p); i-- > 0;) clearDepth(r, p[i]);
	gl->Disable(GL_SCISSOR_TEST);
}

void glrCopy(struct Glr* r, int32_t sx, int32_t sy, int32_t dx, int32_t dy, int32_t w, int32_t h, bool maskSet, bool maskEval) {
	if (glrLogFile) fprintf(glrLogFile, "copy %d,%d -> %d,%d %dx%d\n", sx, sy, dx, dy, w, h);
	r->stats[GLR_COPIES]++;
	if (sx == dx && sy == dy && !maskSet) return;
	needSample(r, sx, sy, w, h);
	flush(r);
	useBlit(r, r->targetFb);
	setBlend(&r->gl, maskEval ? BLEND_KEEP_MASKED : BLEND_NONE);
	int32_t p[4][4];
	for (int i = pieces(dx, dy, w, h, p); i-- > 0;) {
		blitPass(r, 1, p[i][0], p[i][1], p[i][2], p[i][3], (sx + p[i][0] - (dx & 1023)) & 1023, (sy + p[i][1] - (dy & 511)) & 511, maskSet);
		markDirty(r, p[i][0], p[i][1], p[i][0] + p[i][2], p[i][1] + p[i][3]);
	}
	r->gl.Disable(GL_BLEND);
	depthCleared(r, dx, dy, w, h);
	markStale(r, dx, dy, w, h);
}

void glrUpload(struct Glr* r, const uint16_t* vram, int32_t x, int32_t y, int32_t w, int32_t h) {
	if (glrLogFile) fprintf(glrLogFile, "upload %d,%d %dx%d\n", x, y, w, h);
	r->stats[GLR_UPLOADS]++;
	flush(r);
	struct Gl* gl = &r->gl;
	r->words = r->wordsRing[r->wordsAt = (r->wordsAt + 1) % 4];
	int32_t p[4][4];
	int n = pieces(x, y, w, h, p);
	// At 1x the words go into VRAM's image itself, otherwise through a pass scaling them up
	gl->ActiveTexture(GL_TEXTURE0 + 1);
	gl->BindTexture(GL_TEXTURE_2D, r->scale == 1 ? r->target : r->words);
	gl->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
	for (int i = 0; i < n; i++) {
		uint32_t* row = r->staging;
		for (int32_t y = 0; y < p[i][3]; y++) {
			const uint16_t* src = &vram[(p[i][1] + y) * 1024 + p[i][0]];
			for (int32_t x = 0; x < p[i][2]; x++) {
				uint32_t w = src[x];
				row[y * p[i][2] + x] = (w & 31) << 3 | ((w >> 5) & 31) << 11 | ((w >> 10) & 31) << 19 | (w >> 15) * 0xFF000000u;
			}
		}
		gl->TexSubImage2D(GL_TEXTURE_2D, 0, p[i][0], p[i][1], p[i][2], p[i][3], GL_RGBA, GL_UNSIGNED_BYTE, row);
	}
	depthCleared(r, x, y, w, h);
	markStale(r, x, y, w, h);
	if (r->scale == 1) {
		for (int i = 0; i < n; i++) markDirty(r, p[i][0], p[i][1], p[i][0] + p[i][2], p[i][1] + p[i][3]);
		return;
	}
	useBlit(r, r->targetFb);
	for (int i = 0; i < n; i++) {
		blitPass(r, 0, p[i][0], p[i][1], p[i][2], p[i][3], 0, 0, false);
		markDirty(r, p[i][0], p[i][1], p[i][0] + p[i][2], p[i][1] + p[i][3]);
	}
}

// The surfaces the options ask for: the multisampled VRAM (MSAA) and the PGXP depth buffer (beside
// what polygons are drawn into). Made anew when those options change.
static void surfaces(struct Glr* r, int samples, bool depth) {
	struct Gl* gl = &r->gl;
	if (r->msaaFb) gl->DeleteFramebuffers(1, &r->msaaFb);
	if (r->msaaColor) gl->DeleteRenderbuffers(1, &r->msaaColor);
	if (r->depth) {
		gl->BindFramebuffer(GL_FRAMEBUFFER, r->targetFb);
		gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
		gl->DeleteRenderbuffers(1, &r->depth);
	}
	r->msaaFb = r->msaaColor = r->depth = 0;
	r->samples = 1;
	int w = 1024 * r->scale, h = 512 * r->scale;
	if (samples > 1 && gl->RenderbufferStorageMultisample && gl->GenRenderbuffers) {
		gl->GenRenderbuffers(1, &r->msaaColor);
		gl->BindRenderbuffer(GL_RENDERBUFFER, r->msaaColor);
		gl->RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
		gl->GenFramebuffers(1, &r->msaaFb);
		gl->BindFramebuffer(GL_FRAMEBUFFER, r->msaaFb);
		gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r->msaaColor);
		if (gl->CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			gl->DeleteFramebuffers(1, &r->msaaFb);
			gl->DeleteRenderbuffers(1, &r->msaaColor);
			r->msaaFb = r->msaaColor = 0;
		} else {
			r->samples = samples;
			memset(r->stale, 0xFF, sizeof r->stale);
		}
	}
	if (depth && gl->ClearDepthf) {
		gl->GenRenderbuffers(1, &r->depth);
		gl->BindRenderbuffer(GL_RENDERBUFFER, r->depth);
		if (r->msaaFb) gl->RenderbufferStorageMultisample(GL_RENDERBUFFER, r->samples, GL_DEPTH24_STENCIL8, w, h);
		else gl->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
		gl->BindFramebuffer(GL_FRAMEBUFFER, drawFb(r));
		gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, r->depth);
		if (gl->CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
			gl->DeleteRenderbuffers(1, &r->depth);
			r->depth = 0;
		} else {
			gl->ClearDepthf(1.0f);
			gl->Clear(GL_DEPTH_BUFFER_BIT);
		}
	}
	memset(r->depthClip, 0, sizeof r->depthClip);
}

void glrTexrep(struct Glr* r, struct Texrep* t) {
	struct Gl* gl = &r->gl;
	for (int i = 0; i < r->replacedCount; i++) gl->DeleteTextures(1, &r->replaced[i].texture);
	r->replacedCount = 0;
	texrepDestroy(r->texrep);
	r->texrep = t;
}

// A replacement's texture: made from its PNG the first time, kept among the most recently used.
static GLuint replacement(struct Glr* r, int32_t w, int32_t h, uint64_t hash) {
	struct Gl* gl = &r->gl;
	int n = r->replacedCount, i = 0;
	while (i < n && !(r->replaced[i].hash == hash && r->replaced[i].w == w && r->replaced[i].h == h)) i++;
	if (i == n) {
		int pw, ph;
		uint8_t* pixels = texrepLoad(r->texrep, w, h, hash, &pw, &ph);
		if (!pixels) return 0;
		GLuint t = texture(gl, GL_RGBA8, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE);
		gl->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
		gl->TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		// Filtered when it has more detail than the words it replaces
		GLint filter = pw > w || ph > h ? GL_LINEAR : GL_NEAREST;
		gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		free(pixels);
		if (n == (int) (sizeof r->replaced / sizeof *r->replaced)) gl->DeleteTextures(1, &r->replaced[--n].texture);
		else r->replacedCount++;
		i = n;
		r->replaced[i].hash = hash;
		r->replaced[i].w = w;
		r->replaced[i].h = h;
		r->replaced[i].texture = t;
	}
	// (to the front)
	__typeof__(r->replaced[0]) e = r->replaced[i];
	memmove(&r->replaced[1], &r->replaced[0], (size_t) i * sizeof e);
	r->replaced[0] = e;
	return e.texture;
}

void glrUploaded(struct Glr* r, const uint16_t* vram, int32_t x, int32_t y, int32_t w, int32_t h) {
	glrUpload(r, vram, x, y, w, h);
	if (!r->texrep || w < 8 || h < 8 || w > 1024 || h > 512) return;
	uint64_t hash = texrepHash(vram, x, y, w, h);
	// (dumped from 16x16 up: smaller ones are mostly palettes and bits of text)
	if (w >= 16 && h >= 16) texrepDump(r->texrep, vram, x, y, w, h, hash);
	if (!texrepHas(r->texrep, w, h, hash) || x + w > 1024 || y + h > 512) return;
	GLuint t = replacement(r, w, h, hash);
	if (!t) return;
	struct Gl* gl = &r->gl;
	// The words' semi-transparency bits come from the words texture: at 1x it's not been filled
	if (r->scale == 1) {
		gl->ActiveTexture(GL_TEXTURE0 + 1);
		gl->BindTexture(GL_TEXTURE_2D, r->words);
		uint32_t* row = r->staging;
		for (int32_t j = 0; j < h; j++) {
			for (int32_t i = 0; i < w; i++) {
				uint32_t v = vram[(y + j) * 1024 + x + i];
				row[j * w + i] = (v & 31) << 3 | ((v >> 5) & 31) << 11 | ((v >> 10) & 31) << 19 | (v >> 15) * 0xFF000000u;
			}
		}
		gl->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
		gl->TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, row);
	}
	useBlit(r, r->targetFb);
	gl->BindTexture(GL_TEXTURE_2D, t);
	blitPass(r, 6, x, y, w, h, w * r->scale, h * r->scale, false);
	gl->BindTexture(GL_TEXTURE_2D, r->sample);
	markDirty(r, x, y, x + w, y + h);
	markStale(r, x, y, w, h);
}

void glrOptions(struct Glr* r, int options) {
	if (options == r->options) return;
	flush(r);
	int was = r->options;
	r->options = options;
	if ((was ^ options) & (GLR_DEPTH | GLR_MSAA_MASK)) surfaces(r, 1 << (options >> GLR_MSAA_SHIFT & 3), options & GLR_DEPTH);
	char error[256];
	if (drawProgram(r, error, sizeof error)) warmUp(r, false);
}

void glrStats(struct Glr* r, uint64_t stats[GLR_STATS]) {
	memcpy(stats, r->stats, sizeof r->stats);
}

// The picture into framebuffer fb (flip lines high, upside down, unless 0), at scale.
static void picturePass(struct Glr* r, GLuint fb, int flip) {
	struct Gl* gl = &r->gl;
	if (r->pictureOff) {
		gl->BindFramebuffer(GL_FRAMEBUFFER, fb);
		gl->ClearColor(0, 0, 0, 1);
		gl->Clear(GL_COLOR_BUFFER_BIT);
		return;
	}
	bool down = (r->options & GLR_DOWNSAMPLE) && r->scale > 1;
	int w = down ? r->fullW : r->pictureW, h = down ? r->fullH : r->pictureH;
	// The picture reads VRAM's image itself
	useBlit(r, fb);
	gl->BindTexture(GL_TEXTURE_2D, r->target);
	gl->Viewport(0, 0, w, h);
	bool wraps = (r->pictureX & 1023) + (w + r->scale - 1) / r->scale > 1024 ||
		(r->pictureY & 511) + (h + r->scale - 1) / r->scale > 512;
	// General signed modulo per output pixel is expensive at 3x on V3D.
	// The separate program omits it when the picture lies wholly within VRAM.
	int kind = r->picture24 ? (r->options & GLR_CHROMA ? 4 : 3) : wraps ? 2 : 7;
	blitKind(r, kind, false, flip);
	gl->Uniform4iv(r->blitRect[kind], 1, (const GLint[4]) { 0, 0, r->pictureX & 1023, r->pictureY & 511 });
	gl->DrawArrays(GL_TRIANGLES, 0, 3);
}

// The picture made now if it was left for later.
static void pictureMade(struct Glr* r) {
	if (!r->pending) return;
	picturePass(r, r->pictureFb, 0);
	r->pending = false;
}

void glrPicture(struct Glr* r, int32_t x, int32_t y, int32_t width, int32_t height, bool mode24, bool off) {
	r->stats[GLR_FRAMES]++;
	flush(r);
	struct Gl* gl = &r->gl;
	int s = r->scale;
	if (width < 1) width = 1;
	if (height < 1) height = 1;
	// Downsampled, the picture is made at scale and averaged down to the GPU's own size
	bool down = (r->options & GLR_DOWNSAMPLE) && s > 1;
	int ps = down ? 1 : s;
	if (width * ps != r->pictureW || height * ps != r->pictureH) {
		if (r->picture) {
			gl->DeleteTextures(1, &r->picture);
			gl->DeleteFramebuffers(1, &r->pictureFb);
		}
		r->pictureW = width * ps;
		r->pictureH = height * ps;
		r->picture = texture(gl, GL_RGBA8, r->pictureW, r->pictureH, GL_RGBA, GL_UNSIGNED_BYTE);
		r->pictureFb = framebuffer(gl, r->picture);
	}
	if (down && (width * s != r->fullW || height * s != r->fullH)) {
		if (r->full) {
			gl->DeleteTextures(1, &r->full);
			gl->DeleteFramebuffers(1, &r->fullFb);
		}
		r->fullW = width * s;
		r->fullH = height * s;
		r->full = texture(gl, GL_RGBA8, r->fullW, r->fullH, GL_RGBA, GL_UNSIGNED_BYTE);
		r->fullFb = framebuffer(gl, r->full);
	}
	r->pictureX = x, r->pictureY = y, r->picture24 = mode24, r->pictureOff = off;
	// (made where the frontend asks for it)
	r->pending = r->later && !down;
	if (r->pending) return;
	picturePass(r, down ? r->fullFb : r->pictureFb, 0);
	if (down) {
		gl->BindFramebuffer(GL_FRAMEBUFFER, r->pictureFb);
		gl->BindTexture(GL_TEXTURE_2D, r->full);
		gl->Viewport(0, 0, r->pictureW, r->pictureH);
		blitKind(r, 5, false, 0);
		gl->DrawArrays(GL_TRIANGLES, 0, 3);
	}
}

void glrCrosshair(struct Glr* r, float x, float y, uint32_t color) {
	struct Gl* gl = &r->gl;
	if (!r->picture) return;
	pictureMade(r);
	int cx = (int) (x * (float) r->pictureW), cy = (int) (y * (float) r->pictureH);
	int arm = r->pictureH / 40 + 2, thick = r->scale > 1 ? r->scale : 1;
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->pictureFb);
	gl->Viewport(0, 0, r->pictureW, r->pictureH);
	gl->ClearColor((float) (color >> 16 & 255) / 255.0f, (float) (color >> 8 & 255) / 255.0f, (float) (color & 255) / 255.0f, 1);
	gl->Enable(GL_SCISSOR_TEST);
	gl->Scissor(cx - arm, cy - thick / 2, arm * 2 + 1, thick);
	gl->Clear(GL_COLOR_BUFFER_BIT);
	gl->Scissor(cx - thick / 2, cy - arm, thick, arm * 2 + 1);
	gl->Clear(GL_COLOR_BUFFER_BIT);
	gl->Disable(GL_SCISSOR_TEST);
}

unsigned glrPictureFramebuffer(struct Glr* r, int* width, int* height) {
	*width = r->pictureW;
	*height = r->pictureH;
	return r->pictureFb;
}

void glrPictureLater(struct Glr* r, bool later) {
	r->later = later;
}

void* glrPictureInto(struct Glr* r, unsigned texture) {
	struct Gl* gl = &r->gl;
	if (!r->intoFb) gl->GenFramebuffers(1, &r->intoFb);
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->intoFb);
	gl->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	if (r->pending) {
		picturePass(r, r->intoFb, r->pictureH);
		r->pending = false;
	} else {
		glrShow(r, r->intoFb, true);
	}
	void* sync = gl->FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	gl->Flush();
	return sync;
}

unsigned glrPictureShared(struct Glr* r, void** sync) {
	struct Gl* gl = &r->gl;
	pictureMade(r);
	*sync = gl->FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	gl->Flush();
	return r->picture;
}

void glrWaitShared(struct Glr* r, void* sync) {
	struct Gl* gl = &r->gl;
	gl->WaitSync(sync, 0, UINT64_MAX);
	gl->DeleteSync(sync);
}

void glrShow(struct Glr* r, unsigned framebuffer, bool flip) {
	struct Gl* gl = &r->gl;
	pictureMade(r);
	gl->BindFramebuffer(GL_READ_FRAMEBUFFER, r->pictureFb);
	gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
	gl->BlitFramebuffer(0, 0, r->pictureW, r->pictureH, 0, flip ? r->pictureH : 0, r->pictureW, flip ? 0 : r->pictureH,
	                    GL_COLOR_BUFFER_BIT, GL_NEAREST);
	gl->BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

void glrReadPicture(struct Glr* r, uint32_t* pixels) {
	struct Gl* gl = &r->gl;
	pictureMade(r);
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->pictureFb);
	gl->PixelStorei(GL_PACK_ALIGNMENT, 4);
	gl->ReadPixels(0, 0, r->pictureW, r->pictureH, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	for (int i = 0; i < r->pictureW * r->pictureH; i++) {
		uint32_t c = pixels[i];
		pixels[i] = (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
	}
}

void glrReadVram(struct Glr* r, uint16_t* vram) {
	flush(r);
	struct Gl* gl = &r->gl;
	int s = r->scale;
	uint8_t* row = malloc((size_t) 1024 * s * 4);
	if (!row) return;
	gl->BindFramebuffer(GL_FRAMEBUFFER, r->targetFb);
	gl->PixelStorei(GL_PACK_ALIGNMENT, 4);
	for (int y = 0; y < 512; y++) {
		gl->ReadPixels(0, y * s + s / 2, 1024 * s, 1, GL_RGBA, GL_UNSIGNED_BYTE, row);
		for (int x = 0; x < 1024; x++) {
			const uint8_t* c = &row[(x * s + s / 2) * 4];
			vram[y * 1024 + x] = (uint16_t) (c[0] >> 3 | (c[1] >> 3) << 5 | (c[2] >> 3) << 10 | (c[3] >> 7) << 15);
		}
	}
	free(row);
}
