#!/bin/bash
set -e
cd /mnt/g/piano-win/pcie_drv

llvm-dlltool -m arm64 -d ntoskrnl.def -l ntoskrnl.lib

CFLAGS="--target=aarch64-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align -O2 -Wall -Wextra"
CXXFLAGS="$CFLAGS -fno-exceptions -fno-rtti -fno-threadsafe-statics -std=c++17"

clang $CFLAGS -c klibc.c -o klibc.obj
clang $CFLAGS -c Sm8750Rpmh.c -o Sm8750Rpmh.obj
clang $CFLAGS -c Sm8750AossQmp.c -o Sm8750AossQmp.obj
clang $CFLAGS -c WifiPmic.c -o WifiPmic.obj
clang $CFLAGS -c WifiDma.c -o WifiDma.obj
clang++ $CXXFLAGS -c WifiBringup.cpp -o WifiBringup.obj
clang++ $CXXFLAGS -c PianoWcn7860.cpp -o PianoWcn7860.obj
clang++ $CXXFLAGS -c PianoWcnNdis.cpp -o PianoWcnNdis.obj

lld-link /SUBSYSTEM:NATIVE /DRIVER /NODEFAULTLIB /ENTRY:DriverEntry /OUT:PianoWcn7860_unsigned.sys \
  PianoWcn7860.obj PianoWcnNdis.obj WifiBringup.obj WifiPmic.obj Sm8750AossQmp.obj Sm8750Rpmh.obj \
  WifiDma.obj klibc.obj ~/src/Ath12kWifi/out/libath12k.lib ntoskrnl.lib ndis.lib

rm -f PianoWcn7860.sys
osslsigncode sign -certs /mnt/g/piano-win/usb_drv/test.crt -key /mnt/g/piano-win/usb_drv/test.key \
  -n "PianoWcn7860" -in PianoWcn7860_unsigned.sys -out PianoWcn7860.sys

ls -lh PianoWcn7860.sys
