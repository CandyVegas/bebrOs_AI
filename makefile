.PHONY: all build run clean

all: run

build:
	mkdir -p build

	# Assembly entry
	nasm -f elf64 kernel/entry.asm -o build/entry.o

	# Compile 64-bit C kernel
	gcc -m64 -ffreestanding \
	    -fno-pie -fno-pic \
	    -fno-stack-protector \
	    -fno-builtin \
	    -mno-red-zone \
	    -mno-mmx -mno-sse -mno-sse2 \
	    -c kernel/kernel.c -o build/kernel.o

	# Link kernel
	ld -m elf_x86_64 -nostdlib \
	    -T linker.ld \
	    build/entry.o build/kernel.o \
	    -o build/kernel.elf

	# Convert ELF to binary
	objcopy -O binary build/kernel.elf build/kernel.bin

	# Create boot image
	sectors=$$(( ($$(stat -c%s build/kernel.bin) + 511) / 512 )); \
	if [ $$sectors -lt 1 ] || [ $$sectors -gt 127 ]; then \
	    echo "Kernel must fit in 1-127 sectors"; exit 1; \
	fi; \
	nasm -f bin -DKERNEL_SECTORS=$$sectors boot/boot.asm -o build/boot.bin; \
	test "$$(stat -c%s build/boot.bin)" -eq 512; \
	cat build/boot.bin build/kernel.bin > build/os.img; \
	truncate -s $$((512 + $$sectors * 512)) build/os.img

run: build
	qemu-system-x86_64 \
	    -drive format=raw,file=build/os.img,if=ide \
	    -m 128M

clean:
	rm -rf build