; zovBoot: UEFI-приложение, PE32+ собран руками (nasm -f bin).
; Выравнивание файла и секций одинаковое, поэтому RVA = смещение в файле.
bits 64
default rel
org 0

ALIGNMENT equ 0x1000

; ---------- DOS-заголовок ----------
    db 'MZ'
    times 0x3C - ($ - $$) db 0
    dd pe_header

; ---------- PE + COFF ----------
pe_header:
    db 'PE', 0, 0
    dw 0x8664                   ; x86-64
    dw 1                        ; одна секция
    dd 0, 0, 0
    dw opt_end - opt_header
    dw 0x0022                   ; executable, large address aware

; ---------- Optional header (PE32+) ----------
opt_header:
    dw 0x20B
    db 0, 0
    dd text_size                ; SizeOfCode
    dd 0, 0
    dd efi_main                 ; точка входа
    dd text_start               ; BaseOfCode
    dq 0                        ; ImageBase
    dd ALIGNMENT, ALIGNMENT
    dw 0, 0, 0, 0, 0, 0
    dd 0
    dd image_end                ; SizeOfImage
    dd text_start               ; SizeOfHeaders
    dd 0
    dw 10                       ; subsystem: EFI application
    dw 0
    dq 0, 0, 0, 0               ; stack / heap
    dd 0
    dd 16                       ; число data directories
    times 16 dq 0
opt_end:

; ---------- таблица секций ----------
    db '.text', 0, 0, 0
    dd text_size, text_start, text_size, text_start
    dd 0, 0
    dw 0, 0
    dd 0xE0000020               ; code, execute, read, write

    times ALIGNMENT - ($ - $$) db 0

; ---------- код ----------
text_start:
; вход: rcx = ImageHandle, rdx = SystemTable (Microsoft x64 ABI)
efi_main:
    sub rsp, 40                 ; shadow space + выравнивание на 16
    mov rcx, [rdx + 64]         ; SystemTable->ConOut
    lea rdx, [msg]
    call [rcx + 8]              ; ConOut->OutputString
.hang:
    hlt
    jmp .hang

msg:
    dw __utf16__('zovBoot: hello from our own bootloader!'), 13, 10, 0

    times ALIGNMENT - (($ - $$) % ALIGNMENT) db 0
text_size equ $ - text_start
image_end:
