.PHONY: build

build:
	mkdir -p bd
	nasm -f bin kernel.asm -o bd/kernel.bin
	nasm -f bin -DKERNEL_SECTORS=$$(( ($$(stat -c%s bd/kernel.bin) + 511) / 512 )) boot.asm -o bd/boot.bin
	cat bd/boot.bin bd/kernel.bin > bd/os.bin
	truncate -s +65536 bd/os.bin
	qemu-system-i386 -drive format=raw,file=bd/os.bin
