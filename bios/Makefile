# armPSX's open BIOS, built with a MIPS (R3000) cross compiler: ./build.sh runs this in a container.
CC = mipsel-linux-gnu-gcc
OBJCOPY = mipsel-linux-gnu-objcopy
CFLAGS = -march=r3000 -mtune=r3000 -msoft-float -mno-abicalls -fno-pic -G0 -mno-gpopt -Os -std=gnu11 -ffreestanding -fno-pie \
	-fno-builtin -fno-stack-protector -fno-strict-aliasing -fno-delete-null-pointer-checks -Wall -Wextra -Wno-unused-parameter
SOURCES = start.S kernel.c libc.c file.c cdrom.c sio.c card.c exec.c gpu.c boot.c intro.c patches.c kanji.c font.S
OBJECTS = $(patsubst %,out/%.o,$(SOURCES))

armpsx-bios.bin: out/bios.elf
	$(OBJCOPY) -O binary --gap-fill 0 $< $@
	truncate -s 524288 $@
	@echo "kernel ends at $$(mipsel-linux-gnu-nm out/bios.elf | grep ' __bss_end$$' | cut -c1-8) (limit 0000df80)"

out/bios.elf: $(OBJECTS) bios.ld
	$(CC) $(CFLAGS) -static -no-pie -nostdlib -Wl,--build-id=none -T bios.ld -o $@ $(OBJECTS) -lgcc

out/start.S.o: NOTICE

out/font.S.o: font.S font/font1.raw font/font2.raw
	@mkdir -p out
	$(CC) $(CFLAGS) -c $< -o $@

out/%.o: % kernel.h
	@mkdir -p out
	$(CC) $(CFLAGS) -c $< -o $@

# Cold card allocation/formatting code lives in ROM to keep kernel RAM below
# 0xdf80. Calls across the RAM/ROM boundary need full addresses on R3000.
out/card.c.o: card.c kernel.h
	@mkdir -p out
	$(CC) $(CFLAGS) -mlong-calls -c $< -o $@

# Booting runs once, from the ROM (calling the kernel in RAM from there)
out/boot.c.o: boot.c kernel.h
	@mkdir -p out
	$(CC) $(CFLAGS) -mlong-calls -c $< -o $@.tmp
	$(OBJCOPY) --rename-section .text=.romtext.boot --rename-section .rodata=.romdata.boot --rename-section .rodata.str1.4=.romdata.str $@.tmp $@

out/intro.c.o: intro.c intro/data.h kernel.h
	@mkdir -p out
	$(CC) $(CFLAGS) -mlong-calls -c $< -o $@.tmp
	$(OBJCOPY) --rename-section .text=.romtext.intro --rename-section .rodata=.romdata.intro $@.tmp $@

clean:
	rm -f out/*.o out/bios.elf armpsx-bios.bin
