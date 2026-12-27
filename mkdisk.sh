set -e
F="--target=aarch64-none-elf -ffreestanding -nostdlib -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-jump-tables -O2"
for p in hello count evil crash bad overflow ticker iso code spin ps args echo ls cat rm cp wc mkdir edit wtest fdtest pipetest fdcat fdput forktest; do
  clang $F -c progs/$p.c -o progs/$p.o
  ld.lld --oformat binary -T progs/prog.ld progs/$p.o -o progs/$p
done
clang -O2 -o mkfs mkfs.c
./mkfs disk.img hello.txt motd.txt numbers.txt progs/hello progs/count progs/evil progs/crash progs/bad progs/overflow progs/ticker progs/iso progs/code progs/spin progs/ps progs/args progs/echo progs/ls progs/cat progs/rm progs/cp progs/wc progs/mkdir progs/edit progs/wtest progs/fdtest progs/pipetest progs/fdcat progs/fdput progs/forktest
