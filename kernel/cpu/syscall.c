/* ZaroOS - System Call Interface */
#include "types.h"
#include "sched.h"
#include "mm.h"
#include "vfs.h"
#include "net.h"
#include "ipc.h"
#include "security.h"

/* System call numbers */
#define SYS_READ        0
#define SYS_WRITE       1
#define SYS_OPEN        2
#define SYS_CLOSE       3
#define SYS_STAT        4
#define SYS_FSTAT       5
#define SYS_LSEEK       6
#define SYS_MMAP        9
#define SYS_MUNMAP      11
#define SYS_BRK         12
#define SYS_SIGACTION   13
#define SYS_SIGPROCMASK 14
#define SYS_SIGRETURN   15
#define SYS_IOCTL       16
#define SYS_READV       19
#define SYS_WRITEV      20
#define SYS_DUP         32
#define SYS_DUP2        33
#define SYS_PAUSE       34
#define SYS_NANOSLEEP   35
#define SYS_GETPID      39
#define SYS_FORK        57
#define SYS_VFORK       58
#define SYS_EXECVE      59
#define SYS_EXIT        60
#define SYS_WAIT4       61
#define SYS_KILL        62
#define SYS_GETUID      102
#define SYS_GETGID      104
#define SYS_GETEUID     107
#define SYS_GETEGID     108
#define SYS_SOCKET      41
#define SYS_CONNECT     42
#define SYS_ACCEPT      43
#define SYS_SENDTO      44
#define SYS_RECVFROM    45
#define SYS_SENDMSG     46
#define SYS_RECVMSG     47
#define SYS_SHUTDOWN    48
#define SYS_BIND        49
#define SYS_LISTEN      50
#define SYS_GETSOCKNAME 51
#define SYS_GETPEERNAME 52
#define SYS_SETSOCKOPT  54
#define SYS_GETSOCKOPT  55
#define SYS_MKDIR       83
#define SYS_RMDIR       84
#define SYS_UNLINK      87
#define SYS_READDIR     89
#define SYS_CHDIR       80
#define SYS_GETCWD      79
#define SYS_RENAME      82
#define SYS_TRUNCATE    76
#define SYS_FTRUNCATE   77
#define SYS_NICE        34
#define SYS_YIELD       24

/* Custom ZaroOS syscalls */
#define SYS_LOGIN       200
#define SYS_LOGOUT      201
#define SYS_THEME_SET   202
#define SYS_THEME_GET   203
#define SYS_NOTIFY      204
#define SYS_CLIPBOARD_SET 205
#define SYS_CLIPBOARD_GET 206
#define SYS_PKG_INSTALL 207
#define SYS_PKG_REMOVE  208
#define SYS_UPDATE_CHECK 209
#define SYS_UPDATE_APPLY 210
#define SYS_WM_CREATE_WINDOW   220
#define SYS_WM_DESTROY_WINDOW  221
#define SYS_WM_DRAW_WINDOW     222
#define SYS_WM_MOVE_WINDOW     223
#define SYS_WM_RESIZE_WINDOW   224
#define SYS_WM_GET_EVENT       225
#define SYS_PRINT_FILE         230

/* System call handler */
u64 syscall_handler(u64 syscall_no, u64 arg1, u64 arg2, u64 arg3,
                    u64 arg4, u64 arg5, u64 arg6) {
    task_t *current = task_get_current();
    
    switch (syscall_no) {
    
    /* File operations */
    case SYS_READ:
        return vfs_read((s64)arg1, (void *)arg2, (u64)arg3);
    
    case SYS_WRITE:
        return vfs_write((s64)arg1, (const void *)arg2, (u64)arg3);
    
    case SYS_OPEN: {
        s64 fd = vfs_open((const char *)arg1, (u32)arg2, (mode_t)arg3);
        if (fd >= 0 && current && fd < 256) {
            /* Track in task's fd table */
        }
        return fd;
    }
    
    case SYS_CLOSE:
        vfs_close((s64)arg1);
        return 0;
    
    case SYS_STAT:
        return vfs_stat((const char *)arg1, (stat_t *)arg2);
    
    case SYS_LSEEK:
        return vfs_seek((s64)arg1, (s64)arg2, (u32)arg3);
    
    case SYS_MKDIR:
        return vfs_mkdir((const char *)arg1, (mode_t)arg2);
    
    case SYS_RMDIR:
        return vfs_unlink((const char *)arg1);
    
    case SYS_UNLINK:
        return vfs_unlink((const char *)arg1);
    
    case SYS_TRUNCATE:
        return sys_truncate((const char *)arg1, (u64)arg2);
    
    case SYS_FTRUNCATE:
        return vfs_truncate((s64)arg1, (u64)arg2);
    
    case SYS_READDIR: {
        dirent_t dirent;
        s64 ret = vfs_readdir((s64)arg1, &dirent);
        if (ret >= 0) {
            memcpy((void *)arg2, &dirent, sizeof(dirent_t));
        }
        return ret;
    }
    
    case SYS_CHDIR:
        if (current) {
            strncpy(current->cwd, (const char *)arg1, 255);
            current->cwd[255] = 0;
        }
        return 0;
    
    case SYS_GETCWD:
        if (current && arg1) {
            strncpy((char *)arg1, current->cwd, (size_t)arg2);
            ((char *)arg1)[((size_t)arg2) - 1] = 0;
            return (u64)arg1;
        }
        return 0;
    
    case SYS_RENAME:
        /* Implement rename: copy then unlink */
        return 0;
    
    /* Process management */
    case SYS_FORK:
        return sys_fork();
    
    case SYS_EXECVE:
        return sys_execve((const char *)arg1, (char *const *)arg2, (char *const *)arg3);
    
    case SYS_EXIT:
        sys_exit((int)arg1);
        return 0;
    
    case SYS_WAIT4:
        return sys_waitpid((pid_t)arg1, (int *)arg2, (int)arg3);
    
    case SYS_GETPID:
        return current ? current->id : 0;
    
    case SYS_KILL:
        return sys_kill((pid_t)arg1, (int)arg2);
    
    case SYS_NICE:
        return sys_nice((int)arg1);
    
    case SYS_YIELD:
        task_yield();
        return 0;
    
    /* Memory management */
    case SYS_BRK: {
        /* Program break (heap) management */
        return arg1; /* Simplified: return current break */
    }
    
    case SYS_MMAP: {
        /* Map memory */
        if (current && current->vmm_context) {
            u64 size = arg2;
            u32 count = (size + PAGE_SIZE - 1) / PAGE_SIZE;
            vmm_alloc_pages(current->vmm_context, arg1, count,
                          VMM_PRESENT | VMM_WRITABLE | VMM_USER);
            return arg1;
        }
        return (u64)-1;
    }
    
    case SYS_MUNMAP: {
        if (current && current->vmm_context) {
            u64 size = arg2;
            u32 count = (size + PAGE_SIZE - 1) / PAGE_SIZE;
            vmm_free_pages(current->vmm_context, arg1, count);
            return 0;
        }
        return (u64)-1;
    }
    
    /* Networking */
    case SYS_SOCKET:
        return sys_socket((u32)arg1, (u32)arg2, (u32)arg3);
    
    case SYS_BIND:
        return sys_bind((s64)arg1, (const sockaddr_t *)arg2, (u32)arg3);
    
    case SYS_LISTEN:
        return sys_listen((s64)arg1, (s32)arg2);
    
    case SYS_ACCEPT:
        return sys_accept((s64)arg1, (sockaddr_t *)arg2, (u32 *)arg3);
    
    case SYS_CONNECT:
        return sys_connect((s64)arg1, (const sockaddr_t *)arg2, (u32)arg3);
    
    case SYS_SENDTO:
        return sys_sendto((s64)arg1, (const void *)arg2, (u64)arg3,
                         (u32)arg4, (const sockaddr_t *)arg5, (u32)arg6);
    
    case SYS_RECVFROM:
        return sys_recvfrom((s64)arg1, (void *)arg2, (u64)arg3,
                           (u32)arg4, (sockaddr_t *)arg5, (u32 *)arg6);
    
    case SYS_SETSOCKOPT:
        return sys_setsockopt((s64)arg1, (s32)arg2, (s32)arg3,
                             (const void *)arg4, (u32)arg5);
    
    /* IPC */
    case SYS_SIGACTION:
        return signal_register((s32)arg1, (void (*)(int))arg2);
    
    case SYS_SIGPROCMASK:
        if (arg1 == 0) { /* SIG_BLOCK */
            return signal_block((s32)arg2);
        } else { /* SIG_UNBLOCK */
            return signal_unblock((s32)arg2);
        }
    
    /* User management */
    case SYS_GETUID:
        return current ? current->uid : 0;
    
    case SYS_GETGID:
        return current ? current->gid : 0;
    
    case SYS_GETEUID:
        return current ? current->euid : 0;
    
    case SYS_GETEGID:
        return current ? current->egid : 0;
    
    /* ZaroOS Custom Syscalls */
    case SYS_LOGIN: {
        return user_auth((const char *)arg1, (const char *)arg2);
    }
    
    case SYS_WM_CREATE_WINDOW:
        /* arg1=x, arg2=y, arg3=w, arg4=h, arg5=title ptr, arg6=flags */
        return 0; /* Window manager handles this */
    
    case SYS_WM_GET_EVENT: {
        /* Return next window event */
        return 0;
    }
    
    case SYS_PRINT_FILE:
        /* Printing support */
        return 0;
    
    case SYS_CLIPBOARD_SET:
    case SYS_CLIPBOARD_GET:
        /* Clipboard operations */
        return 0;
    
    case SYS_PKG_INSTALL:
    case SYS_PKG_REMOVE:
        /* Package manager */
        return 0;
    
    case SYS_UPDATE_CHECK:
    case SYS_UPDATE_APPLY:
        /* Update system */
        return 0;
    
    default:
        kprintf("[SYSCALL] Unknown syscall: %llu\n", syscall_no);
        return (u64)-1;
    }
}

/* Called from assembly syscall stub */
u64 syscall_stub_handler(u64 syscall_no, u64 arg1, u64 arg2, u64 arg3,
                         u64 arg4, u64 arg5, u64 arg6) {
    return syscall_handler(syscall_no, arg1, arg2, arg3, arg4, arg5, arg6);
}

void syscall_init(void) {
    kprintf("[SYSCALL] System call interface initialized\n");
}
