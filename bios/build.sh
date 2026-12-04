#!/bin/sh
# Builds arq_psx-bios.bin in a container with Debian's MIPS cross compiler (gcc-mipsel-linux-gnu),
# then src/bios-image.c, the image built into the core.
set -e
here=$(cd "$(dirname "$0")" && pwd)
if ! docker image inspect arq_psx-mips > /dev/null 2>&1; then
	printf 'FROM debian:bullseye\nRUN apt-get update && apt-get install -y --no-install-recommends gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu make\n' |
		docker build -q -t arq_psx-mips - > /dev/null
fi
docker run --rm -u "$(id -u):$(id -g)" -v "$here:/bios" -w /bios arq_psx-mips make "$@"
if [ -f "$here/arq_psx-bios.bin" ]; then
	python3 -I "$here/image.py" "$here/arq_psx-bios.bin" "$here/../src/bios-image.c"
fi
