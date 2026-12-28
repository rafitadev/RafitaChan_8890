#!/bin/sh
# Clang 22 wrapper for this 3.18 tree: GNU as, aarch64 target.
exec clang --no-default-config --target=aarch64-linux-gnu -no-integrated-as \
	--prefix="${CR_CROSS:-/usr/bin/aarch64-linux-gnu-}" "$@" \
	-Wno-asm-operand-widths \
	-Wno-error=incompatible-function-pointer-types \
	-Wno-error=strict-prototypes
