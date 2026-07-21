/* ZaroOS - Inter-Process Communication */
#ifndef ZAROOS_IPC_H
#define ZAROOS_IPC_H

#include "types.h"
#include "sched.h"

/* ============================================================
 * Pipes
 * ============================================================ */
#define PIPE_BUF_SIZE 4096

typedef struct {
    u8 buffer[PIPE_BUF_SIZE];
    u64 read_pos;
    u64 write_pos;
    u64 count;
    bool writer_closed;
    bool reader_closed;
    spinlock_t lock;
    task_t *readers;
    task_t *writers;
} pipe_t;

s32 pipe_create(pipe_t **read_end, pipe_t **write_end);
s64 pipe_read(pipe_t *pipe, void *buf, u64 size);
s64 pipe_write(pipe_t *pipe, const void *buf, u64 size);
void pipe_close(pipe_t *pipe);

/* ============================================================
 * Shared Memory
 * ============================================================ */
typedef struct {
    u32 id;
    virt_addr_t addr;
    u64 size;
    u32 refcount;
    uid_t owner;
    mode_t mode;
    char name[64];
    spinlock_t lock;
} shm_region_t;

s32 shm_create(const char *name, u64 size, mode_t mode);
s32 shm_open(const char *name);
void shm_close(s32 id);
void *shm_attach(s32 id);
void shm_detach(void *addr);
void shm_delete(s32 id);

/* ============================================================
 * Message Queues
 * ============================================================ */
#define MSG_MAX_SIZE    1024
#define MSG_QUEUE_MAX   32

typedef struct {
    char data[MSG_MAX_SIZE];
    u32 size;
    u32 priority;
} message_t;

typedef struct {
    u32 id;
    message_t *messages;
    u32 max_msgs;
    u32 count;
    u32 head;
    u32 tail;
    spinlock_t lock;
    char name[64];
} mq_t;

s32  mq_create(const char *name, u32 max_msgs);
s64  mq_send(s32 mqid, const void *msg, u32 size, u32 priority);
s64  mq_receive(s32 mqid, void *msg, u32 max_size, u32 *priority);
void mq_close(s32 mqid);
void mq_delete(s32 mqid);

/* ============================================================
 * Semaphores
 * ============================================================ */
typedef struct {
    u32 id;
    s32 value;
    u32 waiting;
    spinlock_t lock;
    char name[64];
} sem_t;

s32  sem_create(const char *name, s32 initial_value);
s32  sem_wait(s32 semid);
s32  sem_trywait(s32 semid);
s32  sem_post(s32 semid);
void sem_delete(s32 semid);

/* ============================================================
 * Signals
 * ============================================================ */
#define SIGKILL  9
#define SIGTERM  15
#define SIGINT   2
#define SIGQUIT  3
#define SIGSTOP  17
#define SIGCONT  18
#define SIGCHLD  20
#define SIGUSR1  10
#define SIGUSR2  12
#define SIGALRM  14
#define SIGPIPE  13
#define SIGSEGV  11

s32 signal_register(s32 signum, void (*handler)(int));
s32 signal_send(pid_t pid, s32 signum);
s32 signal_block(s32 signum);
s32 signal_unblock(s32 signum);
void signal_default_handler(s32 signum);

#endif
