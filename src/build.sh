#!/bin/sh
# Builds FEXTrainFix.asi (a 32-bit Windows DLL) with clang + lld. No Windows SDK needed.
set -e
cd "$(dirname "$0")"
clang -target i686-pc-windows-msvc -O2 -fno-builtin -ffreestanding -c FEXTrainFix.c -o FEXTrainFix.obj
lld-link /nologo /dll /entry:DllMain@12 /nodefaultlib /machine:x86 /safeseh:no \
    FEXTrainFix.obj /out:../FEXTrainFix.asi
rm -f FEXTrainFix.obj ../FEXTrainFix.lib
