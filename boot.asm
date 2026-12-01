; Xuanwu Kernel v0.0.16 Bootloader
; Architecture: x86 16-bit Real Mode -> 32-bit Protected Mode
; Fixed load address for kernel: Physical 0x10000 (Segment 0x1000:0000)
; Standard mature boot framework with disk error detection, A20 gate, GDT
; Changelog v0.0.16:
; 1. Standardized stable 16/32 switch template, fixed floppy int13h deadlock issue
; 2. Decoupled bootloader logic: No modification needed when switching ASM/C kernel
; 3. Added disk read error flag to debug hardware load failures visually
; 4. Unified memory addressing rule, aligned kernel org 0x10000 with ES:BX target
; 5. Full 32-bit GDT descriptor, fixed missing D-bit causing VGA write failure

org 0x7C00
bits 16

; 初始化段寄存器
xor ax, ax
mov ds, ax
mov es, ax
mov ss, ax
mov sp, 0x7C00

; 清屏
mov ax, 0x03
int 0x10

; ========== 读盘逻辑修复，增加失败检测 ==========
mov ah, 0x02
mov al, 20        ; 读取2个扇区
mov ch, 0
mov cl, 2        ; 从第2扇区开始读
mov dh, 0
mov dl, 0        ; 软盘驱动器A:
mov bx, 0x1000
mov es, bx
xor bx, bx
int 0x13
jc disk_err      ; CF=1 读盘失败直接报错

; 读盘成功标记，打印字符B（用来判断是否走到这里）
mov ah,0xE
mov al,'B'
int 0x10
jmp switch_pm

disk_err:
; 读盘失败打印E卡死
mov ah,0xE
mov al,'E'
int 0x10
jmp $

switch_pm:
; 关中断
cli

; 开启A20地址线（VMware必须）
in al, 0x92
or al, 2
out 0x92, al

; 加载GDT
lgdt [gdt_ptr]

; 开启保护模式PE位
mov eax, cr0
or al, 1
mov cr0, eax

; 远跳转冲刷流水线，进入32位段
jmp dword 0x08:pm_entry

; ========== GDT 无修改，你原版可用 ==========
gdt_start:
dd 0
dd 0

gdt_code:
dw 0xFFFF
dw 0
db 0
db 10011010b
db 11001111b
db 0

gdt_data:
dw 0xFFFF
dw 0
db 0
db 10010010b
db 11001111b
db 0

gdt_end:

gdt_ptr:
dw gdt_end - gdt_start - 1
dd gdt_start

; ========== 32位过渡入口，跳汇编内核 0x10000 ==========
bits 32
pm_entry:
mov ax, 0x10
mov ds, ax
mov es, ax
mov ss, ax
mov esp, 0x20000 ; 安全栈地址

; 直接跳你纯32汇编内核入口（kernel.bin加载到物理0x10000）
jmp 0x10000

; 引导扇区填充+签名
times 510 - ($ - $$) db 0
dw 0xAA55
