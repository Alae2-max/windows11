/* ZaroOS - Task Management */
#include "types.h"
#include "sched.h"

/* Task initial TLS area */
static u64 task_tls[16] __attribute__((aligned(64)));

/* Currently this is a placeholder for task-specific operations.
   Most task operations are in scheduler.c */

void task_set_tls(task_t *task, u64 base) {
    if (task) {
        task->context.fs_base = base;
    }
}

u64 task_get_tls(task_t *task) {
    return task ? task->context.fs_base : 0;
}
