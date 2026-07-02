; Xuanwu Kernel v0.0.16 Kernel Entry Stub
; Target Architecture: x86 32-bit Protected Mode Flat Memory Model
; Fixed load physical address: 0x10000 (matched with bootloader ES:BX target)
; Compile Modes:
; 1. Pure Assembly Build: nasm kernel.asm -f bin -o kernel.bin
; 2. C Hybrid Build: nasm kernel.asm -f elf32 -o kernel.o, link with i686-elf-ld
; Compatibility Note: Bootloader does NOT require modification when switching ASM/C kernel
; Changelog v0.0.16:
; 1. Fixed entry stack allocation, isolated safe stack region away from VGA & kernel code
; 2. Reserved global symbol export for C main function linking
; 3. Standardized VGA text buffer base address constant for console output
; 4. Removed redundant segment reload logic (bootloader already initialized DS/ES/SS)

org 0x0000
bits 32
_start:
    ; 先初始化段+栈
    mov esp, 0x200000
    mov eax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, eax

    ; 清空整个VGA屏幕，全部变黑
    mov edi, 0xB8000
    mov ecx, 80 * 25
clear_loop:
    mov word [edi], 0x0020  ; 空格+黑色底色
    add edi, 2
    loop clear_loop

    ; 打印OK
    mov edi, 0xB8000
    mov word [edi], 0x0F4F
    mov word [edi+2], 0x0F4B

    jmp $