[bits 64]
section .text
global context_switch

; void context_switch(uint64_t *old_rsp, uint64_t new_rsp)
; rdi = адрес переменной, куда сохранить старый RSP
; rsi = новый RSP
context_switch:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15

    mov [rdi], rsp      ; сохранить текущий RSP
    mov rsp, rsi        ; переключиться на новый стек

    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
