/* ZaroOS - Process Scheduler & Task Management */
#ifndef ZAROOS_SCHED_H
#define ZAROOS_SCHED_H

#include "types.h"
#include "mm.h"

#define MAX_TASKS          256
#define TASK_NAME_MAX      32
#define KERNEL_STACK_SIZE  16384  /* 16KB kernel stack */
#define MAX_PRIORITY       140
#define MIN_PRIORITY       0
#define DEFAULT_PRIORITY   100
#define NICE_MIN           -20
#define NICE_MAX           19

typedef enum {
    TASK_STATE_RUNNING = 0,
    TASK_STATE_READY,
    TASK_STATE_BLOCKED,
    TASK_STATE_SLEEPING,
    TASK_STATE_ZOMBIE,
    TASK_STATE_DEAD
} task_state_t;

typedef struct __attribute__((aligned(16))) {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    u64 rip, cs, rflags, rsp, ss;
    u64 fs_base, gs_base;
    u64 cr3;
} cpu_context_t;

typedef enum {
    SCHED_POLICY_ROUND_ROBIN = 0,
    SCHED_POLICY_PRIORITY,
    SCHED_POLICY_FAIR
} sched_policy_t;

struct task_struct {
    u32 id;
    char name[TASK_NAME_MAX];
    task_state_t state;
    cpu_context_t context;
    u64 kernel_stack;
    u64 kernel_stack_top;
    u64 user_stack;
    u64 entry_point;
    u64 priority;
    u64 time_slice;
    u64 total_runtime;
    u64 sleep_until;
    s32 nice;
    sched_policy_t policy;
    vmm_context_t *vmm_context;
    struct task_struct *parent;
    struct task_struct *next;
    u64 exit_code;
    
    /* File descriptors */
    void *fd_table[256];
    u32 fd_count;
    
    /* Signal handling */
    u64 pending_signals;
    void (*signal_handlers[32])(int);
    u64 blocked_signals;
    
    /* User IDs */
    uid_t uid, euid, suid;
    gid_t gid, egid, sgid;
    
    /* Working directory */
    char cwd[256];
};

typedef struct task_struct task_t;

void scheduler_init(void);
task_t *task_create(const char *name, u64 entry, u64 flags);
void task_destroy(task_t *task);
void task_yield(void);
void task_sleep(u64 ms);
void task_wake(task_t *task);
void task_exit(s64 code);
task_t *task_get_current(void);
task_t *task_get_by_pid(pid_t pid);
void schedule(void);
void scheduler_tick(void);
void scheduler_run(void);
u32 task_count(void);

/* Syscalls for process management */
pid_t sys_fork(void);
pid_t sys_execve(const char *path, char *const argv[], char *const envp[]);
void  sys_exit(int status);
pid_t sys_waitpid(pid_t pid, int *status, int options);
pid_t sys_getpid(void);
pid_t sys_getppid(void);
int   sys_kill(pid_t pid, int sig);
int   sys_nice(int inc);

#endif
