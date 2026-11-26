# Roadmap

## Core options: parity with SwanStation's list

What each of SwanStation's libretro options does for the player, and where armPSX stands. Only the
option list was read, never its code.

| Area | SwanStation options | armPSX now | Plan |
|---|---|---|---|
| CPU | Execution mode (interpreter, cached interpreter, recompiler) | Recompiler or Interpreter option | done |
| CPU | Overclocking 50-290% | CPU clock 50-400% (Fast and Balanced, recompiler) | the interpreter's and Exact's clock |
| CPU | (none) | modes Exact (Mednafen-equivalent), Balanced (SwanStation-equivalent: a cycle per instruction plus bus time, coarse device timing), Fast (PCSX-ReARMed-equivalent, the default); x86 recompiler for Balanced/Fast, ARM still runs Exact's blocks | ARM recompiler for Balanced/Fast; register caching on ARM |
| CPU | Recompiler icache, block linking, fast memory (+ rewrite) | always exact icache; links on; RAM fast path inline | nothing to expose |
| Console | Region (auto/J/U/PAL), per-region BIOS, fast boot, 8 MB dev RAM | region option, BIOS by region, fast boot | 8 MB dev RAM if asked |
| CD-ROM | Region check, read thread, preload/pre-cache CHD, readahead, mute CD audio, read speedup 1-10x, seek speedup | read speed 1-10x, seek speed 1-16x, CD audio off; CHD hunks decoded ahead on a thread | preload; region check off |
| CD-ROM | Apply image patches (PPF) | .ppf (v1-3) and LibCrypt .sbi beside the image | done |
| Video | Renderer (software, OpenGL, Vulkan, D3D), resolution scale 1-16x, MSAA, true colour, scaled dithering, texture filtering, downsampling, shader precompile, threaded software | software (threaded), OpenGL and Vulkan at 1-8x, 24-bit picture option | texture filtering, MSAA, scaled dithering, true colour in GL |
| Video | PGXP (geometry, culling, perspective textures/colours, depth buffer, vertex cache, CPU mode, tolerance) | Beetle PSX's PGXP: memory or memory + CPU, vertex cache, perspective textures and colours, culling (GL/Vulkan) | depth buffer |
| Video | Widescreen hack, disable interlacing, force NTSC timings, 24-bit 4:3, 24-bit chroma smoothing | progressive 480i, NTSC timing for PAL games, widescreen hack 16:10-32:9 | chroma smoothing |
| Display | Aspect ratio (4:3, 16:9, ..., custom, native, PAR 1:1), crop mode (none/overscan/borders), active/line start-end offsets | 4:3, 16:9, native; overscan crop (software) | crop for GL; line offsets |
| Memory cards | Card 1/2 type (libretro, shared, per game, per title, none), single card per playlist | card 1 libretro save RAM; card 2 off, per game or shared | card 1 none/shared |
| Input | Analog (DualShock) incl. combo, force analog, sticks as d-pad, axis scale, rumble + bias, multitap (port 1/2/both, 8 pads), GunCon (crosshair, X/Y scale), NeGcon (deadzone, twist) | DualShock (combo, analog at start, rumble), stick as d-pad, multitap on either or both ports (8 players), mouse, NeGcon, GunCon | Justifier; GunCon crosshair; axis scale, deadzones |
| Frontend | Run-ahead, OSD messages, log level, per-game compatibility settings | save states (run-ahead, rewind), GameShark cheats | OSD messages, per-game settings |
| Texture replacement | VRAM write replacement, preload | none | later, if asked |
| Audio | Per-frame audio batching | batched per frame already | nothing to expose |
| MDEC | Old MDEC routines | Mednafen's MDEC | nothing to expose |

Outside the option list, save states, GameShark cheats and disc control are in.
