CC = x86_64-elf-gcc
LD = x86_64-elf-ld
DISK = ../disk.img
CFLAGS = -ffreestanding -fpie -fno-stack-protector -mno-red-zone -mno-mmx -mno-sse \
	-fno-builtin -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables -O2 -Wall

all: build/hello.elf build/snake.elf

build/hello.elf: hello.asm
	mkdir -p build
	nasm -f elf64 hello.asm -o build/hello.o
	$(LD) -m elf_x86_64 -n -Ttext=0x8000001000 -o $@ build/hello.o

build/snake.elf: snake.c zov.h user.ld
	mkdir -p build
	$(CC) $(CFLAGS) -c snake.c -o build/snake.o
	$(LD) -m elf_x86_64 -n -s -T user.ld -o $@ build/snake.o

install: all
	python3 ../tools/zovput.py $(DISK) build/hello.elf hello
	python3 ../tools/zovput.py $(DISK) build/snake.elf snake

.PHONY: all install
