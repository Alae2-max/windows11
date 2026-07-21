# ZaroOS - A Complete Modern Operating System

## Overview
ZaroOS is a fully-featured 64-bit operating system written from scratch in C, C++, and Assembly. It features a custom bootloader, monolithic kernel, desktop environment, window manager, and suite of applications.

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    User Applications                         │
│  ┌──────┐ ┌────────┐ ┌──────┐ ┌────────┐ ┌───────────────┐ │
│  │Terminal│ │Browser │ │Editor│ │Settings│ │File Manager...│ │
│  └──────┘ └────────┘ └──────┘ └────────┘ └───────────────┘ │
├─────────────────────────────────────────────────────────────┤
│                  Desktop Environment                         │
│  ┌──────────────────────────────────────────────────────┐   │
│  │         Window Manager / Compositor                   │   │
│  │  ┌─────────────────────────────────────────────────┐ │   │
│  │  │           GUI Toolkit (Buttons, Inputs...)      │ │   │
│  │  └─────────────────────────────────────────────────┘ │   │
│  └──────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────┤
│                      Kernel Space                            │
│  ┌──────────┬──────────┬──────────┬──────────────────────┐  │
│  │ Scheduler│    VFS   │  Network │      Drivers         │  │
│  │ (CFS)    │ (FAT32/  │ (TCP/IP/ │ (KBD/Mouse/USB/ATA/  │  │
│  │          │  EXT4)   │  DNS/    │  NIC/WiFi/Audio)     │  │
│  │ Memory   │ Security │  DHCP/   │                      │  │
│  │ Manager  │ (Users/  │  HTTP)   │    Graphics          │  │
│  │ (PMM/VMM)│  Firewall│          │    (Framebuffer/GUI) │  │
│  │          │ /Crypto) │          │                      │  │
│  ├──────────┴──────────┴──────────┴──────────────────────┤  │
│  │                 System Call Interface                  │  │
│  ├───────────────────────────────────────────────────────┤  │
│  │            Interrupt Handling (IDT/ISR/IRQ)           │  │
│  ├───────────────────────────────────────────────────────┤  │
│  │               GDT / TSS / Paging Setup                │  │
├─────────────────────────────────────────────────────────────┤
│                     Bootloader                               │
│  ┌──────────────────────────────────────────────────────┐   │
│  │  Stage 1 (boot.asm): Real mode → Protected → Long    │   │
│  │  Stage 2 (multiboot.asm): GRUB2 multiboot support    │   │
│  └──────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
```

## Features

### Kernel
- **64-bit x86_64 architecture** with 4-level paging
- **Custom bootloader** with real → protected → long mode transitions
- **Multiboot2** compliance for GRUB booting
- **Physical Memory Manager** (bitmap-based page allocator)
- **Virtual Memory Manager** (PML4/PDPT/PD/PT with demand paging)
- **Kernel Heap** (dlmalloc-style segregated free lists)
- **Completely Fair Scheduler (CFS)** with priority, nice, and time slices
- **Process Management**: fork(), execve(), waitpid(), task creation
- **IPC**: Pipes, Shared Memory, Message Queues, Semaphores, Signals
- **Virtual File System** with mount points and unified file API
- **FAT32 Driver** (read/write, directory listing, cluster chains)
- **EXT4 Driver** (read support, inode traversal, directory entries)
- **TCP/IP Stack** (Ethernet, IP, TCP, UDP, ICMP, ARP)
- **DNS Resolver** with UDP-based queries
- **DHCP Client** for automatic network configuration
- **HTTP/HTTPS Client** (GET/POST with URL parsing)
- **Firewall** with rule-based packet filtering
- **User Management** (add/del/auth with SHA-256 password hashing)
- **Permissions System** (read/write/execute for user/group/other)
- **AES-256 Encryption** with GCM mode
- **SHA-256 Hashing** with HMAC support
- **Base64 Encoding/Decoding**
- **Random Number Generation** (xorshift*)

### Drivers
- **PS/2 Keyboard** with US QWERTY layout, modifiers, and key state tracking
- **PS/2 Mouse** with 3-byte packet protocol, position tracking, and scroll
- **ATA/IDE Disk** (PIO mode, LBA28/LBA48, master/slave detection)
- **E1000 Network Card** (MMIO-based, RX/TX descriptor rings)
- **Wi-Fi** (software interface with network scanning and WPA2)
- **USB** (UHCI controller initialization and transfer support)
- **Intel HD Audio** (HDA register interface, AC97 fallback)

### Graphics
- **Framebuffer** with double buffering support
- **Pixel-level drawing**: lines, rectangles, circles, rounded rects
- **8x16 bitmap font** rendering with foreground/background colors
- **BMP image loader** and renderer (scaled, rotated)
- **Dark/Light theme** system with full GUI toolkit
- **GUI Widgets**: Buttons, Inputs, Checkboxes, Dropdowns, Progress bars, Scrollbars, Windows

### Desktop Environment
- **Window Manager** with compositing, dragging, resizing
- **Taskbar** with start menu, window buttons, system tray, clock
- **Desktop icons** (Computer, Documents, Terminal, Browser, Settings)
- **Login Screen** with username/password authentication
- **Notification system** with toast popups

### Applications (All Built-in)
| Application | Description |
|------------|-------------|
| Terminal | Shell with built-in commands (ls, cd, cat, ps, mem, etc.) |
| File Manager | Directory browser with file listing |
| Settings | System configuration (Display, Sound, Network, Accounts) |
| Calculator | Basic arithmetic (+-*/=) with GUI keypad |
| Text Editor | Multi-line editing with save/load |
| Image Viewer | BMP image display with zoom |
| Audio Player | WAV playback with controls and progress |
| Video Player | Video playback with controls |
| PDF Reader | PDF text extraction and page navigation |
| Web Browser | HTML5/CSS3 rendering, HTTP GET/POST, tabbed interface |

## Building

### Prerequisites
- Cross-compiler toolchain: `x86_64-elf-gcc`, `x86_64-elf-g++`, `x86_64-elf-ld`
- NASM assembler
- GRUB2 (for ISO creation): `grub-mkrescue` or `xorriso`
- QEMU (for testing)

### Build Commands
```bash
# Build everything
make all

# Build and run in QEMU
make run

# Build and debug with GDB
make run-debug

# Create disk image for VirtualBox
make disk.img

# Clean build artifacts
make clean
```

### Running in VirtualBox
1. Build with `make disk.img`
2. Create a new VM in VirtualBox: Type: Other / Other (64-bit)
3. Attach `disk.img` as IDE Primary Master
4. Set RAM to 2GB, enable EFI boot
5. Start the VM

## System Calls
ZaroOS exposes ~80+ system calls for user-space programs:
- **File I/O**: read, write, open, close, stat, lseek, readdir, mkdir, rmdir, unlink
- **Process**: fork, execve, exit, waitpid, getpid, kill, nice, yield
- **Memory**: mmap, munmap, brk
- **Network**: socket, bind, listen, accept, connect, sendto, recvfrom
- **IPC**: pipe, shm, mq, sem, signal
- **ZaroOS-specific**: login, wm_create_window, clipboard, package management

## License
ZaroOS is provided for educational and research purposes.

## Authors
Built from scratch with complete kernel, drivers, desktop, and applications.
