/* ZaroOS - Process Scheduler (Completely Fair Scheduler-like) */
#include "types.h"
#include "sched.h"
#include "mm.h"
#include "vfs.h"
#include "idt.h"

static task_t *task_list = NULL;
static task_t *current_task = NULL;
static task_t *idle_task = NULL;
static u32 next_pid = 1;
static u64 jiffies = 0;
static spinlock_t sched_lock;

/* Ready queue (simple round-robin with priority) */
static task_t *ready_queue = NULL;
static u32 ready_count = 0;

/* Wait queues for sleeping tasks */
static task_t *sleep_queue = NULL;

void scheduler_init(void) {
    spinlock_init(&sched_lock);
    
    /* Create idle task */
    idle_task = kmalloc(sizeof(task_t));
    memset(idle_task, 0, sizeof(task_t));
    strncpy(idle_task->name, "idle", TASK_NAME_MAX - 1);
    idle_task->id = 0;
    idle_task->state = TASK_STATE_READY;
    idle_task->priority = MIN_PRIORITY;
    idle_task->nice = NICE_MAX;
    idle_task->vmm_context = &kernel_context;
    idle_task->time_slice = 10;
    
    current_task = idle_task;
    task_list = idle_task;
    
    kprintf("[SCHED] Scheduler initialized (PID %d = idle)\n", idle_task->id);
}

/* Idle task loop */
static void idle_loop(void) {
    for (;;) {
        __asm__ volatile ("hlt");
        /* Check if there are other runnable tasks */
        sti();
        __asm__ volatile ("hlt");
        cli();
    }
}

task_t *task_create(const char *name, u64 entry, u64 flags) {
    spinlock_acquire(&sched_lock);
    
    task_t *task = kmalloc(sizeof(task_t));
    if (!task) {
        spinlock_release(&sched_lock);
        return NULL;
    }
    
    memset(task, 0, sizeof(task_t));
    task->id = next_pid++;
    strncpy(task->name, name, TASK_NAME_MAX - 1);
    task->name[TASK_NAME_MAX - 1] = 0;
    task->state = TASK_STATE_READY;
    task->entry_point = entry;
    task->priority = DEFAULT_PRIORITY;
    task->time_slice = 100;
    task->nice = 0;
    task->policy = SCHED_POLICY_FAIR;
    task->exit_code = 0;
    strncpy(task->cwd, "/", 255);
    
    /* Allocate kernel stack */
    phys_addr_t stack_phys = pmm_alloc_blocks(KERNEL_STACK_SIZE / PAGE_SIZE);
    if (!stack_phys) {
        kfree(task);
        spinlock_release(&sched_lock);
        return NULL;
    }
    
    task->kernel_stack = KERNEL_BASE + stack_phys;
    task->kernel_stack_top = task->kernel_stack + KERNEL_STACK_SIZE;
    
    /* Map kernel stack into kernel space */
    u64 stack_virt = 0xFFFFD00000000000ULL + task->id * KERNEL_STACK_SIZE;
    vmm_map_pages(&kernel_context, stack_virt, stack_phys,
                  KERNEL_STACK_SIZE / PAGE_SIZE,
                  VMM_PRESENT | VMM_WRITABLE);
    
    task->kernel_stack_top = stack_virt + KERNEL_STACK_SIZE;
    
    /* Create virtual memory context */
    task->vmm_context = vmm_create_context();
    if (!task->vmm_context) {
        pmm_free_blocks(stack_phys, KERNEL_STACK_SIZE / PAGE_SIZE);
        kfree(task);
        spinlock_release(&sched_lock);
        return NULL;
    }
    
    /* Allocate user stack */
    virt_addr_t user_stack = USER_STACK_TOP - USER_STACK_SIZE;
    vmm_alloc_pages(task->vmm_context, user_stack,
                    USER_STACK_SIZE / PAGE_SIZE,
                    VMM_PRESENT | VMM_WRITABLE | VMM_USER);
    task->user_stack = USER_STACK_TOP - 8;
    
    /* Set up initial CPU context */
    task->context.rip = entry;
    task->context.cs = 0x1B;  /* User code segment */
    task->context.rflags = 0x202;  /* IF enabled */
    task->context.rsp = task->user_stack;
    task->context.ss = 0x23;  /* User data segment */
    task->context.cr3 = task->vmm_context->pml4_phys;
    task->context.gs_base = (u64)task;
    task->context.fs_base = 0;
    
    /* Set up kernel stack pointer for syscall entry */
    /* When entering kernel, RSP0 is set in TSS */
    task->context.rbp = 0;
    
    /* Add to task list */
    task->next = task_list;
    task_list = task;
    
    /* Add to ready queue */
    task->next = ready_queue;
    ready_queue = task;
    ready_count++;
    
    spinlock_release(&sched_lock);
    
    kprintf("[SCHED] Created task %d: %s (entry=0x%016llX)\n",
            task->id, task->name, entry);
    
    return task;
}

void task_destroy(task_t *task) {
    if (!task || task == idle_task) return;
    
    spinlock_acquire(&sched_lock);
    
    /* Remove from lists */
    task_t **prev = &task_list;
    while (*prev && *prev != task) prev = &(*prev)->next;
    if (*prev) *prev = task->next;
    
    prev = &ready_queue;
    while (*prev && *prev != task) prev = &(*prev)->next;
    if (*prev) *prev = task->next;
    
    prev = &sleep_queue;
    while (*prev && *prev != task) prev = &(*prev)->next;
    if (*prev) *prev = task->next;
    
    /* Free kernel stack */
    phys_addr_t stack_phys = task->kernel_stack - KERNEL_BASE;
    pmm_free_blocks(stack_phys, KERNEL_STACK_SIZE / PAGE_SIZE);
    
    /* Free user memory */
    vmm_destroy_context(task->vmm_context);
    
    kfree(task);
    spinlock_release(&sched_lock);
}

void task_yield(void) {
    task_t *current = task_get_current();
    if (current) {
        current->state = TASK_STATE_READY;
        current->time_slice = 0;
    }
    __asm__ volatile ("int $0x20"); /* Trigger reschedule via timer interrupt */
}

void task_sleep(u64 ms) {
    task_t *current = task_get_current();
    if (current) {
        current->state = TASK_STATE_SLEEPING;
        current->sleep_until = jiffies + (ms * 1000) / 10000; /* Convert ms to ticks */
        
        /* Move to sleep queue */
        current->next = sleep_queue;
        sleep_queue = current;
        
        /* Remove from ready queue */
        task_t **prev = &ready_queue;
        while (*prev && *prev != current) prev = &(*prev)->next;
        if (*prev) *prev = current->next;
    }
    
    __asm__ volatile ("int $0x20");
}

void task_wake(task_t *task) {
    if (!task || task->state != TASK_STATE_SLEEPING) return;
    
    /* Remove from sleep queue */
    task_t **prev = &sleep_queue;
    while (*prev && *prev != task) prev = &(*prev)->next;
    if (*prev) *prev = task->next;
    
    task->state = TASK_STATE_READY;
    task->sleep_until = 0;
    task->time_slice = 100;
    
    /* Add to ready queue */
    task->next = ready_queue;
    ready_queue = task;
    ready_count++;
}

void task_exit(s64 code) {
    task_t *current = task_get_current();
    if (current && current != idle_task) {
        current->exit_code = code;
        current->state = TASK_STATE_ZOMBIE;
        
        /* Signal parent */
        if (current->parent) {
            signal_send(current->parent->id, SIGCHLD);
        }
        
        kprintf("[SCHED] Task %d (%s) exited with code %lld\n",
                current->id, current->name, code);
        
        /* Schedule another task */
        __asm__ volatile ("int $0x20");
    }
}

task_t *task_get_current(void) {
    return current_task;
}

task_t *task_get_by_pid(pid_t pid) {
    task_t *t = task_list;
    while (t) {
        if (t->id == pid) return t;
        t = t->next;
    }
    return NULL;
}

void schedule(void) {
    task_t *prev = current_task;
    task_t *next = NULL;
    task_t *candidate = ready_queue;
    
    /* Find highest priority ready task */
    u64 best_vruntime = (u64)-1;
    
    while (candidate) {
        if (candidate->state == TASK_STATE_READY) {
            u64 vruntime = candidate->total_runtime * (DEFAULT_PRIORITY - candidate->nice + 20);
            
            if (vruntime < best_vruntime) {
                best_vruntime = vruntime;
                next = candidate;
            }
        }
        candidate = candidate->next;
    }
    
    if (!next) {
        next = idle_task;
    }
    
    if (next != prev) {
        /* Context switch */
        current_task = next;
        next->state = TASK_STATE_RUNNING;
        
        /* Update idle task name */
        if (next == idle_task) {
            next->state = TASK_STATE_RUNNING;
        }
    }
}

void scheduler_tick(void) {
    jiffies++;
    
    task_t *current = task_get_current();
    if (current) {
        current->total_runtime++;
        if (current->time_slice > 0) {
            current->time_slice--;
        }
    }
    
    /* Wake up sleeping tasks whose sleep has expired */
    task_t *s = sleep_queue;
    while (s) {
        task_t *next_sleep = s->next;
        if (s->sleep_until <= jiffies) {
            task_wake(s);
        }
        s = next_sleep;
    }
    
    /* Check if current task needs to yield */
    if (current && current->time_slice == 0 && current != idle_task) {
        current->state = TASK_STATE_READY;
        current->time_slice = 100;
        
        /* Add back to ready queue */
        current->next = ready_queue;
        ready_queue = current;
    }
    
    /* Run scheduler to pick next task */
    schedule();
}

/* Context switch implementation (called in assembly) */
void switch_to_task(task_t *next) __attribute__((noreturn));

__attribute__((naked)) void switch_to_task(task_t *next) {
    __asm__ volatile (
        "cli\n"
        "pushq %%rbp\n"
        "pushq %%rbx\n"
        "pushq %%r12\n"
        "pushq %%r13\n"
        "pushq %%r14\n"
        "pushq %%r15\n"
        
        /* Save current task pointer */
        "movq %%gs:0, %%rax\n"
        "testq %%rax, %%rax\n"
        "jz 1f\n"
        
        /* Save RSP to current task's context */
        "movq %%rsp, 8(%%rax)\n"   /* rsp field */
        "movq $2f, 24(%%rax)\n"    /* rip field for resume */
        
        "1:\n"
        /* Load next task */
        "movq %%rdi, %%gs:0\n"      /* store next task in gs:0 */
        
        /* Switch address space */
        "movq 56(%%rdi), %%rax\n"   /* context.cr3 */
        "movq %%rax, %%cr3\n"
        
        /* Load next task's stack */
        "movq 8(%%rdi), %%rsp\n"    /* context.rsp */
        
        /* Mark TSS RSP0 for ring0 transitions */
        /* This would normally update the TSS */
        
        /* Jump to next task */
        "pushq 24(%%rdi)\n"         /* context.rip */
        "retq\n"
        
        "2:\n"                       /* Return point for resumed task */
        "popq %%r15\n"
        "popq %%r14\n"
        "popq %%r13\n"
        "popq %%r12\n"
        "popq %%rbx\n"
        "popq %%rbp\n"
        "sti\n"
        "retq\n"
    );
}

/* Kernel thread entry */
__attribute__((noreturn)) void kernel_thread_entry(void (*func)(void)) {
    func();
    task_exit(0);
}

/* Fork: Create a copy of the current process */
pid_t sys_fork(void) {
    task_t *parent = task_get_current();
    if (!parent) return -1;
    
    spinlock_acquire(&sched_lock);
    
    task_t *child = kmalloc(sizeof(task_t));
    if (!child) {
        spinlock_release(&sched_lock);
        return -1;
    }
    
    /* Copy parent's task struct */
    memcpy(child, parent, sizeof(task_t));
    child->id = next_pid++;
    child->parent = parent;
    child->state = TASK_STATE_READY;
    child->total_runtime = 0;
    child->exit_code = 0;
    child->next = NULL;
    
    /* Allocate new kernel stack */
    phys_addr_t stack_phys = pmm_alloc_blocks(KERNEL_STACK_SIZE / PAGE_SIZE);
    if (!stack_phys) {
        kfree(child);
        spinlock_release(&sched_lock);
        return -1;
    }
    
    child->kernel_stack = KERNEL_BASE + stack_phys;
    child->kernel_stack_top = child->kernel_stack + KERNEL_STACK_SIZE;
    
    /* Create new address space (copy-on-write) */
    child->vmm_context = vmm_create_context();
    if (!child->vmm_context) {
        pmm_free_blocks(stack_phys, KERNEL_STACK_SIZE / PAGE_SIZE);
        kfree(child);
        spinlock_release(&sched_lock);
        return -1;
    }
    
    /* Copy user memory */
    /* For simplicity, allocate new physical pages and copy contents */
    for (u64 va = 0; va < USER_STACK_TOP; va += PAGE_SIZE) {
        phys_addr_t parent_phys = vmm_virt_to_phys(parent->vmm_context, va);
        if (parent_phys) {
            phys_addr_t child_phys = pmm_alloc_block();
            if (child_phys) {
                vmm_map_page(child->vmm_context, va, child_phys,
                           VMM_PRESENT | VMM_WRITABLE | VMM_USER);
                
                void *src = (void *)(parent_phys + KERNEL_BASE);
                void *dst = (void *)(child_phys + KERNEL_BASE);
                memcpy(dst, src, PAGE_SIZE);
            }
        }
    }
    
    /* Add to task list */
    child->next = task_list;
    task_list = child;
    
    /* Add to ready queue */
    child->next = ready_queue;
    ready_queue = child;
    ready_count++;
    
    spinlock_release(&sched_lock);
    
    /* Return 0 to child, child's PID to parent */
    return 0;
}

/* Execve: Replace current process image */
pid_t sys_execve(const char *path, char *const argv[], char *const envp[]) {
    task_t *current = task_get_current();
    if (!current) return -1;
    
    /* Load ELF binary */
    s64 fd = vfs_open(path, O_RDONLY, 0);
    if (fd < 0) return -1;
    
    /* Read ELF header */
    typedef struct {
        u8  ident[16];
        u16 type;
        u16 machine;
        u32 version;
        u64 entry;
        u64 phoff;
        u64 shoff;
        u32 flags;
        u16 ehsize;
        u16 phentsize;
        u16 phnum;
        u16 shentsize;
        u16 shnum;
        u16 shstrndx;
    } elf64_hdr_t;
    
    elf64_hdr_t elf_hdr;
    vfs_read(fd, &elf_hdr, sizeof(elf_hdr));
    
    /* Verify ELF magic */
    if (memcmp(elf_hdr.ident, "\x7F""ELF", 4) != 0) {
        vfs_close(fd);
        return -1;
    }
    
    /* Clear old user memory */
    for (u64 va = 0; va < USER_STACK_TOP; va += PAGE_SIZE) {
        vmm_unmap_page(current->vmm_context, va);
    }
    
    /* Load program headers */
    typedef struct {
        u32 type;
        u32 flags;
        u64 offset;
        u64 vaddr;
        u64 paddr;
        u64 filesz;
        u64 memsz;
        u64 align;
    } elf64_phdr_t;
    
    elf64_phdr_t phdr;
    for (u16 i = 0; i < elf_hdr.phnum; i++) {
        vfs_seek(fd, elf_hdr.phoff + i * elf_hdr.phentsize, SEEK_SET);
        vfs_read(fd, &phdr, sizeof(phdr));
        
        if (phdr.type == 1) { /* PT_LOAD */
            u32 pages = (phdr.memsz + PAGE_SIZE - 1) / PAGE_SIZE;
            u32 flags = VMM_PRESENT | VMM_USER;
            if (phdr.flags & 2) flags |= VMM_WRITABLE;
            
            vmm_alloc_pages(current->vmm_context, phdr.vaddr, pages, flags);
            
            /* Copy segment data */
            if (phdr.filesz > 0) {
                vfs_seek(fd, phdr.offset, SEEK_SET);
                phys_addr_t phys = vmm_virt_to_phys(current->vmm_context, phdr.vaddr);
                if (phys) {
                    vfs_read(fd, (void *)(phys + KERNEL_BASE), phdr.filesz);
                }
            }
            
            /* Zero BSS */
            if (phdr.memsz > phdr.filesz) {
                u64 bss_start = phdr.vaddr + phdr.filesz;
                u64 bss_size = phdr.memsz - phdr.filesz;
                memset((void *)bss_start, 0, bss_size);
            }
        }
    }
    
    vfs_close(fd);
    
    /* Set up user stack with arguments */
    virt_addr_t stack_top = USER_STACK_TOP;
    u64 *stack = (u64 *)stack_top;
    
    /* Push arguments and environment (simplified) */
    current->entry_point = elf_hdr.entry;
    current->context.rip = elf_hdr.entry;
    
    return 0;
}

void sys_exit(int status) {
    task_exit(status);
}

pid_t sys_waitpid(pid_t pid, int *status, int options) {
    task_t *current = task_get_current();
    
    /* Find zombie child */
    task_t *t = task_list;
    while (t) {
        if (t->parent == current && t->state == TASK_STATE_ZOMBIE) {
            if (pid == -1 || t->id == pid) {
                if (status) *status = t->exit_code;
                pid_t child_pid = t->id;
                task_destroy(t);
                return child_pid;
            }
        }
        t = t->next;
    }
    
    return -1;
}

pid_t sys_getpid(void) {
    task_t *current = task_get_current();
    return current ? current->id : 0;
}

pid_t sys_getppid(void) {
    task_t *current = task_get_current();
    return (current && current->parent) ? current->parent->id : 0;
}

int sys_kill(pid_t pid, int sig) {
    return signal_send(pid, sig);
}

int sys_nice(int inc) {
    task_t *current = task_get_current();
    if (current) {
        s32 new_nice = current->nice + inc;
        if (new_nice < NICE_MIN) new_nice = NICE_MIN;
        if (new_nice > NICE_MAX) new_nice = NICE_MAX;
        current->nice = new_nice;
    }
    return 0;
}

void scheduler_run(void) {
    /* This never returns - it enters the scheduling loop */
    kprintf("[SCHED] Starting scheduling loop...\n");
    
    /* Switch to idle task context */
    __asm__ volatile (
        "movq %0, %%gs:0\n"
        "movq %1, %%rsp\n"
        "movq %2, %%cr3\n"
        "sti\n"
        "1:\n"
        "hlt\n"
        "jmp 1b\n"
        :
        : "r"((u64)idle_task),
          "r"(idle_task->kernel_stack_top),
          "r"(idle_task->vmm_context->pml4_phys)
        : "memory"
    );
}

u32 task_count(void) {
    return ready_count;
}
