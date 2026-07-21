; ZaroOS - GDT Assembly Flush & Load
[BITS 64]
section .text

global gdt_flush
gdt_flush:
    ; Load GDT
    lgdt [rdi]
    
    ; Reload segment selectors
    mov ax, 0x10    ; Kernel data segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    
    ; Far return to reload CS
    pop rdi         ; Return address
    push 0x08       ; Kernel code segment
    push rdi
    retfq
