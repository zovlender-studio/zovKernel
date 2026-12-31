; zovBoot: UEFI-приложение, PE32+ собран руками (nasm -f bin).
; Выравнивание файла и секций одинаковое, поэтому RVA = смещение в файле.
bits 64
default rel
org 0

ALIGNMENT equ 0x1000
MAP_MAX equ 64 * 1024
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
    mov [fb_base], rsi
    mov ecx, [rbx + 4]
    mov [fb_w], ecx
    mov ecx, [rbx + 8]
    mov [fb_h], ecx
    mov ecx, [rbx + 32]
    mov [fb_ppsl], ecx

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

; ---------- разбор ELF: где ядро должно лежать ----------
    mov rsi, [kernel_buf]
    mov rbx, [rsi + 32]         ; e_phoff
    add rbx, rsi
    movzx ecx, word [rsi + 56]  ; e_phnum
    movzx edx, word [rsi + 54]  ; e_phentsize
    xor r8d, r8d                ; конец ядра
    mov r9, -1                  ; начало ядра
.scan_ph:
    cmp dword [rbx], 1          ; PT_LOAD
    jne .next_ph
    cmp qword [rbx + 24], 0x100000
    jb .fail_elf
    mov rax, [rbx + 24]
    cmp rax, r9
    cmovb r9, rax
    mov rax, [rbx + 8]          ; p_offset + p_filesz в пределах файла
    add rax, [rbx + 32]
    cmp rax, [kernel_size]
    ja .fail_elf
    mov rax, [rbx + 24]         ; p_paddr + p_memsz
    add rax, [rbx + 40]
    cmp rax, r8
    cmovg r8, rax
.next_ph:
    add rbx, rdx
    dec ecx
    jnz .scan_ph
    mov [kend], r8
    mov [kstart], r9

; ---------- ищем метку 64-битного входа ----------
    mov rbx, rsi
    mov rcx, [kernel_size]
    add rcx, rsi
    sub rcx, 16
    mov rax, 'ZOVENTRY'
.find:
    cmp rbx, rcx
    ja .fail_entry
    cmp [rbx], rax
    je .found
    add rbx, 8
    jmp .find
.found:
    mov rax, [rbx + 8]
    mov [entry64], rax

; ---------- буферы: mbi обязан быть ниже 4 ГБ ----------
    mov eax, 0xFFFFFFFF
    mov [mbi], rax
    mov ecx, 1                  ; AllocateMaxAddress
    mov edx, 2                  ; EfiLoaderData
    mov r8d, 16                 ; 64 КБ
    lea r9, [mbi]
    call [r15 + 40]             ; AllocatePages
    test rax, rax
    jnz .fail_mem

    mov ecx, 2
    mov edx, MAP_MAX
    lea r8, [mmap_buf]
    call [r15 + 64]             ; AllocatePool
    test rax, rax
    jnz .fail_mem

    ; ничего нашего не должно лежать там, куда копируется ядро
    mov rbx, [kend]
    lea rax, [efi_main]
    cmp rax, rbx
    jb .fail_mem
    cmp [kernel_buf], rbx
    jb .fail_mem
    cmp [mbi], rbx
    jb .fail_mem
    cmp [mmap_buf], rbx
    jb .fail_mem

    lea rdx, [msg_start]
    call print

; ---------- выход из boot services ----------
    mov r14d, 5                 ; попытки: карта могла измениться
.exit_try:
    mov qword [map_size], MAP_MAX
    lea rcx, [map_size]
    mov rdx, [mmap_buf]
    lea r8, [map_key]
    lea r9, [desc_size]
    lea rax, [desc_ver]
    mov [rsp + 32], rax
    call [r15 + 56]             ; GetMemoryMap
    test rax, rax
    jnz .red_map
    mov rcx, [image_handle]
    mov rdx, [map_key]
    call [r15 + 232]            ; ExitBootServices
    test rax, rax
    jz .exited
    dec r14d
    jnz .exit_try
    lea rsi, [ser_exit]         ; rax = статус ExitBootServices
    jmp .red_status
.red_map:
    lea rsi, [ser_map]
.red_status:
    mov r10, rax
    call serial_str
    mov rax, r10
    call serial_hex
    jmp .red

; дальше прошивки нет: ни печати, ни вызовов
.exited:
    cli
    cld
    lea rsp, [boot_stack_top]

; ---------- строим структуру Multiboot2 ----------
    mov rdi, [mbi]
    mov dword [rdi + 4], 0
    mov dword [rdi + 8], 8      ; тег framebuffer
    mov dword [rdi + 12], 32
    mov rax, [fb_base]
    mov [rdi + 16], rax
    mov eax, [fb_ppsl]
    shl eax, 2
    mov [rdi + 24], eax         ; pitch
    mov eax, [fb_w]
    mov [rdi + 28], eax
    mov eax, [fb_h]
    mov [rdi + 32], eax
    mov dword [rdi + 36], 0x0120 ; bpp = 32, тип = RGB

    mov dword [rdi + 40], 6     ; тег карты памяти
    mov dword [rdi + 48], 24    ; размер записи
    mov dword [rdi + 52], 0
    lea rbx, [rdi + 56]         ; сюда пишем записи
    mov rsi, [mmap_buf]
    mov r8, rsi
    add r8, [map_size]
    mov r9, [kend]
.desc:
    mov eax, [rsi]              ; тип
    mov r10, [rsi + 8]          ; начало
    mov r11, [rsi + 24]         ; страниц
    shl r11, 12                 ; длина
    ; 1,2 = загрузчик, 3,4 = boot services, 7 = свободная
    mov edx, 2                  ; для ядра: занято
    cmp eax, 7
    je .usable
    cmp eax, 1
    jb .check
    cmp eax, 4
    ja .check
.usable:
    mov edx, 1
    jmp .store
.check:
    ; ACPI (9, 10) под ядром терпим, остальное там быть не должно
    cmp eax, 9
    je .store
    cmp eax, 10
    je .store
    cmp r10, r9
    jae .store
    lea rax, [r10 + r11]
    cmp rax, [kstart]
    ja .red_busy
.store:
    mov [rbx], r10
    mov [rbx + 8], r11
    mov [rbx + 16], edx
    mov dword [rbx + 20], 0
    add rbx, 24
    add rsi, [desc_size]
    cmp rsi, r8
    jb .desc

    mov rax, rbx
    sub rax, rdi
    sub rax, 40
    mov [rdi + 44], eax         ; размер тега карты
    mov dword [rbx], 0          ; конечный тег
    mov dword [rbx + 4], 8
    lea rax, [rbx + 8]
    sub rax, rdi
    mov [rdi], eax              ; общий размер

; ---------- копируем сегменты ELF на место и прыгаем ----------
    mov r8, [kernel_buf]
    mov rbx, [r8 + 32]
    add rbx, r8
    movzx r9d, word [r8 + 56]
    movzx r10d, word [r8 + 54]
.load:
    cmp dword [rbx], 1
    jne .load_next
    mov rdi, [rbx + 24]
    mov rsi, r8
    add rsi, [rbx + 8]
    mov rcx, [rbx + 32]
    rep movsb
    mov rcx, [rbx + 40]
    sub rcx, [rbx + 32]
    xor eax, eax
    rep stosb                   ; .bss
.load_next:
    add rbx, r10
    dec r9d
    jnz .load

    mov edi, 0x36D76289         ; то же, что передавал бы GRUB
    mov esi, [mbi]
    jmp [entry64]

.red_busy:                      ; eax = тип, r10 = начало, r11 = длина
    mov r12d, [rsi]             ; тип участка
    lea rsi, [ser_busy]
    call serial_str
    mov rax, r12
    call serial_hex
    mov rax, r10
    call serial_hex
    mov rax, r11
    call serial_hex
    mov rax, [kend]
    call serial_hex
.red:                           ; красный экран: не смогли передать управление
    cli
    cld
    mov rdi, [fb_base]
    mov eax, [fb_ppsl]
    imul eax, [fb_h]
    mov ecx, eax
    mov eax, 0x00AA0000
    rep stosd
    jmp .hang

.fail_entry:
    lea rdx, [msg_no_entry]
    jmp .report
.fail_mem:
    lea rdx, [msg_mem]
    jmp .report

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

; прямой вывод в COM1: работает и после выхода из boot services
serial_char:                    ; al = символ
    mov bl, al
    mov dx, 0x3FD
.wait:
    in al, dx
    test al, 0x20
    jz .wait
    mov dx, 0x3F8
    mov al, bl
    out dx, al
    ret

serial_str:                     ; rsi = строка ASCII
    cld
.next:
    lodsb
    test al, al
    jz .done
    call serial_char
    jmp .next
.done:
    ret

serial_hex:                     ; rax = число, печатает 16 цифр и перевод строки
    mov r8, rax
    mov ecx, 16
.digit:
    rol r8, 4
    mov eax, r8d
    and eax, 15
    lea rsi, [hexchars]
    mov al, [rsi + rax]
    call serial_char
    dec ecx
    jnz .digit
    mov al, 13
    call serial_char
    mov al, 10
    call serial_char
    ret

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

fb_base:  dq 0
fb_w:     dd 0
fb_h:     dd 0
fb_ppsl:  dd 0
kend:     dq 0
kstart:   dq 0
entry64:  dq 0
mbi:      dq 0
mmap_buf: dq 0
map_size: dq 0
map_key:  dq 0
desc_size: dq 0
desc_ver: dq 0
align 16
    times 4096 db 0
boot_stack_top:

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
hexchars:  db '0123456789ABCDEF'
ser_exit:  db 'ExitBootServices failed, status:', 13, 10, 0
ser_map:   db 'GetMemoryMap failed, status:', 13, 10, 0
ser_busy:  db 'memory busy (type, start, length, kernel end):', 13, 10, 0
msg_start:
    dw __utf16__('zovBoot: starting kernel'), 13, 10, 0
msg_no_entry:
    dw __utf16__('zovBoot: no 64-bit entry in kernel, rebuild it'), 13, 10, 0
msg_mem:
    dw __utf16__('zovBoot: memory setup failed'), 13, 10, 0
msg_ok:
    dw __utf16__('zovBoot: framebuffer is ours'), 13, 10, 0
msg_fail:
    dw __utf16__('zovBoot: no usable GOP'), 13, 10, 0

    times ALIGNMENT - (($ - $$) % ALIGNMENT) db 0
text_size equ $ - text_start
image_end:
