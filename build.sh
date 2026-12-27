set -e
F="--target=aarch64-none-elf -ffreestanding -nostdlib -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-jump-tables -O2"
clang $F -c start.S -o start.o
clang $F -c kernel.c -o kernel.o
clang $F -c mmu.c -o mmu.o
clang $F -c blk.c -o blk.o
clang $F -c user.c -o user.o
ld.lld -z max-page-size=4096 -T linker.ld start.o kernel.o mmu.o blk.o user.o -o kernel.elf
qemu-system-aarch64 -M virt,gic-version=2 -m 128M -cpu cortex-a57 -nographic -kernel kernel.elf \
  -global virtio-mmio.force-legacy=false \
  -drive file=disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0
