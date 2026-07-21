# ZaroOS - Complete Operating System Makefile
# Builds the entire OS: bootloader -> kernel -> userland -> ISO

ARCH ?= x86_64
TARGET ?= $(ARCH)-elf
BUILD_DIR := build
ISO_DIR := $(BUILD_DIR)/iso
BOOT_DIR := $(ISO_DIR)/boot
GRUB_DIR := $(BOOT_DIR)/grub

CC := $(TARGET)-gcc
CXX := $(TARGET)-g++
AS := nasm
LD := $(TARGET)-ld
AR := $(TARGET)-ar

CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -ffreestanding -nostdlib -nostdinc \
          -fno-stack-protector -fno-pic -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
          -mcmodel=kernel -I kernel/include
CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -ffreestanding -nostdlib -nostdinc \
            -fno-stack-protector -fno-pic -mno-red-zone -fno-rtti -fno-exceptions \
            -mcmodel=kernel -I kernel/include
ASFLAGS := -f elf64
LDFLAGS := -T linker.ld -nostdlib -z max-page-size=0x1000

KERNEL_OBJS := $(wildcard kernel/*.o) $(wildcard kernel/**/*.o)

.PHONY: all clean run iso kernel bootloader userland libc desktop

all: iso

# ============================================================
# Bootloader
# ============================================================
bootloader/boot.o: bootloader/boot.asm
	$(AS) $(ASFLAGS) bootloader/boot.asm -o $@

bootloader/multiboot.o: bootloader/multiboot.asm
	$(AS) $(ASFLAGS) bootloader/multiboot.asm -o $@

bootloader: bootloader/boot.o bootloader/multiboot.o

# ============================================================
# Kernel Core
# ============================================================
kernel/kernel.o: kernel/kernel.c
	$(CC) $(CFLAGS) -c kernel/kernel.c -o $@

kernel/cpu/gdt.o: kernel/cpu/gdt.asm
	$(AS) $(ASFLAGS) kernel/cpu/gdt.asm -o $@

kernel/cpu/idt.o: kernel/cpu/idt.asm
	$(AS) $(ASFLAGS) kernel/cpu/idt.asm -o $@

kernel/cpu/isr.o: kernel/cpu/isr.c
	$(CC) $(CFLAGS) -c kernel/cpu/isr.c -o $@

kernel/cpu/syscall.o: kernel/cpu/syscall.c
	$(CC) $(CFLAGS) -c kernel/cpu/syscall.c -o $@

# Memory Management
kernel/mm/pmm.o: kernel/mm/pmm.c
	$(CC) $(CFLAGS) -c kernel/mm/pmm.c -o $@

kernel/mm/vmm.o: kernel/mm/vmm.c
	$(CC) $(CFLAGS) -c kernel/mm/vmm.c -o $@

kernel/mm/heap.o: kernel/mm/heap.c
	$(CC) $(CFLAGS) -c kernel/mm/heap.c -o $@

# Scheduler
kernel/sched/scheduler.o: kernel/sched/scheduler.c
	$(CC) $(CFLAGS) -c kernel/sched/scheduler.c -o $@

kernel/sched/task.o: kernel/sched/task.c
	$(CC) $(CFLAGS) -c kernel/sched/task.c -o $@

# File System
kernel/fs/vfs.o: kernel/fs/vfs.c
	$(CC) $(CFLAGS) -c kernel/fs/vfs.c -o $@

kernel/fs/fat32.o: kernel/fs/fat32.c
	$(CC) $(CFLAGS) -c kernel/fs/fat32.c -o $@

kernel/fs/ext4.o: kernel/fs/ext4.c
	$(CC) $(CFLAGS) -c kernel/fs/ext4.c -o $@

# Network
kernel/net/tcpip.o: kernel/net/tcpip.c
	$(CC) $(CFLAGS) -c kernel/net/tcpip.c -o $@

kernel/net/dns.o: kernel/net/dns.c
	$(CC) $(CFLAGS) -c kernel/net/dns.c -o $@

kernel/net/dhcp.o: kernel/net/dhcp.c
	$(CC) $(CFLAGS) -c kernel/net/dhcp.c -o $@

kernel/net/http.o: kernel/net/http.c
	$(CC) $(CFLAGS) -c kernel/net/http.c -o $@

# Drivers
kernel/drivers/keyboard.o: kernel/drivers/keyboard.c
	$(CC) $(CFLAGS) -c kernel/drivers/keyboard.c -o $@

kernel/drivers/mouse.o: kernel/drivers/mouse.c
	$(CC) $(CFLAGS) -c kernel/drivers/mouse.c -o $@

kernel/drivers/usb.o: kernel/drivers/usb.c
	$(CC) $(CFLAGS) -c kernel/drivers/usb.c -o $@

kernel/drivers/disk.o: kernel/drivers/disk.c
	$(CC) $(CFLAGS) -c kernel/drivers/disk.c -o $@

kernel/drivers/nic.o: kernel/drivers/nic.c
	$(CC) $(CFLAGS) -c kernel/drivers/nic.c -o $@

kernel/drivers/wifi.o: kernel/drivers/wifi.c
	$(CC) $(CFLAGS) -c kernel/drivers/wifi.c -o $@

# Graphics
kernel/graphics/framebuffer.o: kernel/graphics/framebuffer.c
	$(CC) $(CFLAGS) -c kernel/graphics/framebuffer.c -o $@

kernel/graphics/gui.o: kernel/graphics/gui.c
	$(CC) $(CFLAGS) -c kernel/graphics/gui.c -o $@

# Sound
kernel/sound/audio.o: kernel/sound/audio.c
	$(CC) $(CFLAGS) -c kernel/sound/audio.c -o $@

# Security
kernel/security/perms.o: kernel/security/perms.c
	$(CC) $(CFLAGS) -c kernel/security/perms.c -o $@

kernel/security/firewall.o: kernel/security/firewall.c
	$(CC) $(CFLAGS) -c kernel/security/firewall.c -o $@

kernel/security/crypto.o: kernel/security/crypto.c
	$(CC) $(CFLAGS) -c kernel/security/crypto.c -o $@

# IPC
kernel/ipc/ipc.o: kernel/ipc/ipc.c
	$(CC) $(CFLAGS) -c kernel/ipc/ipc.c -o $@

# ============================================================
# Kernel Link
# ============================================================
KERNEL_ALL_OBJS := bootloader/boot.o bootloader/multiboot.o \
                   kernel/kernel.o \
                   kernel/cpu/gdt.o kernel/cpu/idt.o kernel/cpu/isr.o kernel/cpu/syscall.o \
                   kernel/mm/pmm.o kernel/mm/vmm.o kernel/mm/heap.o \
                   kernel/sched/scheduler.o kernel/sched/task.o \
                   kernel/fs/vfs.o kernel/fs/fat32.o kernel/fs/ext4.o \
                   kernel/net/tcpip.o kernel/net/dns.o kernel/net/dhcp.o kernel/net/http.o \
                   kernel/drivers/keyboard.o kernel/drivers/mouse.o kernel/drivers/usb.o \
                   kernel/drivers/disk.o kernel/drivers/nic.o kernel/drivers/wifi.o \
                   kernel/graphics/framebuffer.o kernel/graphics/gui.o \
                   kernel/sound/audio.o \
                   kernel/security/perms.o kernel/security/firewall.o kernel/security/crypto.o \
                   kernel/ipc/ipc.o

kernel.bin: $(KERNEL_ALL_OBJS)
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_ALL_OBJS)

kernel: kernel.bin

# ============================================================
# Userland C Library
# ============================================================
libc/libc.o: libc/libc.c
	$(CC) $(CFLAGS) -DUSERLAND -c libc/libc.c -o $@

libc: libc/libc.o

# ============================================================
# Desktop Environment
# ============================================================
desktop/wm/window_manager.o: desktop/wm/window_manager.c
	$(CC) $(CFLAGS) -c desktop/wm/window_manager.c -o $@

desktop/shell/terminal.o: desktop/shell/terminal.c
	$(CC) $(CFLAGS) -c desktop/shell/terminal.c -o $@

desktop/shell/desktop_env.o: desktop/shell/desktop_env.c
	$(CC) $(CFLAGS) -c desktop/shell/desktop_env.c -o $@

desktop/apps/file_manager.o: desktop/apps/file_manager.c
	$(CC) $(CFLAGS) -c desktop/apps/file_manager.c -o $@

desktop/apps/settings.o: desktop/apps/settings.c
	$(CC) $(CFLAGS) -c desktop/apps/settings.c -o $@

desktop/apps/calculator.o: desktop/apps/calculator.c
	$(CC) $(CFLAGS) -c desktop/apps/calculator.c -o $@

desktop/apps/text_editor.o: desktop/apps/text_editor.c
	$(CC) $(CFLAGS) -c desktop/apps/text_editor.c -o $@

desktop/apps/image_viewer.o: desktop/apps/image_viewer.c
	$(CC) $(CFLAGS) -c desktop/apps/image_viewer.c -o $@

desktop/apps/audio_player.o: desktop/apps/audio_player.c
	$(CC) $(CFLAGS) -c desktop/apps/audio_player.c -o $@

desktop/apps/video_player.o: desktop/apps/video_player.c
	$(CC) $(CFLAGS) -c desktop/apps/video_player.c -o $@

desktop/apps/pdf_reader.o: desktop/apps/pdf_reader.c
	$(CC) $(CFLAGS) -c desktop/apps/pdf_reader.c -o $@

desktop/apps/web_browser.o: desktop/apps/web_browser.c
	$(CC) $(CFLAGS) -c desktop/apps/web_browser.c -o $@

# ============================================================
# ISO Image
# ============================================================
iso: kernel.bin
	@mkdir -p $(GRUB_DIR)
	cp kernel.bin $(BOOT_DIR)/kernel.bin
	echo 'set timeout=0' > $(GRUB_DIR)/grub.cfg
	echo 'set default=0' >> $(GRUB_DIR)/grub.cfg
	echo 'menuentry "ZaroOS" {' >> $(GRUB_DIR)/grub.cfg
	echo '    multiboot2 /boot/kernel.bin' >> $(GRUB_DIR)/grub.cfg
	echo '    boot' >> $(GRUB_DIR)/grub.cfg
	echo '}' >> $(GRUB_DIR)/grub.cfg
	grub-mkrescue -o zaroos.iso $(ISO_DIR) 2>/dev/null || \
	xorriso -as mkisofs -b boot/grub/i386-pc/eltorito.img \
	        -no-emul-boot -boot-load-size 4 -boot-info-table \
	        -o zaroos.iso $(ISO_DIR)

# ============================================================
# Run in QEMU
# ============================================================
run: iso
	qemu-system-x86_64 -cdrom zaroos.iso -m 2G -enable-kvm \
	                   -vga std -soundhw hda -netdev user,id=n1 \
	                   -device e1000,netdev=n1 -usb -device usb-tablet

run-debug: iso
	qemu-system-x86_64 -cdrom zaroos.iso -m 2G -enable-kvm \
	                   -vga std -s -S -no-reboot -no-shutdown

# ============================================================
# Clean
# ============================================================
clean:
	rm -rf kernel/*.o kernel/**/*.o
	rm -rf bootloader/*.o
	rm -rf desktop/**/*.o
	rm -rf libc/*.o
	rm -rf userland/*.o
	rm -f kernel.bin zaroos.iso
	rm -rf $(BUILD_DIR)

# ============================================================
# Disk Image for VirtualBox
# ============================================================
disk.img: iso
	qemu-img create -f raw disk.img 2G
	(echo "g"; echo "n"; echo "1"; echo ""; echo "+500M"; echo "t"; echo "1"; echo "w") | fdisk disk.img 2>/dev/null || true
	mkfs.fat -F32 disk.img 2>/dev/null || true
