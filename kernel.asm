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

; --------------------------
; Code Section
; --------------------------
section .text
global kernel_start

kernel_start:
    ; Stack already initialized by bootloader at ESP=0x200000
    ; No DS/ES reload needed, bootloader already set flat data segment selector 0x10

    ; ============ Flush residual keyboard buffer at startup ============
flush_kb:
    in al, 0x64         ; Read keyboard status port
    test al, 1          ; Check if data ready flag set
    jz kb_end
    in al, 0x60         ; Discard leftover scan code
    jmp flush_kb
kb_end:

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
    cmp al, 0x0D        ; Enter key: parse input command string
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

    ; Filter key release events (bit7 = 0x80)
    test bl, 0x80
    jnz handle_release

    ; Detect left / right Shift press
    cmp bl, 0x2A
    je shift_press
    cmp bl, 0x36
    je shift_press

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
    test al, al      ; Empty mapping = ignore key
    jz key_wait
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
ret_enter:
mov al, 0x0D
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

;==================== Helper: String Compare str_cmp ====================
; Input: esi = string1, edi = string2
; Output: al = 1 if identical, al = 0 if mismatch
str_cmp:
.cmp_loop:
mov al, byte [esi]
mov bl, byte [edi]
cmp al, bl
jne .not_equal
test al, al
jz .equal_end
inc esi
inc edi
jmp .cmp_loop
.not_equal:
mov al, 0
ret
.equal_end:
mov al, 1
ret

;==================== Command Parser Routine ====================
parse_command:
    ; Append null terminator to input buffer to avoid overflow
    mov bl, byte [buf_ptr]
    cmp bl, 63
    jb safe_zero
    mov bl, 63
safe_zero:
    lea esi, [input_buf]
    add esi, ebx
    mov byte [esi], 0
    lea esi, [input_buf]

    ; Match "ver" command
    lea edi, [cmd_ver]
    call str_cmp
    cmp al, 1
    je print_ver

    ; Uncomment below block to enable help command later
    ; lea edi, [cmd_help]
    ; call str_cmp
    ; cmp al, 1
    ; je print_help

    ; No matching command, jump to new line
    jmp cmd_end

print_ver:
    mov eax, dword [row]
    mov ebx, 160
    mul ebx
    mov edi, eax
    lea esi, [ver_text]
    call print_str
    jmp cmd_end

;print_help:
;    mov eax, dword [row]
;    mov ebx, 160
;    mul ebx
;    mov edi, eax
;    lea esi, [help_text]
;    call print_str
;    jmp cmd_end

cmd_end:
    call enter_line
    jmp kernel_main

; Infinite halt safety trap (never executed in normal flow)
kernel_halt:
    jmp kernel_halt

; --------------------------
; Read-write initialized data section
; --------------------------
section .data
row         db 1
col         db 2
buf_ptr     db 0
shift_down  db 0   ; Track shift key state

; --------------------------
; Read-only Constant Data Section
; --------------------------
section .rodata
msg_kernel  db 'XuanWu Kernel 0.0.16 ', 0
prompt      db '$ ', 0
cmd_ver     db 'ver', 0
ver_text    db '0.0.16', 0
;cmd_help     db 'help', 0
;help_text    db 'help command', 0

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

; --------------------------
; Uninitialized Global Variable Section
; --------------------------
section .bss
input_buf   resb 64