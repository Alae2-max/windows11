; ZaroOS Multiboot2 Header - For GRUB/multiboot2 compliance
; Provides alternative boot path via GRUB

[BITS 32]

section .multiboot
align 8

multiboot2_header_start:
    ; Magic number
    dd 0xE85250D6
    ; Architecture (0 = protected mode x86)
    dd 0
    ; Header length
    dd multiboot2_header_end - multiboot2_header_start
    ; Checksum
    dd -(0xE85250D6 + 0 + (multiboot2_header_end - multiboot2_header_start))

    ; Framebuffer tag
    align 8
    dw 5          ; type = framebuffer
    dw 1          ; flags
    dd 20         ; size
    dd 1024       ; width
    dd 768        ; height
    dd 32         ; depth

    ; Module alignment tag
    align 8
    dw 6          ; type = module align
    dw 0
    dd 8

    ; End tag
    align 8
    dw 0          ; type = end
    dw 0
    dd 8

multiboot2_header_end:

section .text
global _multiboot_entry
_multiboot_entry:
    ; Multiboot2 already has us in 32-bit protected mode
    ; Check if already in 64-bit
    ; Set up long mode same as boot.asm

    ; Save multiboot info
    mov [multiboot_magic], eax
    mov [multiboot_info], ebx

    ; Set up long mode paging
    call multiboot_setup_paging

    ; Enable PAE
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    ; Load PML4
    mov eax, mb_pml4_table
    mov cr3, eax

    ; Enable long mode
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    ; Enable paging
    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    ; Load 64-bit GDT from boot.asm symbols
    extern gdt64_ptr
    lgdt [gdt64_ptr]

    jmp 0x08:mb_long_mode

[BITS 64]
mb_long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov rsp, 0x90000

    extern kernel_main
    call kernel_main
    cli
    hlt

multiboot_setup_paging:
    mov edi, mb_pml4_table
    mov ecx, 4096 * 5 / 4
    xor eax, eax
    rep stosd

    mov dword [mb_pml4_table], mb_pdp_table + 0x3
    mov dword [mb_pdp_table], mb_pd_table + 0x3

    mov dword [mb_pd_table], 0x0 + 0x83
    mov ecx, 511
    mov edi, mb_pd_table + 8
    mov ebx, 0x200000
.mloop:
    mov dword [edi], ebx
    or dword [edi], 0x83
    add ebx, 0x200000
    add edi, 8
    loop .mloop
    ret

section .bss
multiboot_magic: resd 1
multiboot_info:  resd 1

align 4096
mb_pml4_table: resq 512
mb_pdp_table:  resq 512
mb_pd_table:   resq 512
mb_pt_table:   resq 512
