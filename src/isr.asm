; isr.asm - заглушки прерываний 0..47 и общий вход isr_common (x86-64, NASM)
;
; Раскладка стека на момент call isr_handler:
;   r15 r14 r13 r12 r11 r10 r9 r8 rbp rdi rsi rdx rcx rbx rax
;   vector, error_code
;   rip, cs, rflags, rsp, ss        <- пушит процессор
; Совпадает со struct interrupt_frame из idt.h.

bits 64
default rel

extern isr_handler
extern need_resched
extern sched_pick_next

section .text

; Векторы без кода ошибки: пушим 0 для единообразия фрейма.
%macro ISR_NOERR 1
isr_stub_%1:
    push qword 0
    push qword %1
    jmp isr_common
%endmacro

; Векторы с кодом ошибки: процессор уже положил его.
%macro ISR_ERR 1
isr_stub_%1:
    push qword %1
    jmp isr_common
%endmacro

%assign i 0
%rep 48
    %if (i == 8) || (i == 10) || (i == 11) || (i == 12) || (i == 13) || (i == 14) || (i == 17) || (i == 21) || (i == 29) || (i == 30)
        ISR_ERR i
    %else
        ISR_NOERR i
    %endif
    %assign i i+1
%endrep

isr_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    cld
    mov rdi, rsp            ; arg1 = interrupt_frame_t*
    call isr_handler

    ; --- preemptive switch ---
    cmp byte [rel need_resched], 0
    je .no_sched
    mov rdi, rsp
    call sched_pick_next
    mov rsp, rax
.no_sched:
    ; -------------------------

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    add rsp, 16             ; снять vector + error_code
    iretq

section .rodata
align 8
global isr_stub_table
isr_stub_table:
%assign i 0
%rep 48
    dq isr_stub_ %+ i
    %assign i i+1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
