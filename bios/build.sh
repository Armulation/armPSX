#!/bin/sh
# Builds magpsx-bios.bin in a container with Debian's MIPS cross compiler (gcc-mipsel-linux-gnu),
# then src/bios-image.c, the image built into the core.
set -e
here=$(cd "$(dirname "$0")" && pwd)
if ! docker image inspect magpsx-mips > /dev/null 2>&1; then
	printf 'FROM debian:bullseye\nRUN apt-get update && apt-get install -y --no-install-recommends gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu make\n' |
		docker build -q -t magpsx-mips - > /dev/null
fi
docker run --rm -u "$(id -u):$(id -g)" -v "$here:/bios" -w /bios magpsx-mips make "$@"
if [ -f "$here/magpsx-bios.bin" ]; then
	python3 -I "$here/image.py" "$here/magpsx-bios.bin" "$here/../src/bios-image.c"
fi
