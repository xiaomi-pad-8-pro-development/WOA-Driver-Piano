#!/bin/bash
set -e
cd /mnt/g/piano-win/gpu_drv

llvm-dlltool -m arm64 -d ntoskrnl.def -l ntoskrnl.lib

CF="--target=aarch64-pc-windows-msvc -c -nostdinc -isystem win_shim -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align -O2 -w -Isrc/adreno830 -Isrc/adreno830/platform/sm8750 -Isrc/kits/AdrenoPM4 -Isrc/kits/ArmSmmu4K -Isrc"
CXXF="$CF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -DKERNEL=1"

mkdir -p obj
clang --target=aarch64-pc-windows-msvc -c PianoGpuFw.S -o obj/PianoGpuFw.obj
clang $CF /mnt/g/piano-win/pcie_drv/klibc.c -o obj/klibc.obj
clang++ $CXXF PianoA830Win.cpp -o obj/PianoA830Win.obj

lld-link /SUBSYSTEM:NATIVE /DRIVER /NODEFAULTLIB /ENTRY:DriverEntry /OUT:PianoA830_unsigned.sys \
  obj/*.obj ntoskrnl.lib

rm -f PianoA830.sys
osslsigncode sign -certs /mnt/g/piano-win/usb_drv/test.crt -key /mnt/g/piano-win/usb_drv/test.key \
  -n "PianoA830" -in PianoA830_unsigned.sys -out PianoA830.sys

ls -lh PianoA830.sys
