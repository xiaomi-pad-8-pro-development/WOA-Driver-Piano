#!/bin/bash
set -e
cd /mnt/g/piano-win/gpu_drv

CF="--target=aarch64-pc-windows-msvc -c -nostdinc -isystem win_shim -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align -O2 -w"
CXXF="$CF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics"

clang++ $CXXF PianoA830Display.cpp -o obj/PianoA830Display.obj
lld-link /SUBSYSTEM:NATIVE /DRIVER /NODEFAULTLIB /ENTRY:DriverEntry /OUT:PianoA830Display_unsigned.sys \
  obj/PianoA830Display.obj obj/klibc.obj ntoskrnl.lib

rm -f PianoA830Display.sys
osslsigncode sign -certs /mnt/g/piano-win/usb_drv/test.crt -key /mnt/g/piano-win/usb_drv/test.key \
  -n "PianoA830Display" -in PianoA830Display_unsigned.sys -out PianoA830Display.sys

ls -lh PianoA830Display.sys
