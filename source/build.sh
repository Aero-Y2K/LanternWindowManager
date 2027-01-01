#!/bin/sh
# Builds LANTERN.EXE with GCC, binutils and Python.  Nothing is linked in.
set -e
cd "$(dirname "$0")"; python3 docs.py
for f in lantern night; do
gcc -m16 -march=i386 -mtune=i386 -Os -std=gnu11 -ffreestanding -fno-pic -fno-pie -nostdlib \
  -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -fomit-frame-pointer \
  -mpreferred-stack-boundary=2 -fwrapv -fno-strict-aliasing -fno-toplevel-reorder -ffunction-sections -fno-common \
  -mno-sse -mno-mmx -mno-80387 -Wall -Wno-unused-function -Wno-unused-variable -Wno-array-bounds -Wno-misleading-indentation -Wno-maybe-uninitialized $DEFS -c $f.c -o $f.o
done
objcopy --redefine-sym memcpy=nmemcpy --redefine-sym memset=nmemset night.o      # each segment needs its own copy
ld -m elf_i386 -T exe.ld --gc-sections --no-check-sections --no-warn-rwx-segments -o lantern.elf lantern.o night.o
for s in text night data; do objcopy -O binary -j .$s lantern.elf $s.bin; done
cat night.bin >> text.bin; python3 mkexe.py text.bin data.bin LANTERN.EXE
nm lantern.elf | grep -E "_ebss|_cend|_nend"; nm night.o | grep " U " | tr -s " \n" " "; echo; rm -f lantern.o night.o text.bin night.bin data.bin
