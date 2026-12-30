[bits 64]
section .rodata
global user_prog_start
global user_prog_end
user_prog_start:
    incbin "build/user.elf"
user_prog_end:
