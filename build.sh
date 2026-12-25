#!/bin/bash
set -e
AS=nasm
CC=gcc
LD=ld

BOOT_BIN=boot.bin
KERNEL_ELF=kernel.elf
KERNEL_BIN=kernel.bin
IMG=xuanwu.img
OBJS="kernel_asm.o kernel_c.o vga.o ide.o"

if [ "$1" = "clean" ]; then
    echo "🧹 清理编译产物..."
    rm -f $BOOT_BIN $KERNEL_ELF $KERNEL_BIN $IMG $OBJS
    echo "✅ 清理完毕"
    exit 0
fi

$AS -f bin boot.asm -o $BOOT_BIN
$AS -f elf32 kernel.asm -o kernel_asm.o

$CC -ffreestanding -m32 -g -c kernel.c -o kernel_c.o
$CC -ffreestanding -m32 -g -c vga.c -o vga.o
$CC -ffreestanding -m32 -g -c ide.c -o ide.o

$LD -m elf_i386 -T kernel.ld kernel_asm.o kernel_c.o vga.o ide.o -o $KERNEL_ELF
objcopy -O binary $KERNEL_ELF $KERNEL_BIN

rm -f $IMG
dd if=/dev/zero of=$IMG bs=512 count=2880
dd if=$BOOT_BIN of=$IMG bs=512 seek=0 conv=notrunc
dd if=$KERNEL_BIN of=$IMG bs=512 seek=1 conv=notrunc

echo "✅ 编译完成"
echo "kernel.bin size: $(stat -c %s $KERNEL_BIN) bytes"
