section .multiboot
align 8
mb_start:
    dd 0xE85250D6                   ; magic Multiboot2
    dd 0                            ; i386
    dd mb_end - mb_start
    dd -(0xE85250D6 + 0 + (mb_end - mb_start))
align 8
    dw 5, 0                         ; тег framebuffer
    dd 20
    dd 1920, 1080, 32               ; желаемое разрешение и bpp
align 8
    dw 0, 0                         ; конец тегов
    dd 8
mb_end:

; zovBoot ищет эту метку и берёт отсюда адрес 64-битного входа
align 8
    db 'ZOVENTRY'
    dq _start64

section .bss
align 16
stack_bottom:
    resb 16384
stack_top:

global pml4
align 4096
pml4:
    resq 512
pdpt:
    resq 512
pd:
    resq 512*512                    ; 512 PD = 512 ГБ

section .data
align 8
mb_magic: dd 0
mb_info:  dd 0

section .text
[bits 32]
global _start
extern kmain

_start:
    cli
    cld
    mov [mb_magic], eax
    mov [mb_info], ebx

    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    mov ecx, 0
.fill_pdpt:
    mov eax, ecx
    shl eax, 12
    add eax, pd
    or eax, 0x03
    mov [pdpt + ecx*8], eax
    mov dword [pdpt + ecx*8 + 4], 0
    inc ecx
    cmp ecx, 512
    jl .fill_pdpt

    mov eax, pdpt
    or eax, 0x03
    mov [pml4], eax
    mov dword [pml4 + 4], 0

    mov ecx, 0
.fill_pd:
    mov eax, ecx
    shl eax, 21
    or eax, 0x83
    mov [pd + ecx*8], eax
    mov eax, ecx
    shr eax, 11                     ; старшие 32 бита физического адреса
    mov [pd + ecx*8 + 4], eax
    inc ecx
    cmp ecx, 512*512
    jl .fill_pd

    mov eax, pml4
    mov cr3, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    lgdt [gdt64_ptr]
    jmp 0x08:long_mode

section .rodata
gdt64:
    dq 0
.code:
    dq 0x00209A0000000000
.data:
    dq 0x0000920000000000
gdt64_end:

gdt64_ptr:
    dw gdt64_end - gdt64 - 1
    dq gdt64

section .text
[bits 64]
long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov rsp, stack_top

    mov edi, dword [mb_magic]
    mov esi, dword [mb_info]
    call kmain

.hang:
    cli
    hlt
    jmp .hang

; вход из zovBoot: уже long mode, edi = magic, esi = mbi
global _start64
_start64:
    cli
    cld
    mov [rel mb_magic], edi
    mov [rel mb_info], esi

    lea rbx, [rel pd]
    lea rdi, [rel pdpt]
    xor ecx, ecx
.pdpt:
    mov rax, rcx
    shl rax, 12
    add rax, rbx
    or rax, 0x03
    mov [rdi + rcx*8], rax
    inc ecx
    cmp ecx, 512
    jl .pdpt

    lea rax, [rel pdpt]
    or rax, 0x03
    mov [rel pml4], rax

    xor ecx, ecx
.pd:
    mov rax, rcx
    shl rax, 21
    or rax, 0x83
    mov [rbx + rcx*8], rax
    inc ecx
    cmp ecx, 512*512
    jl .pd

    ; то же состояние процессора, что и после GRUB
    mov rax, cr0
    btr rax, 16                     ; WP
    mov cr0, rax
    lea rax, [rel pml4]
    mov cr3, rax
    mov rax, 1 << 5                 ; только PAE
    mov cr4, rax

    lgdt [rel gdt64_ptr]
    lea rsp, [rel stack_top]
    push qword 0x08
    lea rax, [rel long_mode]
    push rax
    retfq
