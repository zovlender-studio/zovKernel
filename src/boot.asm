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
