OVMF ?= $(shell brew --prefix qemu)/share/qemu/edk2-x86_64-code.fd
EFI  = build/esp/EFI/BOOT/BOOTX64.EFI

all: $(EFI)

$(EFI): boot.asm
	mkdir -p $(dir $(EFI))
	nasm -f bin boot.asm -o $(EFI)

run: $(EFI)
	$(MAKE) -C .. build/kernel.elf
	cp ../build/kernel.elf build/esp/kernel.bin
	qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
		-drive format=raw,file=fat:rw:build/esp -net none -serial stdio

clean:
	rm -rf build

.PHONY: all run clean
