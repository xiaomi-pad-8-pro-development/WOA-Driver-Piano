#!/bin/bash
set -e
cd /mnt/g/piano-win/touch_drv

llvm-dlltool -m arm64 -d ntoskrnl.def -l ntoskrnl.lib
llvm-dlltool -m arm64 -d user32.def -l user32.lib
llvm-dlltool -m arm64 -d kernel32.def -l kernel32.lib
llvm-dlltool -m arm64 -d advapi32.def -l advapi32.lib
llvm-dlltool -m arm64 -d wtsapi32.def -l wtsapi32.lib

CFLAGS="--target=aarch64-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mgeneral-regs-only -O2 -Wall -Wextra -Ikinc"

clang $CFLAGS -c PianoTouch.c -o PianoTouch.obj
clang $CFLAGS -c GeniSpi.c -o GeniSpi.obj
clang $CFLAGS -c NvtProtocol.c -o NvtProtocol.obj
clang $CFLAGS -c NvtTouchCore.c -o NvtTouchCore.obj
clang $CFLAGS -c NvtFirmware_csot.c -o NvtFirmware_csot.obj
clang $CFLAGS -c NvtFirmware_boe.c -o NvtFirmware_boe.obj

lld-link /SUBSYSTEM:NATIVE /DRIVER /NODEFAULTLIB /ENTRY:DriverEntry /OUT:PianoTouch_unsigned.sys \
  PianoTouch.obj GeniSpi.obj NvtProtocol.obj NvtTouchCore.obj NvtFirmware_csot.obj NvtFirmware_boe.obj ntoskrnl.lib

rm -f PianoTouch.sys
osslsigncode sign -certs /mnt/g/piano-win/usb_drv/test.crt -key /mnt/g/piano-win/usb_drv/test.key \
  -n "PianoTouch" -in PianoTouch_unsigned.sys -out PianoTouch.sys

clang --target=aarch64-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-stack-arg-probe -O2 -Wall -Wextra \
  -c PianoTouchAgent.c -o PianoTouchAgent.obj
lld-link /SUBSYSTEM:WINDOWS /NODEFAULTLIB /ENTRY:WinMainCRTStartup /OUT:PianoTouchAgent.exe \
  PianoTouchAgent.obj kernel32.lib user32.lib

clang --target=aarch64-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-stack-arg-probe -O2 -Wall -Wextra \
  -c PianoTouchSvc.c -o PianoTouchSvc.obj
lld-link /SUBSYSTEM:CONSOLE /NODEFAULTLIB /ENTRY:mainCRTStartup /OUT:PianoTouchSvc.exe \
  PianoTouchSvc.obj kernel32.lib advapi32.lib wtsapi32.lib

ls -lh PianoTouch.sys PianoTouchAgent.exe PianoTouchSvc.exe
