; ZaroOS Bootloader - Stage 1 (boot.asm)
; Loaded at 0x7C00 by BIOS, sets up GDT, enters 32-bit protected mode,
; sets up long mode paging, then enters 64-bit long mode.

[BITS 16]
[ORG 0x7C00]

section .text
global _start

_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00

    ; Save boot drive
    mov [boot_drive], dl

    ; Load Stage 2 from disk
    call load_stage2

    ; Enable A20 line
    call enable_a20

    ; Check CPUID
    call check_cpuid

    ; Check long mode support
    call check_long_mode

    ; Load GDT
    lgdt [gdt32_ptr]

    ; Enter 32-bit protected mode
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:protected_mode_entry

[BITS 32]
protected_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    ; Set up 4-level paging for long mode
    call setup_paging

    ; Enable PAE
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    ; Load CR3 with PML4 address
    mov eax, pml4_table
    mov cr3, eax

    ; Enable long mode in EFER MSR
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    ; Enable paging
    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    ; Load 64-bit GDT
    lgdt [gdt64_ptr]

    ; Jump to 64-bit code
    jmp 0x08:long_mode_entry

[BITS 64]
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov rsp, 0x90000

    ; Jump to kernel entry point
    extern kernel_main
    call kernel_main

    ; Halt if kernel returns
    cli
    hlt
    jmp $

; ============================================================
; Load Stage 2 from disk
; ============================================================
load_stage2:
    mov ah, 0x02        ; BIOS read sectors
    mov al, 64           ; 64 sectors (32KB)
    mov ch, 0            ; Cylinder 0
    mov cl, 2            ; Sector 2
    mov dh, 0            ; Head 0
    mov dl, [boot_drive]
    mov bx, 0x1000       ; Load to 0x1000:0x0000 = 0x10000
    int 0x13
    jc disk_error
    ret

disk_error:
    mov si, disk_err_msg
    call print_string
    jmp $

; ============================================================
; Enable A20 Line
; ============================================================
enable_a20:
    in al, 0x92
    or al, 2
    out 0x92, al
    ret

; ============================================================
; CPUID Check
; ============================================================
check_cpuid:
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 1 << 21
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    jz no_cpuid
    ret
no_cpuid:
    mov si, no_cpuid_msg
    call print_string
    jmp $

; ============================================================
; Long Mode Check
; ============================================================
check_long_mode:
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb no_long_mode

    mov eax, 0x80000001
    cpuid
    test edx, 1 << 29
    jz no_long_mode
    ret
no_long_mode:
    mov si, no_lm_msg
    call print_string
    jmp $

; ============================================================
; Setup Paging (Identity map first 2MB)
; ============================================================
setup_paging:
    ; Clear page tables
    mov edi, pml4_table
    mov ecx, 4096 * 5 / 4
    xor eax, eax
    rep stosd

    ; PML4[0] -> PDP table
    mov dword [pml4_table], pdp_table + 0x3    ; Present + Write

    ; PDP[0] -> Page Directory
    mov dword [pdp_table], pd_table + 0x3       ; Present + Write

    ; PD[0] -> 2MB pages, identity map first 2GB
    mov dword [pd_table], 0x0 + 0x83            ; Present + Write + Huge

    ; Map additional 2MB pages
    mov ecx, 511
    mov edi, pd_table + 8
    mov ebx, 0x200000
.map_loop:
    mov dword [edi], ebx
    or dword [edi], 0x83
    add ebx, 0x200000
    add edi, 8
    loop .map_loop

    ret

; ============================================================
; Print String in Real Mode
; ============================================================
print_string:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    int 0x10
    jmp print_string
.done:
    ret

; ============================================================
; Data
; ============================================================
boot_drive:     db 0
disk_err_msg:   db "Disk read error!", 0
no_cpuid_msg:   db "CPUID not supported!", 0
no_lm_msg:      db "Long mode not supported!", 0

; ============================================================
; 32-bit GDT
; ============================================================
gdt32_start:
    dq 0x0000000000000000    ; Null descriptor
    dq 0x00CF9A000000FFFF    ; 32-bit code (0x08)
    dq 0x00CF92000000FFFF    ; 32-bit data (0x10)
gdt32_end:
gdt32_ptr:
    dw gdt32_end - gdt32_start - 1
    dd gdt32_start

; ============================================================
; 64-bit GDT
; ============================================================
gdt64_start:
    dq 0x0000000000000000    ; Null descriptor
    dq 0x00AF9A000000FFFF    ; 64-bit code (0x08)
    dq 0x00AF92000000FFFF    ; 64-bit data (0x10)
    dq 0x00AFFA000000FFFF    ; User code (0x18)
    dq 0x00AFF2000000FFFF    ; User data (0x20)
    dq 0x0000000000000000    ; TSS low
    dq 0x0000000000000000    ; TSS high
gdt64_end:
gdt64_ptr:
    dw gdt64_end - gdt64_start - 1
    dq gdt64_start

; ============================================================
; Page Tables (must be page-aligned)
; ============================================================
align 4096
pml4_table:
    resq 512
pdp_table:
    resq 512
pd_table:
    resq 512
pt_table:
    resq 512

; ============================================================
; Boot signature
; ============================================================
times 510 - ($ - $$) db 0
dw 0xAA55
