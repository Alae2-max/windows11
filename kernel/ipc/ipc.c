/* ZaroOS - Inter-Process Communication (Pipes, Shared Memory, Messages, Semaphores) */
#include "types.h"
#include "ipc.h"
#include "mm.h"

/* ============================================================
 * Pipe Implementation
 * ============================================================ */
static pipe_t *pipe_list = NULL;
static spinlock_t pipe_lock;

s32 pipe_create(pipe_t **read_end, pipe_t **write_end) {
    pipe_t *pipe = kmalloc(sizeof(pipe_t));
    if (!pipe) return -1;
    
    memset(pipe, 0, sizeof(pipe_t));
    spinlock_init(&pipe->lock);
    
    *read_end = pipe;
    *write_end = pipe;
    
    spinlock_acquire(&pipe_lock);
    pipe->next = pipe_list;
    pipe_list = pipe;
    spinlock_release(&pipe_lock);
    
    return 0;
}

s64 pipe_read(pipe_t *pipe, void *buf, u64 size) {
    if (!pipe) return -1;
    
    spinlock_acquire(&pipe->lock);
    
    while (pipe->count == 0 && !pipe->writer_closed) {
        spinlock_release(&pipe->lock);
        task_yield();
        spinlock_acquire(&pipe->lock);
    }
    
    if (pipe->count == 0 && pipe->writer_closed) {
        spinlock_release(&pipe->lock);
        return 0;
    }
    
    u64 to_read = MIN(size, pipe->count);
    u64 first_chunk = MIN(to_read, PIPE_BUF_SIZE - pipe->read_pos % PIPE_BUF_SIZE);
    
    memcpy(buf, pipe->buffer + (pipe->read_pos % PIPE_BUF_SIZE), first_chunk);
    if (to_read > first_chunk) {
        memcpy((u8 *)buf + first_chunk, pipe->buffer,
               to_read - first_chunk);
    }
    
    pipe->read_pos += to_read;
    pipe->count -= to_read;
    
    spinlock_release(&pipe->lock);
    return to_read;
}

s64 pipe_write(pipe_t *pipe, const void *buf, u64 size) {
    if (!pipe || pipe->reader_closed) return -1;
    
    spinlock_acquire(&pipe->lock);
    
    u64 space = PIPE_BUF_SIZE - pipe->count;
    u64 to_write = MIN(size, space);
    
    if (to_write == 0) {
        spinlock_release(&pipe->lock);
        return 0;
    }
    
    u64 first_chunk = MIN(to_write, PIPE_BUF_SIZE - pipe->write_pos % PIPE_BUF_SIZE);
    memcpy(pipe->buffer + (pipe->write_pos % PIPE_BUF_SIZE), buf, first_chunk);
    if (to_write > first_chunk) {
        memcpy(pipe->buffer, (const u8 *)buf + first_chunk,
               to_write - first_chunk);
    }
    
    pipe->write_pos += to_write;
    pipe->count += to_write;
    
    spinlock_release(&pipe->lock);
    return to_write;
}

void pipe_close(pipe_t *pipe) {
    if (!pipe) return;
    pipe->writer_closed = true;
    pipe->reader_closed = true;
}

/* ============================================================
 * Shared Memory
 * ============================================================ */
#define SHM_MAX 32
static shm_region_t shm_regions[SHM_MAX];
static u32 shm_count = 0;
static spinlock_t shm_lock;

s32 shm_create(const char *name, u64 size, mode_t mode) {
    if (shm_count >= SHM_MAX) return -1;
    
    shm_region_t *shm = &shm_regions[shm_count];
    shm->id = shm_count + 1;
    strncpy(shm->name, name, 63);
    shm->name[63] = 0;
    shm->size = ALIGN_UP(size, PAGE_SIZE);
    shm->refcount = 1;
    task_t *current = task_get_current();
    shm->owner = current ? current->uid : 0;
    shm->mode = mode;
    spinlock_init(&shm->lock);
    
    /* Allocate physical memory */
    u32 pages = shm->size / PAGE_SIZE;
    shm->addr = 0x700000000000ULL + shm->id * 0x100000000ULL; /* Shared memory region */
    
    vmm_alloc_pages(NULL, shm->addr, pages, VMM_PRESENT | VMM_WRITABLE);
    
    shm_count++;
    return shm->id;
}

s32 shm_open(const char *name) {
    for (u32 i = 0; i < shm_count; i++) {
        if (strcmp(shm_regions[i].name, name) == 0) {
            shm_regions[i].refcount++;
            return shm_regions[i].id;
        }
    }
    return -1;
}

void shm_close(s32 id) {
    for (u32 i = 0; i < shm_count; i++) {
        if (shm_regions[i].id == id) {
            shm_regions[i].refcount--;
            return;
        }
    }
}

void *shm_attach(s32 id) {
    for (u32 i = 0; i < shm_count; i++) {
        if (shm_regions[i].id == id) {
            return (void *)shm_regions[i].addr;
        }
    }
    return NULL;
}

void shm_detach(void *addr) {
    /* No-op in kernel space */
}

void shm_delete(s32 id) {
    spinlock_acquire(&shm_lock);
    for (u32 i = 0; i < shm_count; i++) {
        if (shm_regions[i].id == id) {
            u32 pages = shm_regions[i].size / PAGE_SIZE;
            vmm_free_pages(NULL, shm_regions[i].addr, pages);
            
            memmove(&shm_regions[i], &shm_regions[i + 1],
                    (shm_count - i - 1) * sizeof(shm_region_t));
            shm_count--;
            break;
        }
    }
    spinlock_release(&shm_lock);
}

/* ============================================================
 * Message Queues
 * ============================================================ */
#define MQ_MAX 16
static mq_t msg_queues[MQ_MAX];
static u32 mq_count = 0;
static spinlock_t mq_lock;

s32 mq_create(const char *name, u32 max_msgs) {
    if (mq_count >= MQ_MAX) return -1;
    
    mq_t *mq = &msg_queues[mq_count];
    mq->id = mq_count + 1;
    strncpy(mq->name, name, 63);
    mq->name[63] = 0;
    mq->max_msgs = max_msgs;
    mq->messages = kmalloc(max_msgs * sizeof(message_t));
    mq->count = 0;
    mq->head = 0;
    mq->tail = 0;
    spinlock_init(&mq->lock);
    
    mq_count++;
    return mq->id;
}

s64 mq_send(s32 mqid, const void *msg, u32 size, u32 priority) {
    for (u32 i = 0; i < mq_count; i++) {
        if (msg_queues[i].id == mqid) {
            mq_t *mq = &msg_queues[i];
            spinlock_acquire(&mq->lock);
            
            if (mq->count >= mq->max_msgs) {
                spinlock_release(&mq->lock);
                return -1;
            }
            
            message_t *m = &mq->messages[mq->tail];
            u32 copy_size = MIN(size, MSG_MAX_SIZE);
            memcpy(m->data, msg, copy_size);
            m->size = copy_size;
            m->priority = priority;
            
            mq->tail = (mq->tail + 1) % mq->max_msgs;
            mq->count++;
            
            spinlock_release(&mq->lock);
            return copy_size;
        }
    }
    return -1;
}

s64 mq_receive(s32 mqid, void *msg, u32 max_size, u32 *priority) {
    for (u32 i = 0; i < mq_count; i++) {
        if (msg_queues[i].id == mqid) {
            mq_t *mq = &msg_queues[i];
            spinlock_acquire(&mq->lock);
            
            if (mq->count == 0) {
                spinlock_release(&mq->lock);
                return -1;
            }
            
            message_t *m = &mq->messages[mq->head];
            u32 copy_size = MIN(m->size, max_size);
            memcpy(msg, m->data, copy_size);
            if (priority) *priority = m->priority;
            
            mq->head = (mq->head + 1) % mq->max_msgs;
            mq->count--;
            
            spinlock_release(&mq->lock);
            return copy_size;
        }
    }
    return -1;
}

void mq_close(s32 mqid) { /* No-op */ }
void mq_delete(s32 mqid) {
    for (u32 i = 0; i < mq_count; i++) {
        if (msg_queues[i].id == mqid) {
            kfree(msg_queues[i].messages);
            memmove(&msg_queues[i], &msg_queues[i + 1],
                    (mq_count - i - 1) * sizeof(mq_t));
            mq_count--;
            break;
        }
    }
}

/* ============================================================
 * Semaphores
 * ============================================================ */
#define SEM_MAX 32
static sem_t semaphores[SEM_MAX];
static u32 sem_count = 0;
static spinlock_t sem_lock;

s32 sem_create(const char *name, s32 initial_value) {
    if (sem_count >= SEM_MAX) return -1;
    
    sem_t *sem = &semaphores[sem_count];
    sem->id = sem_count + 1;
    strncpy(sem->name, name, 63);
    sem->name[63] = 0;
    sem->value = initial_value;
    sem->waiting = 0;
    spinlock_init(&sem->lock);
    
    sem_count++;
    return sem->id;
}

s32 sem_wait(s32 semid) {
    for (u32 i = 0; i < sem_count; i++) {
        if (semaphores[i].id == semid) {
            sem_t *sem = &semaphores[i];
            spinlock_acquire(&sem->lock);
            
            while (sem->value <= 0) {
                sem->waiting++;
                spinlock_release(&sem->lock);
                task_yield();
                spinlock_acquire(&sem->lock);
                sem->waiting--;
            }
            
            sem->value--;
            spinlock_release(&sem->lock);
            return 0;
        }
    }
    return -1;
}

s32 sem_trywait(s32 semid) {
    for (u32 i = 0; i < sem_count; i++) {
        if (semaphores[i].id == semid) {
            sem_t *sem = &semaphores[i];
            spinlock_acquire(&sem->lock);
            if (sem->value > 0) {
                sem->value--;
                spinlock_release(&sem->lock);
                return 0;
            }
            spinlock_release(&sem->lock);
            return -1;
        }
    }
    return -1;
}

s32 sem_post(s32 semid) {
    for (u32 i = 0; i < sem_count; i++) {
        if (semaphores[i].id == semid) {
            semaphores[i].value++;
            return 0;
        }
    }
    return -1;
}

void sem_delete(s32 semid) {
    for (u32 i = 0; i < sem_count; i++) {
        if (semaphores[i].id == semid) {
            memmove(&semaphores[i], &semaphores[i + 1],
                    (sem_count - i - 1) * sizeof(sem_t));
            sem_count--;
            break;
        }
    }
}

/* ============================================================
 * Signal Handling
 * ============================================================ */
static void (*signal_handlers[32])(int);

s32 signal_register(s32 signum, void (*handler)(int)) {
    if (signum < 0 || signum >= 32) return -1;
    signal_handlers[signum] = handler;
    return 0;
}

s32 signal_send(pid_t pid, s32 signum) {
    task_t *task = task_get_by_pid(pid);
    if (!task) return -1;
    
    if (task->blocked_signals & (1ULL << signum)) {
        task->pending_signals |= (1ULL << signum);
        return 0;
    }
    
    /* Handle special signals */
    switch (signum) {
    case SIGKILL:
    case SIGTERM:
        task->state = TASK_STATE_ZOMBIE;
        task->exit_code = signum;
        break;
    case SIGSTOP:
        task->state = TASK_STATE_BLOCKED;
        break;
    case SIGCONT:
        if (task->state == TASK_STATE_BLOCKED) {
            task->state = TASK_STATE_READY;
        }
        break;
    default:
        if (signal_handlers[signum]) {
            signal_handlers[signum](signum);
        } else {
            signal_default_handler(signum);
        }
        break;
    }
    
    return 0;
}

s32 signal_block(s32 signum) {
    task_t *current = task_get_current();
    if (current && signum >= 0 && signum < 32) {
        current->blocked_signals |= (1ULL << signum);
    }
    return 0;
}

s32 signal_unblock(s32 signum) {
    task_t *current = task_get_current();
    if (current && signum >= 0 && signum < 32) {
        current->blocked_signals &= ~(1ULL << signum);
        
        /* Process pending signals */
        if (current->pending_signals & (1ULL << signum)) {
            current->pending_signals &= ~(1ULL << signum);
            signal_send(current->id, signum);
        }
    }
    return 0;
}

void signal_default_handler(s32 signum) {
    task_t *current = task_get_current();
    switch (signum) {
    case SIGINT:
    case SIGQUIT:
    case SIGTERM:
        if (current) task_exit(128 + signum);
        break;
    case SIGCHLD:
    case SIGUSR1:
    case SIGUSR2:
        /* Ignored by default */
        break;
    default:
        if (current) task_exit(128 + signum);
        break;
    }
}
