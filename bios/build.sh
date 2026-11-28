#!/bin/sh
# Builds armpsx-bios.bin in a container with Debian's MIPS cross compiler (gcc-mipsel-linux-gnu),
# then src/bios-image.c, the image built into the core.
set -e
here=$(cd "$(dirname "$0")" && pwd)
if ! docker image inspect armpsx-mips > /dev/null 2>&1; then
	printf 'FROM debian:bullseye\nRUN apt-get update && apt-get install -y --no-install-recommends gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu make\n' |
		docker build -q -t armpsx-mips - > /dev/null
fi
docker run --rm -u "$(id -u):$(id -g)" -v "$here:/bios" -w /bios armpsx-mips make "$@"
if [ -f "$here/armpsx-bios.bin" ]; then
	python3 -I "$here/image.py" "$here/armpsx-bios.bin" "$here/../src/bios-image.c"
fi
