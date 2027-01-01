[bits 64]
section .text
global _start
_start:
    mov rax, 1              ; write(1, msg, len)
    mov rdi, 1
    lea rsi, [rel msg]
    mov rdx, msg_len
    syscall

    mov rax, 2              ; exit
    xor rdi, rdi
    syscall
.hang:
    pause
    jmp .hang

msg:
    db "hello from a program on zovFS!", 10
msg_len equ $ - msg
