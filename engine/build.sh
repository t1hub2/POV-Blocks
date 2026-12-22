#!/bin/sh
set -e
for d in kernel32 user32 gdi32 comdlg32 winmm msimg32; do llvm-dlltool -m i386:x86-64 -d $d.def -l $d.lib; done
for p in win:Studio client:Player; do
    src=${p%:*}; out=${p#*:}
    clang --target=x86_64-pc-windows-msvc -O3 -ffast-math -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -Wno-unused-function -c $src.c -o $src.obj
    lld-link /nologo /entry:start /subsystem:windows /nodefaultlib /fixed:no /dynamicbase /nxcompat /out:$out.exe $src.obj app.res kernel32.lib user32.lib gdi32.lib comdlg32.lib winmm.lib msimg32.lib
done
