[bits 64]
section .text
global syscall_entry
extern syscall_handler
extern syscall_stack_top

syscall_entry:
    mov [rel user_rsp], rsp
    mov rsp, [rel syscall_stack_top]

    push rcx        ; return RIP
    push r11        ; RFLAGS
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15

    mov r12, rdi    ; a1
    mov r13, rsi    ; a2
    mov r14, rdx    ; a3

    mov rdi, rax    ; num
    mov rsi, r12    ; a1
    mov rdx, r13    ; a2
    mov rcx, r14    ; a3   <-- ЭТО БЫЛО ПРОПУЩЕНО

    call syscall_handler

    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    pop r11
    pop rcx

    push 0x23
    push qword [rel user_rsp]
    push r11
    push 0x1B
    push rcx
    iretq

section .bss
user_rsp:
    resq 1
