#!/bin/zsh
# Créé le 2026-12-07 by GliouCNR©70
#
# Compile le firmware LOCI sur Mac et range le .uf2 dans build/src/.
#
# Il faut :
#   - cmake (brew install cmake)
#   - le compilateur ARM 14.2.rel1 décompressé dans ~/opt :
#     https://developer.arm.com/-/media/Files/downloads/gnu/14.2.rel1/binrel/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi.tar.xz
#     On lie avec la libc « nano » : la libc complète d'ARM apporte 27 Ko de
#     tables Unicode (iswspace) et la mémoire vive du Pico déborde de 39 Ko.
#     (GCC 10 ne convient pas : dsk.c a une étiquette en fin de bloc, C23.)
#   - les deux ROM embarquées dans src/roms/ (non suivies par git) :
#       locirom       ROM LOCI 0.3.0 (github.com/sodiumlb/loci-rom, releases)
#       test108k.rom  ROM de diagnostic de Mike Brown (16 Ko)
#
# Usage : ./compiler-mac.sh          (compile)
#         ./compiler-mac.sh propre   (efface build/ et recompile tout)

set -e
cd "${0:A:h}"

export PICO_TOOLCHAIN_PATH=~/opt/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi
export PATH=$PICO_TOOLCHAIN_PATH/bin:$PATH
# CMake 4 refuse les vieux CMakeLists (pioasm du pico-sdk 1.5.1)
export CMAKE_POLICY_VERSION_MINIMUM=3.5

for r in locirom test108k.rom; do
    [[ -f src/roms/$r ]] || { echo "Il manque src/roms/$r"; exit 1; }
done

[[ "$1" == propre ]] && rm -rf build
mkdir -p build
cd build
[[ -f Makefile ]] || cmake -DLOCI_NANO_LIBC=ON .. > cmake.log
make -j10 > make.log 2>&1 || { grep -i -B2 -A6 "error" make.log | head -40; exit 1; }
grep -A5 "Memory region" make.log || true
ls -l src/loci-firmware.uf2
