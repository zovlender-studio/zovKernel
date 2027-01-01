LD = x86_64-elf-ld
DISK = ../disk.img

build/hello.elf: hello.asm
	mkdir -p build
	nasm -f elf64 hello.asm -o build/hello.o
	$(LD) -m elf_x86_64 -n -Ttext=0x8000001000 -o $@ build/hello.o

install: build/hello.elf
	python3 ../tools/zovput.py $(DISK) build/hello.elf hello

.PHONY: install
