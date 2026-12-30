[bits 64]
section .text
global _start
_start:
    mov rax, 1
    mov rdi, 1
    lea rsi, [rel msg]
    mov rdx, msg_len
    syscall

.hang:                      ; живём, пока шелл не выполнит user-exit
    pause
    jmp .hang
msg:
    db "Hello from ELF in Ring 3!", 10
msg_len equ $ - msg
