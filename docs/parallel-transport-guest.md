# Reproduce the ordered race check in a local Linux guest

Use this fallback when native TSan startup fails before the [ordered probe](parallel-transport-release-gate.md#qualified-parallel-rerun). It boots a disposable Linux kernel with two emulated CPUs and no network, disks, host mounts or KVM. The guest runs the **committed** harness and compiles its own binaries. It is not a benchmark environment. Run it without competing builds: the harness allows 120 seconds for each compilation, which is tight under emulation.

The recipe targets the Ubuntu 26.04 x86-64 development environment with Bash, Git, GCC 15 development files, GNU coreutils (`gnu`-prefixed commands), `ldd`, APT package indexes and `dpkg-deb`. Allow about 2 GiB of free disk and 2 GiB of guest RAM plus emulator overhead. Only the package download needs network access. Packages are extracted locally, not installed. Package names and the available kernel ABI can change; the checkpoint used `linux-image-7.0.0-56-generic`, QEMU 10.2.1 and matching LLVM 18.1.8 packages.

From a trusted checkout on the branch to test, run the blocks in order in one Bash shell. Check the printed revision: local edits are not included.

```bash
set -euo pipefail
repo=$(git rev-parse --show-toplevel)
ref=$(git -C "$repo" rev-parse HEAD)
work=$(mktemp -d)
printf 'Guest evidence: %s, source: %s\n' "$work" "$ref"
cd "$work"
mkdir tools fs
mkdir -p fs/{dev,proc,sys,root,tmp,etc,lib64,usr/bin,usr/lib/x86_64-linux-gnu}
ln -s usr/bin fs/bin
ln -s usr/lib fs/lib
mkdir emulator llvm
(
    cd emulator
    apt-get download qemu-system-x86 qemu-system-data seabios busybox-static cpio \
        linux-image-7.0.0-56-generic libaio1t64 libfdt1 libfuse3-4 libibverbs1 \
        libjpeg-turbo8 libpmem1 librdmacm1t64 liburing2 libndctl6 libdaxctl1 \
        libnl-3-200 libnl-route-3-200 libkmod2
    for pkg in *.deb; do dpkg-deb -x "$pkg" ../tools; done
)
(
    cd llvm
    apt-get download clang-18 libclang-cpp18 libllvm18 libclang-common-18-dev \
        libclang-rt-18-dev libomp-18-dev libomp5-18
    for pkg in *.deb; do dpkg-deb -x "$pkg" ../fs; done
)
sha256sum emulator/*.deb llvm/*.deb > packages.sha256
```

Stage the compiler's host-side prerequisites, runtime libraries and source tree:

```bash
cp -f tools/usr/bin/busybox fs/usr/bin/
ln -s busybox fs/usr/bin/sh
cp -fL /usr/bin/{bash,git,grep,ld} fs/usr/bin/
for tool in cat head realpath dirname timeout mktemp sha256sum uname; do
    cp -fL "/usr/bin/gnu$tool" "fs/usr/bin/$tool"
done
mkdir -p fs/usr/lib/gcc/x86_64-linux-gnu
cp -rf /usr/lib/gcc/x86_64-linux-gnu/15 fs/usr/lib/gcc/x86_64-linux-gnu/
cp -rf /usr/include fs/usr/
lib=fs/usr/lib/x86_64-linux-gnu
cp -fL /usr/lib/x86_64-linux-gnu/{*crt*.o,libc.so,libc_nonshared.a,libm.so,libmvec.so.1,libresolv.so*,libpthread.a,libdl.a,librt.a,libstdc++.so.6,libgcc_s.so.1} "$lib/"
cp -fL /lib64/ld-linux-x86-64.so.2 fs/lib64/
LD_LIBRARY_PATH="$PWD/$lib" ldd fs/usr/bin/{bash,git,grep,ld,cat,head,realpath,dirname,timeout,mktemp,sha256sum,uname,clang++-18} \
    fs/usr/lib/llvm-18/lib/{libarcher.so,libomp.so} > ldd.log
if grep 'not found' ldd.log; then exit 2; fi
awk '$3 ~ /^\/(usr|lib)/ {print $3}' ldd.log | sort -u | while read -r path; do cp -fL "$path" "$lib/"; done
printf 'root:x:0:0:root:/root:/bin/bash\n' > fs/etc/passwd
printf 'root:x:0:\n' > fs/etc/group
git clone --no-local --depth=1 --single-branch "$repo" fs/src
test "$(git -C fs/src rev-parse HEAD)" = "$ref"
test -z "$(git -C fs/src status --porcelain)"
```

Pack the guest filesystem and send the harness status, commands, logs and metadata to the serial console before shutdown. QEMU's own exit code does **not** indicate whether the harness passed.

```bash
cat > fs/init <<'INIT'
#!/bin/sh
export PATH=/usr/bin:/bin HOME=/root LC_ALL=C
busybox mount -t devtmpfs devtmpfs /dev
busybox mount -t proc proc /proc
busybox mount -t sysfs sysfs /sys
busybox mkdir -p /dev/shm
busybox mount -t tmpfs tmpfs /dev/shm
exec </dev/console >/dev/console 2>&1
ulimit -c 0
cd /src || exit 1
uname -a
busybox nproc
cat /proc/sys/kernel/randomize_va_space /proc/sys/vm/mmap_rnd_bits
bash scripts/check-threadsanitizer.sh --ordered-batches
rc=$?
echo "HARNESS_STATUS=$rc"
for file in /tmp/desert-tsan.*/metadata.txt /tmp/desert-tsan.*/*.command /tmp/desert-tsan.*/*.status /tmp/desert-tsan.*/*.log; do
    echo "==== $file"
    cat "$file"
done
busybox poweroff -f
INIT
chmod 755 fs/init
(cd fs && find . -print0 | ../tools/usr/bin/cpio --null -o --format=newc --owner=0:0) > initrd
LD_LIBRARY_PATH="$work/tools/usr/lib/x86_64-linux-gnu" timeout -k 4 350 \
    tools/usr/bin/qemu-system-x86_64 -L tools/usr/share/qemu -bios tools/usr/share/seabios/bios-256k.bin \
    -accel tcg,thread=multi -cpu max -m 2048 -smp 2 -vga none -display none -serial stdio \
    -monitor none -nic none -no-reboot -kernel tools/boot/vmlinuz-7.0.0-56-generic \
    -initrd initrd -append 'console=ttyS0 quiet panic=1' > guest.log 2>&1
tr -d '\r' < guest.log > console.txt
grep -Fx "$ref" console.txt
grep -Fx 'HARNESS_STATUS=0' console.txt
```

Keep `guest.log` and `packages.sha256`. Inspect each process status and log in `console.txt`, not just the preview. Require the expected source revision, three successful empty controls, three successful two-worker OpenMP/Archer controls and five successful ordered runs with the Archer and overlap markers. A simulation race report fails the check. Missing evidence, failed builds, startup failures or timeouts without a race report are inconclusive. Do not select individual passing runs from different invocations.
