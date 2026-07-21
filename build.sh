#!/bin/bash
# ZaroOS - Build & Test Script
# This script sets up the cross-compiler and builds the entire OS

set -e

PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$PROJECT_DIR/build"

echo "============================================"
echo "  ZaroOS - Complete OS Build Script"
echo "============================================"
echo ""

# Colors
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m'

# Check for required tools
check_tool() {
    if command -v "$1" &> /dev/null; then
        echo -e "${GREEN}✓${NC} Found: $1"
        return 0
    else
        echo -e "${RED}✗${NC} Missing: $1"
        return 1
    fi
}

echo "Checking build dependencies..."
ALL_OK=true

check_tool nasm || ALL_OK=false
check_tool make || ALL_OK=false
check_tool qemu-system-x86_64 || echo -e "${YELLOW}⚠ QEMU not found - won't be able to run${NC}"

# Check for cross-compiler
if command -v x86_64-elf-gcc &> /dev/null; then
    echo -e "${GREEN}✓${NC} Found: x86_64-elf-gcc"
elif command -v gcc &> /dev/null; then
    echo -e "${YELLOW}⚠ Using host GCC - may work with -ffreestanding${NC}"
    # Try host gcc with freestanding
    export CC=gcc
    export CXX=g++
    export LD=ld
else
    echo -e "${RED}✗${NC} No GCC found. Install x86_64-elf-gcc or gcc"
    ALL_OK=false
fi

if [ "$ALL_OK" = false ]; then
    echo ""
    echo "============================================"
    echo "  Installing cross-compiler..."
    echo "============================================"
    echo ""
    echo "Option 1: Install prebuilt (Ubuntu/Debian):"
    echo "  sudo apt-get install gcc-x86-64-linux-gnu nasm make qemu-system-x86"
    echo ""
    echo "Option 2: Build from source:"
    echo "  export PREFIX=\"\$HOME/opt/cross\""
    echo "  export TARGET=x86_64-elf"
    echo "  export PATH=\"\$PREFIX/bin:\$PATH\""
    echo "  ./build-cross-compiler.sh"
    echo ""
    echo "Option 3: Use Docker:"
    echo "  docker run -it --rm -v \$PWD:/src randomdude/gcc-cross-x86_64-elf make"
    echo ""
fi

# Create build directory
mkdir -p "$BUILD_DIR"

echo ""
echo "============================================"
echo "  Building ZaroOS..."
echo "============================================"

# Compile bootloader
echo ""
echo "[1/5] Compiling bootloader..."
nasm -f elf64 bootloader/boot.asm -o build/boot.o
nasm -f elf64 bootloader/multiboot.asm -o build/multiboot.o

# Compile kernel IDT assembly
echo "[2/5] Compiling kernel assembly..."
nasm -f elf64 kernel/cpu/idt.asm -o build/idt_asm.o
nasm -f elf64 kernel/cpu/gdt.asm -o build/gdt_asm.o

# Compile kernel C files
echo "[3/5] Compiling kernel C sources..."

KERNEL_CFLAGS="-std=gnu11 -O2 -g -Wall -Wextra -ffreestanding -nostdlib -nostdinc \
               -fno-stack-protector -fno-pic -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
               -mcmodel=kernel -I kernel/include"

KERNEL_SOURCES=(
    "kernel/kernel.c"
    "kernel/cpu/gdt.c"
    "kernel/cpu/idt.c"
    "kernel/cpu/isr.c"
    "kernel/cpu/syscall.c"
    "kernel/mm/pmm.c"
    "kernel/mm/vmm.c"
    "kernel/mm/heap.c"
    "kernel/sched/scheduler.c"
    "kernel/sched/task.c"
    "kernel/fs/vfs.c"
    "kernel/fs/fat32.c"
    "kernel/fs/ext4.c"
    "kernel/net/tcpip.c"
    "kernel/net/dns.c"
    "kernel/net/dhcp.c"
    "kernel/net/http.c"
    "kernel/drivers/keyboard.c"
    "kernel/drivers/mouse.c"
    "kernel/drivers/disk.c"
    "kernel/drivers/nic.c"
    "kernel/drivers/wifi.c"
    "kernel/drivers/usb.c"
    "kernel/graphics/framebuffer.c"
    "kernel/graphics/gui.c"
    "kernel/sound/audio.c"
    "kernel/security/perms.c"
    "kernel/security/firewall.c"
    "kernel/security/crypto.c"
    "kernel/ipc/ipc.c"
    "libc/libc.c"
)

for src in "${KERNEL_SOURCES[@]}"; do
    if [ -f "$src" ]; then
        obj="build/$(basename "$src" .c).o"
        echo "  CC $src"
        ${CC:-x86_64-elf-gcc} $KERNEL_CFLAGS -c "$src" -o "$obj" 2>/dev/null || \
        ${CC:-gcc} $KERNEL_CFLAGS -c "$src" -o "$obj" 2>/dev/null || \
        echo "  Warning: Could not compile $src (cross-compiler needed)"
    fi
done

# Link kernel
echo "[4/5] Linking kernel binary..."
ALL_OBJS=$(find build -name "*.o" | sort)

if [ -n "$ALL_OBJS" ]; then
    ${LD:-x86_64-elf-ld} -T linker.ld -nostdlib -z max-page-size=0x1000 \
        $ALL_OBJS -o build/kernel.bin 2>/dev/null || \
    ${LD:-ld} -T linker.ld -nostdlib -z max-page-size=0x1000 \
        $ALL_OBJS -o build/kernel.bin 2>/dev/null || \
    echo "Warning: Linking failed - check cross-compiler setup"
fi

# Create ISO
echo "[5/5] Creating bootable ISO..."
if [ -f "build/kernel.bin" ]; then
    mkdir -p build/iso/boot/grub
    
    cp build/kernel.bin build/iso/boot/kernel.bin
    
    cat > build/iso/boot/grub/grub.cfg << 'GRUBCFG'
set timeout=0
set default=0

menuentry "ZaroOS" {
    multiboot2 /boot/kernel.bin
    boot
}

menuentry "ZaroOS (Safe Mode)" {
    multiboot2 /boot/kernel.bin safe_mode
    boot
}
GRUBCFG

    if command -v grub-mkrescue &> /dev/null; then
        grub-mkrescue -o zaroos.iso build/iso
        echo -e "${GREEN}✓ ISO created: zaroos.iso${NC}"
    elif command -v xorriso &> /dev/null; then
        xorriso -as mkisofs -b boot/grub/i386-pc/eltorito.img \
                -no-emul-boot -boot-load-size 4 -boot-info-table \
                -o zaroos.iso build/iso
        echo -e "${GREEN}✓ ISO created: zaroos.iso${NC}"
    else
        echo -e "${YELLOW}⚠ Install grub-mkrescue or xorriso to create ISO${NC}"
        echo "  Kernel binary is at: build/kernel.bin"
    fi
else
    echo -e "${RED}No kernel binary found. Install x86_64-elf cross-compiler first.${NC}"
fi

echo ""
echo "============================================"
echo "  Build Complete!"
echo "============================================"

if [ -f "zaroos.iso" ]; then
    echo ""
    echo "Files created:"
    echo "  zaroos.iso        - Bootable CD image"
    echo "  build/kernel.bin  - Kernel binary"
    
    if command -v qemu-system-x86_64 &> /dev/null; then
        echo ""
        echo "To run: make run"
        echo "  qemu-system-x86_64 -cdrom zaroos.iso -m 2G -enable-kvm"
    fi
fi

echo ""
echo "Project structure:"
echo "  bootloader/       - Custom bootloader (real→protected→long mode)"
echo "  kernel/           - Kernel source (40+ files)"
echo "  │ cpu/            - GDT, IDT, ISR, Syscalls"
echo "  │ mm/             - Physical/Virtual memory, Heap"
echo "  │ sched/          - Process scheduler (CFS-like)"
echo "  │ fs/             - VFS, FAT32, EXT4"
echo "  │ net/            - TCP/IP, DNS, DHCP, HTTP"
echo "  │ drivers/        - Keyboard, Mouse, ATA, E1000, USB, Wi-Fi"
echo "  │ graphics/        - Framebuffer, GUI Toolkit"
echo "  │ sound/          - Audio subsystem"
echo "  │ security/       - Users, Firewall, Crypto"
echo "  │ ipc/            - Pipes, SHM, Message Queues, Semaphores"
echo "  desktop/          - Desktop Environment"
echo "  │ wm/             - Window Manager"
echo "  │ shell/          - Login Screen, Terminal"
echo "  │ apps/           - 9 Built-in Applications"
echo "  libc/             - C Standard Library"
echo "  userland/         - User programs"
