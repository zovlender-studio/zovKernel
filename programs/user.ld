/* всё в одном сегменте: загрузчик ядра не умеет делить страницу на два */
ENTRY(_start)
PHDRS { all PT_LOAD; }
SECTIONS {
    . = 0x8000001000;
    .text : {
        *(.text.start)
        *(.text*)
        *(.rodata*)
        *(.data*)
        *(.bss*)
        *(COMMON)
    } :all
    /DISCARD/ : { *(.eh_frame) *(.note*) *(.comment) }
}
