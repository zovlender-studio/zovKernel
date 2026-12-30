; zovBoot: UEFI-приложение, PE32+ собран руками (nasm -f bin).
; Выравнивание файла и секций одинаковое, поэтому RVA = смещение в файле.
bits 64
default rel
org 0

ALIGNMENT equ 0x1000
KERNEL_MAX equ 4 * 1024 * 1024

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
; r12 = SystemTable, r13 = GOP, r14 = номер режима, r15 = BootServices
efi_main:
    sub rsp, 40                 ; shadow space + выравнивание на 16
    mov [image_handle], rcx
    mov r12, rdx
    mov r15, [r12 + 96]         ; BootServices

    xor ecx, ecx                ; выключить watchdog (иначе ребут через 5 минут)
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    call [r15 + 256]

    lea rcx, [gop_guid]
    xor edx, edx
    lea r8, [gop]
    call [r15 + 320]            ; LocateProtocol
    test rax, rax
    jnz .fail
    mov r13, [gop]

    ; ищем 1920x1080 с 32-битным форматом RGB/BGR
    xor r14d, r14d
.next_mode:
    mov rax, [r13 + 24]         ; GOP->Mode
    cmp r14d, [rax]             ; MaxMode
    jae .use_current
    mov rcx, r13
    mov edx, r14d
    lea r8, [info_size]
    lea r9, [info]
    call [r13]                  ; QueryMode
    test rax, rax
    jnz .skip
    mov rax, [info]
    cmp dword [rax + 4], 1920
    jne .skip
    cmp dword [rax + 8], 1080
    jne .skip
    cmp dword [rax + 12], 1     ; 0 = RGBX, 1 = BGRX
    ja .skip
    mov rcx, r13
    mov edx, r14d
    call [r13 + 8]              ; SetMode
    jmp .use_current
.skip:
    inc r14d
    jmp .next_mode

.use_current:
    mov rax, [r13 + 24]
    mov rbx, [rax + 8]          ; Info
    cmp dword [rbx + 12], 1
    ja .fail
    mov rsi, [rax + 24]         ; адрес framebuffer

    mov eax, 0x001E3A8A         ; синий для BGRX
    cmp dword [rbx + 12], 0
    jne .fill
    mov eax, 0x008A3A1E         ; тот же цвет для RGBX
.fill:
    mov r8d, [rbx + 8]          ; высота
    mov r9d, [rbx + 32]         ; пикселей в строке (pitch / 4)
.row:
    mov rdi, rsi
    mov ecx, [rbx + 4]          ; ширина
    rep stosd
    lea rsi, [rsi + r9*4]
    dec r8d
    jnz .row

    lea rdx, [msg_ok]
    call print

; ---------- читаем \kernel.bin с того же раздела ----------
    mov rcx, [image_handle]
    lea rdx, [loaded_image_guid]
    lea r8, [loaded_image]
    call [r15 + 152]            ; HandleProtocol
    test rax, rax
    jnz .fail_file

    mov rax, [loaded_image]
    mov rcx, [rax + 24]         ; DeviceHandle
    lea rdx, [fs_guid]
    lea r8, [fs_proto]
    call [r15 + 152]
    test rax, rax
    jnz .fail_file

    mov rcx, [fs_proto]
    lea rdx, [root]
    call [rcx + 8]              ; OpenVolume
    test rax, rax
    jnz .fail_file

    mov rcx, [root]
    lea rdx, [file]
    lea r8, [kernel_path]
    mov r9d, 1                  ; только чтение
    mov qword [rsp + 32], 0     ; 5-й аргумент: атрибуты
    call [rcx + 8]              ; Open
    test rax, rax
    jnz .fail_file

    mov ecx, 2                  ; EfiLoaderData
    mov edx, KERNEL_MAX
    lea r8, [kernel_buf]
    call [r15 + 64]             ; AllocatePool
    test rax, rax
    jnz .fail_file

    mov rcx, [file]
    lea rdx, [kernel_size]      ; вход: размер буфера, выход: прочитано
    mov r8, [kernel_buf]
    call [rcx + 32]             ; Read
    test rax, rax
    jnz .fail_file
    cmp qword [kernel_size], KERNEL_MAX
    jae .fail_file              ; файл мог не влезть целиком
    cmp qword [kernel_size], 64
    jb .fail_elf
    mov rax, [kernel_buf]
    cmp dword [rax], 0x464C457F ; 0x7F 'E' 'L' 'F'
    jne .fail_elf

    ; размер в десятичном виде, пишем цифры с конца
    lea rdx, [msg_loaded]
    call print
    mov rax, [kernel_size]
    lea rdi, [num_end]
    mov ecx, 10
.digit:
    xor edx, edx
    div rcx
    add dl, '0'
    sub rdi, 2
    mov [rdi], dx
    test rax, rax
    jnz .digit
    mov rdx, rdi
    call print
    lea rdx, [msg_bytes]
    call print
    jmp .hang

.fail:
    lea rdx, [msg_fail]
    jmp .report
.fail_file:
    lea rdx, [msg_no_file]
    jmp .report
.fail_elf:
    lea rdx, [msg_not_elf]
.report:
    call print
.hang:
    hlt
    jmp .hang

; rdx = строка UTF-16
print:
    sub rsp, 40
    mov rcx, [r12 + 64]         ; ConOut
    call [rcx + 8]              ; OutputString
    add rsp, 40
    ret

align 8
gop_guid:
    dd 0x9042A9DE
    dw 0x23DC, 0x4A38
    db 0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A
loaded_image_guid:
    dd 0x5B1B31A1
    dw 0x9562, 0x11D2
    db 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B
fs_guid:
    dd 0x964E5B22
    dw 0x6459, 0x11D2
    db 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B

image_handle: dq 0
loaded_image: dq 0
fs_proto:     dq 0
root:         dq 0
file:         dq 0
kernel_buf:   dq 0
kernel_size:  dq KERNEL_MAX

gop:       dq 0
info:      dq 0
info_size: dq 0

kernel_path:
    dw __utf16__('\kernel.bin'), 0
msg_loaded:
    dw __utf16__('zovBoot: kernel.bin loaded, '), 0
msg_bytes:
    dw __utf16__(' bytes'), 13, 10, 0
msg_no_file:
    dw __utf16__('zovBoot: cannot read kernel.bin'), 13, 10, 0
msg_not_elf:
    dw __utf16__('zovBoot: kernel.bin is not an ELF'), 13, 10, 0
digits:
    times 20 dw 0
num_end:
    dw 0
msg_ok:
    dw __utf16__('zovBoot: framebuffer is ours'), 13, 10, 0
msg_fail:
    dw __utf16__('zovBoot: no usable GOP'), 13, 10, 0

    times ALIGNMENT - (($ - $$) % ALIGNMENT) db 0
text_size equ $ - text_start
image_end:
