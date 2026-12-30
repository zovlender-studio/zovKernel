CC      = x86_64-elf-gcc
LD      = x86_64-elf-ld
NASM    = nasm
QEMU    = qemu-system-x86_64
OVMF    = /usr/share/ovmf/OVMF.fd

CFLAGS  = -m64 -ffreestanding -fno-pic -fno-pie -fno-stack-protector -mno-red-zone \
          -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -Wall -Wextra -O2 -Iinclude \
          -DIDT_DF_IST=1 -MMD -MP
LDFLAGS = -m elf_x86_64 -T src/linker.ld -nostdlib

BUILD   = build
ISO     = iso
KERNEL  = $(ISO)/boot/kernel.bin

# Все .c и .asm из src/ (user_prog.asm собирается отдельно в user.elf)
C_SRCS   = $(wildcard src/*.c)
ASM_SRCS = $(filter-out src/user_prog.asm,$(wildcard src/*.asm))
OBJS     = $(patsubst src/%.c,$(BUILD)/%.o,$(C_SRCS)) \
           $(patsubst src/%.asm,$(BUILD)/%.o,$(ASM_SRCS))

all: $(ISO)/zovOS.iso

$(BUILD):
	mkdir -p $(BUILD)

# --- пользовательская программа ---
# База 0x8000001000 = PML4[1]: свои таблицы страниц, не пересекается с identity-map ядра (PML4[0])
$(BUILD)/user.elf: src/user_prog.asm | $(BUILD)
	$(NASM) -f elf64 $< -o $(BUILD)/user.o
	$(LD) -m elf_x86_64 -Ttext=0x8000001000 -o $@ $(BUILD)/user.o

# user_blob.asm делает incbin build/user.elf
$(BUILD)/user_blob.o: src/user_blob.asm $(BUILD)/user.elf | $(BUILD)
	$(NASM) -f elf64 $< -o $@

# --- общие правила ---
$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.asm | $(BUILD)
	$(NASM) -f elf64 $< -o $@

$(BUILD)/kernel.elf: $(OBJS)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL): $(BUILD)/kernel.elf
	mkdir -p $(dir $@)
	cp $< $@

$(ISO)/zovOS.iso: $(KERNEL) $(ISO)/boot/grub/grub.cfg
	x86_64-elf-grub-mkrescue -o $@ $(ISO) 2>/dev/null

run: $(ISO)/zovOS.iso
	$(QEMU) -drive if=pflash,format=raw,readonly=on,file=$(OVMF) -cdrom $(ISO)/zovOS.iso -serial stdio -no-reboot -no-shutdown

clean:
	rm -rf $(BUILD) $(ISO)/zovOS.iso $(KERNEL)

# автозависимости от заголовков (сгенерированы -MMD)
-include $(wildcard $(BUILD)/*.d)

.PHONY: all run clean
