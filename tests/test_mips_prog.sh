#!/bin/sh
# compiles tests/mips_prog.c for MIPS (if the cross-compiler exists) and runs it in the interpreter
set -e
D=$(dirname "$0"); O=${1:-/tmp/mipsprog}; mkdir -p $O
CC=mipsel-linux-gnu-gcc
command -v $CC >/dev/null || { echo "no $CC: test skipped"; exit 0; }
$CC -O2 -mips1 -march=r3000 -mno-abicalls -fno-pic -msoft-float -ffreestanding -nostdlib -static \
    -fno-builtin -Wl,-Ttext=0x00100000 -Wl,-e,f_sum -o $O/prog.elf $D/mips_prog.c
mipsel-linux-gnu-objcopy -O binary $O/prog.elf $O/prog.bin
mipsel-linux-gnu-nm $O/prog.elf | awk '$2=="T"{printf "#define A_%s (0x%sU|0x80000000U)\n",$3,$1}' > $O/addrs.h
gcc -m32 -O1 -w -I$O -DPROG_BIN="\"$O/prog.bin\"" -DADDRS="\"$O/addrs.h\"" $D/test_mips_prog.c $D/../src/psx/mips.c $D/../src/gte/gte.c -o $O/tmp
$O/tmp
# dwverify self-test with a "fake" libgte in MIPS
$CC -O2 -mips1 -march=r3000 -mno-abicalls -fno-pic -msoft-float -ffreestanding -nostdlib -static -fno-builtin \
    -Wl,-Ttext=0x00100000 -Wl,-e,SquareRoot0 -o $O/fake.elf $D/fake_libgte.c
mipsel-linux-gnu-objcopy -O binary $O/fake.elf $O/fake.bin
mipsel-linux-gnu-nm $O/fake.elf | awk '$2=="T"{print $3, $1}' > $O/fake.map
echo "TESTE: $O/fake.bin $O/fake.map"
