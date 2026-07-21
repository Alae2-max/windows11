; ZaroOS - IDT Assembly Stubs & Interrupt Entry Points
; These stubs save the CPU state, call the C handler, and restore.

[BITS 64]
section .text

; External C handler
extern isr_handler
extern irq_handler
extern schedule
extern scheduler_tick

; Common ISR handler (no error code pushed by CPU)
%macro ISR_NOERR 1
global isr_stub_%1
isr_stub_%1:
    cli
    push 0              ; Push dummy error code
    push %1             ; Push interrupt number
    jmp isr_common
%endmacro

; Common ISR handler (CPU pushes error code)
%macro ISR_ERR 1
global isr_stub_%1
isr_stub_%1:
    cli
    push %1             ; Push interrupt number
    jmp isr_common
%endmacro

; Generate ISR stubs for interrupts 0-31
ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

; Common ISR prologue
isr_common:
    ; Save all general-purpose registers
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    
    ; Save segment registers
    xor rax, rax
    mov ax, ds
    push rax
    mov ax, es
    push rax
    mov ax, fs
    push rax
    mov ax, gs
    push rax
    
    ; Set kernel segments
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    
    ; Pass pointer to the frame on stack
    mov rdi, rsp
    call isr_handler
    
    ; Restore segments
    pop rax
    mov gs, ax
    pop rax
    mov fs, ax
    pop rax
    mov es, ax
    pop rax
    mov ds, ax
    
    ; Restore general-purpose registers
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    
    ; Remove error code and interrupt number
    add rsp, 16
    
    ; Return from interrupt
    iretq

; ============================================================
; IRQ Stubs
; ============================================================
%macro IRQ_STUB 2
global irq_stub_%1
irq_stub_%1:
    cli
    push 0
    push %2
    jmp irq_common
%endmacro

IRQ_STUB 0,  32
IRQ_STUB 1,  33
IRQ_STUB 2,  34
IRQ_STUB 3,  35
IRQ_STUB 4,  36
IRQ_STUB 5,  37
IRQ_STUB 6,  38
IRQ_STUB 7,  39
IRQ_STUB 8,  40
IRQ_STUB 9,  41
IRQ_STUB 10, 42
IRQ_STUB 11, 43
IRQ_STUB 12, 44
IRQ_STUB 13, 45
IRQ_STUB 14, 46
IRQ_STUB 15, 47

; Common IRQ handler
irq_common:
    ; Save registers (same as ISR)
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    
    xor rax, rax
    mov ax, ds
    push rax
    mov ax, es
    push rax
    
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    
    mov rdi, rsp
    call irq_handler
    
    pop rax
    mov es, ax
    pop rax
    mov ds, ax
    
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    
    add rsp, 16
    iretq

; ============================================================
; Syscall Entry (int 0x80)
; ============================================================
global syscall_stub
syscall_stub:
    cli
    
    ; Save all caller-saved registers
    push rcx     ; User RIP (syscall clobbers RCX)
    push r11     ; User RFLAGS (syscall clobbers R11)
    
    ; Build int_frame_t on stack
    push rax
    push rbx
    push rcx    ; will be overridden below
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11   ; will be overwritten
    push r12
    push r13
    push r14
    push r15
    
    ; Switch to kernel segments
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    
    ; RAX = syscall number
    ; RDI, RSI, RDX, R10, R8, R9 = arguments
    extern syscall_handler
    call syscall_handler
    
    ; Restore registers
    pop r15
    pop r14
    pop r13
    pop r12
    add rsp, 16    ; skip r11, r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    add rsp, 8     ; skip rcx
    pop rbx
    pop rax
    add rsp, 16    ; skip saved rcx, r11
    
    iretq
