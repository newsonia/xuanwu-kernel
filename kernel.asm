; XuanWu Kernel v0.0.16 32-bit Protected Mode Core
; Flat memory model, pure assembly, ready to link with C later
; Load physical address fixed: 0x10000 (matches bootloader ES:BX target)
; Migration Changelog v0.0.16:
; 1. Port entire 0.0.15 real-mode shell logic to 32-bit protected mode
; 2. Remove all BIOS real-mode interrupts, implement direct hardware port IO
; 3. Replace segmented addressing with flat linear memory addressing
; 4. Split code/data/bss sections for standard ELF linking support
; 5. Keep all original features: 64-byte input buffer, str_cmp, ESC clear, backspace, ver command
; 6. No bootloader modification required, fully decoupled boot & kernel layer
; Fix v0.0.16:
; 1. Move initialized variables from .bss to .data to eliminate nobits warning
; 2. Rewrite keyboard getkey: convert scan code to ASCII, fix key mismatch & dead keys
; 3. Add Shift modifier support for uppercase & symbols
org 0x10000
bits 32

kernel_start:
    ; 栈由引导程序预先初始化在 ESP=0x200000
    ; 无需重新加载DS/ES段寄存器，引导程序已配置平面模型段选择子0x10

    ; ============ 清空开机残留键盘缓冲区 ============
flush_kb:
    in al, 0x64
    test al, 1
    jz kb_end
    in al, 0x60
    jmp flush_kb
kb_end:
; 后续原有代码不变

    ; ============ 1 second startup delay (PIT timer port-based) ============
    mov ecx, 10000000
delay_loop:
    loop delay_loop

    ; ============ Set blinking hardware cursor shape ============
    mov dx, 0x3D4
    mov al, 0x0A
    out dx, al
    mov dx, 0x3D5
    mov al, 0x06        ; Cursor top scanline
    out dx, al

    mov dx, 0x3D4
    mov al, 0x0B
    out dx, al
    mov dx, 0x3D5
    mov al, 0x07        ; Cursor bottom scanline
    out dx, al

    call clear_screen

    ; Print kernel title at top-left of VGA buffer
    mov edi, 0
    mov esi, msg_kernel
    call print_str

    ; Draw first command prompt line
    call enter_line

    ; Sync hardware cursor position to text coordinate
    call set_cursor

;==================== Main Input Loop ====================
kernel_main:
    call getkey

    ; Prioritize special control key handling
    cmp al, 0x1B        ; ESC key: trigger full screen clear
    je do_clear
    cmp al, 0x0D
    je parse_command
    cmp al, 0x08        ; Backspace key: delete single character
    je backspace

    ; Filter out non-printable ASCII control characters
    cmp al, 0x20
    jb kernel_main
    cmp al, 0x7E
    ja kernel_main

    ; Single line max width limit: 80 columns
    mov bl, byte [col]
    cmp bl, 79
    je enter_line

    ; Write char to 64-byte input buffer, block overflow
    mov bl, byte [buf_ptr]
    cmp bl, 63
    je skip_buf_write
    mov bh, 0
    lea esi, [input_buf]
    add esi, ebx
    mov byte [esi], al
    inc byte [buf_ptr]
skip_buf_write:

    call putc
    call set_cursor
    jmp kernel_main
	
;==================== New Line Routine (Reset input buffer & column) ====================
enter_line:
    mov byte [buf_ptr], 0
    mov byte [col], 0
    inc byte [row]
    mov eax, dword [row]
    mov ebx, 160
    mul ebx
    mov edi, eax

    mov esi, prompt
    call print_str
    call set_cursor
    jmp kernel_main

;==================== Backspace Routine (Sync buffer pointer & VGA erase) ====================
backspace:
    cmp byte [col], 2
    jle kernel_main

    dec byte [col]
    dec byte [buf_ptr]
    sub edi, 2
    mov word [0xB8000 + edi], 0x0020
    call set_cursor
    jmp kernel_main

;==================== ESC Full Screen Clear & Redraw Header ====================
do_clear:
    call clear_screen
    mov edi, 0
    mov byte [row], 0
    mov byte [col], 0
    mov byte [buf_ptr], 0
    ; Redraw kernel title header
    mov esi, msg_kernel
    call print_str
    ; Redraw first command prompt
    mov edi, 160
    mov esi, prompt
    call print_str
    mov byte [row], 1
    mov byte [col], 2
    mov edi, 164
    call set_cursor
    jmp kernel_main

;==================== Helper: Read valid ASCII char from keyboard port ====================
getkey:
key_wait:
    ; Wait until keyboard data ready
    in al, 0x64
    test al, 1
    jz key_wait

    in al, 0x60         ; Raw scan code from port 0x60
    mov bl, al
    mov ah, al

    ; Filter key release events (bit7 = 0x80)
    test bl, 0x80
    jnz handle_release
    and bl, 0x7F

    ; Skip extended key prefix 0xE0 (arrows, pgup etc.)
    cmp bl, 0xE0
    je key_wait

    ; Special fixed control keys
    cmp bl, 0x01    ; ESC scan code
    je ret_esc
    cmp bl, 0x0E    ; Backspace scan code
    je ret_backspace
    cmp bl, 0x1C    ; Enter scan code
    je ret_enter

    ; Detect left / right Shift press
    cmp bl, 0x2A
    je shift_press
    cmp bl, 0x36
    je shift_press

    ; Convert scan code to printable ASCII
    mov al, bl
    mov cl, byte [shift_down]
    test cl, 1
    jz use_no_shift
    lea esi, [keymap_shift]
    jmp get_char
use_no_shift:
    lea esi, [keymap_no_shift]
get_char:
    mov al, byte [esi + ebx]
    test al, al
    jz key_wait
    ret

ret_enter:
    mov al,0x0D
    ret

; Shift key pressed mark
shift_press:
    mov byte [shift_down], 1
    jmp key_wait

; Process key release event
handle_release:
    mov bl, al
    and bl, 0x7F
    cmp bl, 0x2A
    je shift_release
    cmp bl, 0x36
    je shift_release
    jmp key_wait
shift_release:
    mov byte [shift_down], 0
    jmp key_wait

; Return fixed ASCII for control keys
ret_esc:
mov al, 0x1B
ret
ret_backspace:
mov al, 0x08
ret


;==================== Helper: Write single printable char to VGA (Yellow 0x0E) ====================
putc:
    mov byte [0xB8000 + edi], al
    mov byte [0xB8000 + edi + 1], 0x0E
    add edi, 2
    inc byte [col]
    ret

;==================== Helper: Print null-terminated string (System Green 0x0A) ====================
print_str:
print_next:
    mov al, byte [esi]
    test al, al
    je .end
    mov byte [0xB8000 + edi], al
    mov byte [0xB8000 + edi + 1], 0x0A
    add edi, 2
    inc byte [col]
    inc esi
    jmp print_next
.end:
    ret

;==================== Helper: Clear entire 80x25 VGA text buffer ====================
clear_screen:
    push edi
    mov edi, 0
clear_loop:
    mov word [0xB8000 + edi], 0x0020
    add edi, 2
    cmp edi, 80 * 25 * 2
    jb clear_loop
    pop edi
    ret

;==================== Helper: Sync hardware cursor to (row, col) coordinate ====================
set_cursor:
    ; Calculate linear cursor offset = row * 80 + col
    mov eax, dword [row]
    mov ebx, 80
    mul ebx
    add eax, dword [col]

    ; Send high byte to VGA CRTC register 0x0E
    mov dx, 0x3D4
    mov al, 0x0E
    out dx, al
    mov dx, 0x3D5
    mov al, ah
    out dx, al

    ; Send low byte to VGA CRTC register 0x0F
    mov dx, 0x3D4
    mov al, 0x0F
    out dx, al
    mov dx, 0x3D5
    mov al, al
    out dx, al
    ret
;====================字符串比较函数====================
;====================字符串比较函数====================
str_cmp:
.cmp_loop:
    mov al, byte [esi]
    mov bl, byte [edi]
    cmp al, bl
    jne .diff
    test al, al
    jz .match_ok
    inc esi
    inc edi
    jmp .cmp_loop
.diff:
    mov al, 0
    ret
.match_ok:
    mov al, 1
    ret

parse_command:
    ; 输入末尾补0
    mov bl, byte [buf_ptr]
    lea esi, [input_buf]
    add esi, ebx
    mov byte [esi], 0
    lea esi, [input_buf]

    ; 匹配ver
    lea edi, [cmd_ver]
    call str_cmp
    cmp al, 1
    je show_version

    ; 无匹配命令，正常换行出$
    call enter_line
    jmp kernel_main

show_version:
    ; 打印版本文本
    mov eax, dword [row]
    mov ebx, 160
    mul ebx
    mov edi, eax
    lea esi, [ver_out]
    call print_str
    ; 手动下移一行、重置光标，不调用enter_line避免重复$
    inc byte [row]
    mov byte [col], 0
    mov byte [buf_ptr], 0
    ; 手动输出单个提示符$
    mov esi, prompt
    call print_str
    call set_cursor
    jmp kernel_main

; 可读写全局变量（BIN平铺）
row         db 1         ; 当前光标行号
col         db 2         ; 当前光标列号
buf_ptr     db 0         ; 输入缓冲区字符计数
shift_down  db 0         ; Shift按键按下状态标记

; 只读基础字符串
msg_kernel  db 'XuanWu Kernel 0.0.16 ', 0   ; 内核开机提示文本
prompt      db '$ ', 0                      ; 命令行提示符
cmd_ver     db 'ver', 0
ver_out     db 'XuanWu Kernel v0.0.16', 0

; US QWERTY Scan Code Set 1 -> ASCII (No Shift)
keymap_no_shift:
; sc:00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E
db 0, 0, '1','2','3','4','5','6','7','8','9','0','-','=',0
; sc:0F 10 11 12 13 14 15 16 17 18 19 1A 1B 1C
db 9,'q','w','e','r','t','y','u','i','o','p','[',']',0
; sc:1D 1E 1F 20 21 22 23 24 25 26 27 28 29
db 0,'a','s','d','f','g','h','j','k','l',';',"'",'`',0
; sc:2A 2B 2C 2D 2E 2F 30 31 32 33 34 35
db '\','z','x','c','v','b','n','m',',','.','/',0
times 128 db 0

; US QWERTY Scan Code Set 1 -> ASCII (Shift Held)
keymap_shift:
db 0, 0, '!','@','#','$','%','^','&','*','(',')','_','+',0
db 9,'Q','W','E','R','T','Y','U','I','O','P','{','}',0
db 0,'A','S','D','F','G','H','J','K','L',':','"','~',0
db '|','Z','X','C','V','B','N','M','<','>','?',0
times 128 db 0



; 停机保护
kernel_halt:
    jmp kernel_halt
	
	; 未初始化缓冲区，放在文件最后
input_buf times 64 db 0