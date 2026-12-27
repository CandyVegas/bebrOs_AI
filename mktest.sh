cd ~/myos
clang mkfs.c -o mkfs_t || exit 1
rm -rf tdata; mkdir tdata
set --
i=1
while [ $i -le 33 ]; do echo "file $i" > tdata/f$i; set -- "$@" tdata/f$i; i=$((i+1)); done
./mkfs_t test.img "$@" hello.txt motd.txt numbers.txt progs/hello progs/count progs/evil progs/crash progs/bad progs/overflow progs/ticker progs/iso progs/code progs/spin progs/ps progs/args progs/echo progs/ls progs/cat progs/rm progs/cp progs/wc progs/mkdir progs/edit progs/wtest progs/fdtest progs/pipetest progs/fdcat progs/fdput progs/forktest | tail -2
cp test.img disk.img
