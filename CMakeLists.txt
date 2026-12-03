cmake_minimum_required(VERSION 3.13)
project(magPSX C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_compile_options(-Wall -Wextra -Wno-unused-parameter)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|aarch64|arm64|arm.*)$")
	set(JIT_SOURCE src/jit.c)
else()
	set(JIT_SOURCE src/jit_none.c)
endif()
# (miniz's deflate writes the dumped textures' PNGs)
set(MINIZ_DEFLATE_APIS ON CACHE BOOL "" FORCE)
# (and its archive reader zipped discs)
set(MINIZ_ARCHIVE_APIS ON CACHE BOOL "" FORCE)
add_subdirectory(deps/libchdr EXCLUDE_FROM_ALL)

# magpsx, the standalone app: Magulators' (magulators/app, the only part that needs the submodule)
# with the core linked in, named by app.cmake
option(MAGPSX_APP "Build magpsx, the standalone SDL2 app" OFF)

# The LZMA SDK's 7z decoder (deps/7zip), for discs in .7z files; the app has Magulators' copy (the same
# files) in its archive library
if(NOT MAGPSX_APP)
	file(GLOB SEVENZIP_SOURCES deps/7zip/*.c)
	set_source_files_properties(${SEVENZIP_SOURCES} PROPERTIES COMPILE_OPTIONS -w)
endif()

add_library(magpsx STATIC
	src/bios-image.c
	src/bus.c
	src/cdrom.c
	src/cheat.c
	src/cpu.c
	src/disc.c
	src/dma.c
	src/gles.c
	src/glr.c
	src/gpu.c
	src/gte.c
	src/mdec.c
	src/pgxp/pgxp_cpu.c
	src/pgxp/pgxp_gpu.c
	src/pgxp/pgxp_gte.c
	src/pgxp/pgxp_main.c
	src/pgxp/pgxp_mem.c
	src/pgxp/pgxp_value.c
	${JIT_SOURCE}
	src/psx.c
	src/sio.c
	src/texrep.c
	src/zipdisc.c
	deps/lz4/lz4.c
	${SEVENZIP_SOURCES}
	src/spu.c
	src/timers.c
)
target_include_directories(magpsx PUBLIC src)
# PGXP (Beetle PSX's pgxp/) logs through libretro's log interface; PBP blocks inflate with libchdr's miniz
# (and texture replacement's PNGs)
target_include_directories(magpsx PRIVATE libretro deps/libchdr/deps/miniz-3.1.1 deps/lz4 deps/7zip)
find_package(Threads REQUIRED)
target_link_libraries(magpsx PUBLIC chdr-static miniz m Threads::Threads ${CMAKE_DL_LIBS})
target_compile_options(magpsx PRIVATE -O2)
# Hidden: inside the libretro core its functions call each other directly, not through the PLT
set_target_properties(magpsx PROPERTIES C_VISIBILITY_PRESET hidden)
# GCC's -O2 cost model won't vectorize the scanline output's 16- to 32-bit widening
set_source_files_properties(src/gpu.c src/cdrom.c PROPERTIES COMPILE_OPTIONS $<$<C_COMPILER_ID:GNU>:-fvect-cost-model=dynamic>)

# Vulkan: the GL renderer's GL done with Vulkan (Magulators' vkgl, copied into shared/vkgl and
# compared by tools/check-shared.sh), its shaders compiled by glslang, built in from MAGPSX_GLSLANG_DIR.
option(MAGPSX_VULKAN "Build the Vulkan renderer" ON)
set(MAGPSX_GLSLANG_DIR "${CMAKE_SOURCE_DIR}/deps/glslang" CACHE PATH "glslang's source")
if(MAGPSX_APP AND MAGPSX_VULKAN AND NOT EXISTS ${MAGPSX_GLSLANG_DIR}/glslang/MachineIndependent/ShaderLang.cpp)
	message(FATAL_ERROR "Vulkan app builds need the glslang dependency; initialize the repository submodules")
endif()
if(MAGPSX_VULKAN AND EXISTS ${MAGPSX_GLSLANG_DIR}/glslang/MachineIndependent/ShaderLang.cpp)
	enable_language(CXX)
	set(GLSLANG_DIR ${MAGPSX_GLSLANG_DIR})
	include(shared/vkgl/glslang.cmake)
	target_sources(magpsx PRIVATE shared/vkgl/vkgl.c)
	set_source_files_properties(shared/vkgl/vkgl.c PROPERTIES COMPILE_DEFINITIONS VKGL_NAME="magPSX")
	target_include_directories(magpsx PUBLIC shared/vkgl deps/vulkan/include)
	target_compile_definitions(magpsx PUBLIC MAGPSX_VULKAN)
	target_link_libraries(magpsx PUBLIC glslang)
	set(MAGPSX_LINKER_LANGUAGE CXX)
else()
	set(MAGPSX_LINKER_LANGUAGE C)
endif()

add_executable(psxrun tests/psxrun.c)
set_target_properties(psxrun PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})
target_link_libraries(psxrun magpsx)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	target_link_libraries(psxrun rt)
endif()

add_library(magpsx_libretro SHARED libretro/libretro.c libretro/options.c shared/libretro/stick.c)
target_include_directories(magpsx_libretro PRIVATE libretro shared/libretro)
target_link_libraries(magpsx_libretro magpsx)
set_target_properties(magpsx_libretro PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})

# magpsx_archives, the same core taking .zip and .7z unopened: a zipped .cue keeps its .bin, at the cost of
# achievements identifying the disc (built with magpsx for each release)
add_library(magpsx_archives_libretro SHARED libretro/libretro.c libretro/options.c shared/libretro/stick.c)
target_compile_definitions(magpsx_archives_libretro PRIVATE MAGPSX_ARCHIVES)
target_include_directories(magpsx_archives_libretro PRIVATE libretro shared/libretro)
target_link_libraries(magpsx_archives_libretro magpsx)
set_target_properties(magpsx_archives_libretro PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})

# A public-libretro-API regression using generated test ROMs (no user BIOS or games).
add_executable(bios-options-test EXCLUDE_FROM_ALL tests/bios-options.c)
target_include_directories(bios-options-test PRIVATE libretro)
target_link_libraries(bios-options-test PRIVATE magpsx_libretro)

add_executable(controller-options-test EXCLUDE_FROM_ALL tests/controller-options.c)
target_include_directories(controller-options-test PRIVATE libretro)
target_link_libraries(controller-options-test PRIVATE magpsx_libretro magpsx)
set_target_properties(controller-options-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})

add_executable(gpu-progressive-test EXCLUDE_FROM_ALL tests/gpu-progressive.c)
target_link_libraries(gpu-progressive-test PRIVATE magpsx)
set_target_properties(gpu-progressive-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_executable(hardware-unload-test EXCLUDE_FROM_ALL tests/hardware-unload.c)
	target_include_directories(hardware-unload-test PRIVATE libretro)
	target_link_libraries(hardware-unload-test PRIVATE magpsx_libretro magpsx)
	set_target_properties(hardware-unload-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})
	add_executable(jit-handlers-test EXCLUDE_FROM_ALL tests/jit-handlers.c)
	target_link_libraries(jit-handlers-test PRIVATE magpsx)
	set_target_properties(jit-handlers-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})
endif()

if(MAGPSX_APP)
	add_subdirectory(magulators)
	set(APP_VULKAN_ARGS)
	if(MAGPSX_LINKER_LANGUAGE STREQUAL "CXX")
		set(APP_VULKAN_ARGS VULKAN_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/deps/vulkan/include)
	endif()
	magulators_app(magpsx-app DESCRIPTOR ${CMAKE_CURRENT_SOURCE_DIR}/app.cmake
		SOURCES libretro/libretro.c app/hooks.c INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/libretro
		LIBS magpsx magulators-libretro ${APP_VULKAN_ARGS})
	target_compile_definitions(magpsx-app PRIVATE MAGPSX_ARCHIVES)
	set_target_properties(magpsx-app PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})
	if(MAGPSX_LINKER_LANGUAGE STREQUAL "CXX" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
		add_executable(vulkan-frontend-test EXCLUDE_FROM_ALL tests/vulkan-frontend.c libretro/options.c
			magulators/app/hw.c magulators/app/vulkan.c)
		target_include_directories(vulkan-frontend-test PRIVATE
			$<TARGET_PROPERTY:magpsx-app,INCLUDE_DIRECTORIES>)
		target_compile_definitions(vulkan-frontend-test PRIVATE MAGULATORS_APP_VULKAN)
		target_link_libraries(vulkan-frontend-test PRIVATE magpsx magulators-libretro magulators-archive ${SDL2_LIBRARY} z)
		set_target_properties(vulkan-frontend-test PROPERTIES LINKER_LANGUAGE CXX)
	endif()
endif()

add_executable(openbios-card-test EXCLUDE_FROM_ALL tests/openbios-card.c)
target_link_libraries(openbios-card-test PRIVATE magpsx)
set_target_properties(openbios-card-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})

enable_testing()
foreach(card_case card-patch-boundary patch-diagnostics format failure transfer checksum rename load allocation chain recovery remapping load-removal api kernel load-change browser browser-icons audio devices change callback repair metadata metadata-ambiguous)
	add_test(NAME openbios-card-${card_case} COMMAND openbios-card-test ${card_case})
endforeach()

add_executable(cd-speed-test EXCLUDE_FROM_ALL tests/cd-speed.c)
target_include_directories(cd-speed-test PRIVATE libretro)
target_link_libraries(cd-speed-test PRIVATE magpsx_libretro magpsx)
set_target_properties(cd-speed-test PROPERTIES LINKER_LANGUAGE ${MAGPSX_LINKER_LANGUAGE})
add_test(NAME cd-speed COMMAND cd-speed-test)

add_test(NAME openbios-cd-speed COMMAND openbios-card-test cdread)
