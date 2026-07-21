/* ZaroOS - Terminal Emulator */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "sched.h"
#include "vfs.h"

#define TERM_COLS 100
#define TERM_ROWS 28
#define TERM_SCROLLBACK 1000

typedef struct {
    char buffer[TERM_SCROLLBACK][TERM_COLS + 1];
    u32 scroll_top;
    u32 cursor_row;
    u32 cursor_col;
    u32 row_count;
    char input_line[512];
    u32 input_pos;
    u32 input_len;
    
    char cwd[256];
    char prompt[64];
    
    /* Rendering */
    u32 x, y, width, height;
    color_t bg;
    color_t fg;
} terminal_t;

static terminal_t term;

/* Terminal command execution */
static void term_execute(terminal_t *term, const char *cmd) {
    /* Built-in commands */
    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
        const char *help[] = {
            "ZaroOS Terminal v1.0",
            "",
            "Built-in commands:",
            "  help          - Show this help",
            "  clear         - Clear screen",
            "  ls            - List directory",
            "  cd <dir>      - Change directory",
            "  pwd           - Print working directory",
            "  cat <file>    - Display file contents",
            "  echo <text>   - Print text",
            "  date          - Show date/time",
            "  ps            - List processes",
            "  mem           - Show memory info",
            "  uname         - System information",
            "  ping <host>   - Ping a host",
            "  mkdir <dir>   - Create directory",
            "  rm <path>     - Remove file/directory",
            "  cp <src> <dst>- Copy file",
            "  mv <src> <dst>- Move/rename file",
            "  whoami        - Show current user",
            "  users         - List users",
            "  df            - Disk free",
            "  shutdown      - Shutdown system",
            "  reboot        - Reboot system",
            NULL
        };
        for (int i = 0; help[i]; i++) {
            strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], help[i], TERM_COLS);
            term->row_count++;
        }
    }
    else if (strcmp(cmd, "clear") == 0) {
        term->row_count = 0;
        term->cursor_row = 0;
        term->cursor_col = 0;
    }
    else if (strncmp(cmd, "echo ", 5) == 0) {
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], cmd + 5, TERM_COLS);
        term->row_count++;
    }
    else if (strcmp(cmd, "pwd") == 0) {
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], term->cwd, TERM_COLS);
        term->row_count++;
    }
    else if (strncmp(cmd, "cd ", 3) == 0) {
        const char *dir = cmd + 3;
        if (strcmp(dir, "..") == 0) {
            char *last = strrchr(term->cwd, '/');
            if (last && last != term->cwd) *last = 0;
            else term->cwd[1] = 0;
        } else if (dir[0] == '/') {
            strncpy(term->cwd, dir, 255);
        } else if (strcmp(dir, ".") != 0) {
            if (term->cwd[strlen(term->cwd) - 1] != '/') strcat(term->cwd, "/");
            strncat(term->cwd, dir, 255 - strlen(term->cwd));
        }
        char normalized[256];
        vfs_normalize_path(normalized, term->cwd);
        strncpy(term->cwd, normalized, 255);
    }
    else if (strncmp(cmd, "ls", 2) == 0) {
        char path[256];
        const char *arg = cmd + 2;
        while (*arg == ' ') arg++;
        if (*arg) {
            if (arg[0] == '/') strncpy(path, arg, 255);
            else snprintf(path, 256, "%s/%s", term->cwd, arg);
        } else {
            strncpy(path, term->cwd, 255);
        }
        
        s64 fd = vfs_open(path, O_RDONLY, 0);
        if (fd >= 0) {
            dirent_t dirent;
            while (vfs_readdir(fd, &dirent) >= 0) {
                char line[TERM_COLS + 1];
                const char *type = dirent.type == FT_DIRECTORY ? "/" : "";
                snprintf(line, TERM_COLS, "  %s%s", dirent.name, type);
                strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], line, TERM_COLS);
                term->row_count++;
            }
            vfs_close(fd);
        } else {
            snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                     TERM_COLS, "ls: %s: No such directory", path);
            term->row_count++;
        }
    }
    else if (strncmp(cmd, "cat ", 4) == 0) {
        const char *fname = cmd + 4;
        while (*fname == ' ') fname++;
        
        char path[256];
        if (fname[0] == '/') strncpy(path, fname, 255);
        else snprintf(path, 256, "%s/%s", term->cwd, fname);
        
        s64 fd = vfs_open(path, O_RDONLY, 0);
        if (fd >= 0) {
            char buf[TERM_COLS + 1];
            s64 n;
            while ((n = vfs_read(fd, buf, TERM_COLS)) > 0) {
                buf[n] = 0;
                strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], buf, TERM_COLS);
                term->row_count++;
            }
            vfs_close(fd);
        } else {
            snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                     TERM_COLS, "cat: %s: No such file", fname);
            term->row_count++;
        }
    }
    else if (strcmp(cmd, "ps") == 0) {
        char line[TERM_COLS + 1];
        snprintf(line, TERM_COLS, "  PID  STATE    NAME");
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], line, TERM_COLS);
        term->row_count++;
        
        snprintf(line, TERM_COLS, "  %d    running  %s", sys_getpid(),
                 task_get_current() ? task_get_current()->name : "kernel");
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], line, TERM_COLS);
        term->row_count++;
    }
    else if (strcmp(cmd, "mem") == 0) {
        char line[TERM_COLS + 1];
        u64 total, used, free;
        heap_stats(&total, &used, &free);
        snprintf(line, TERM_COLS, "  Heap: %llu MB total, %llu MB used, %llu MB free",
                 total / (1024*1024), used / (1024*1024), free / (1024*1024));
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], line, TERM_COLS);
        term->row_count++;
        
        snprintf(line, TERM_COLS, "  Physical: %llu MB free",
                 pmm_get_free_memory() / (1024*1024));
        strncpy(term->buffer[term->row_count % TERM_SCROLLBACK], line, TERM_COLS);
        term->row_count++;
    }
    else if (strcmp(cmd, "uname") == 0) {
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "ZaroOS 1.0.0 x86_64");
        term->row_count++;
    }
    else if (strcmp(cmd, "date") == 0) {
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "Tue Jul 21 22:38:00 +01 2026");
        term->row_count++;
    }
    else if (strcmp(cmd, "whoami") == 0) {
        task_t *current = task_get_current();
        user_t *user = user_get_by_uid(current ? current->uid : 0);
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "%s", user ? user->username : "root");
        term->row_count++;
    }
    else if (strcmp(cmd, "df") == 0) {
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "  /       ZaroOS-vfs    ???? MB used  ???? MB avail");
        term->row_count++;
    }
    else if (strncmp(cmd, "mkdir ", 6) == 0) {
        const char *dname = cmd + 6;
        while (*dname == ' ') dname++;
        vfs_mkdir(dname, 0755);
    }
    else if (strncmp(cmd, "rm ", 3) == 0) {
        const char *pname = cmd + 3;
        while (*pname == ' ') pname++;
        vfs_unlink(pname);
    }
    else if (strcmp(cmd, "shutdown") == 0 || strcmp(cmd, "reboot") == 0) {
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "System is shutting down...");
        term->row_count++;
        /* Would trigger ACPI shutdown */
    }
    else if (cmd[0] != 0) {
        snprintf(term->buffer[term->row_count % TERM_SCROLLBACK],
                 TERM_COLS, "zsh: command not found: %s", cmd);
        term->row_count++;
    }
}

/* Terminal keyboard handler */
static void term_key_handler(key_event_t *event) {
    if (event->flags != 0) return; /* Ignore key releases */
    
    if (event->ascii == '\n') { /* Enter */
        term.input_line[term.input_len] = 0;
        
        /* Echo the input line */
        snprintf(term.buffer[term.row_count % TERM_SCROLLBACK], TERM_COLS,
                 "%s %s", term.prompt, term.input_line);
        term.row_count++;
        
        /* Execute */
        term_execute(&term, term.input_line);
        
        /* Reset input */
        term.input_len = 0;
        term.input_pos = 0;
        memset(term.input_line, 0, sizeof(term.input_line));
        
        /* Update prompt */
        term.cwd[255] = 0;
        if (strlen(term.cwd) > 40) {
            snprintf(term.prompt, 64, "...%s$ ", term.cwd + strlen(term.cwd) - 37);
        } else {
            snprintf(term.prompt, 64, "%s$ ", term.cwd);
        }
    }
    else if (event->scancode == KEY_BACKSPACE) {
        if (term.input_pos > 0) {
            memmove(term.input_line + term.input_pos - 1,
                    term.input_line + term.input_pos,
                    term.input_len - term.input_pos + 1);
            term.input_pos--;
            term.input_len--;
        }
    }
    else if (event->scancode == KEY_LEFT) {
        if (term.input_pos > 0) term.input_pos--;
    }
    else if (event->scancode == KEY_RIGHT) {
        if (term.input_pos < term.input_len) term.input_pos++;
    }
    else if (event->scancode == KEY_HOME) {
        term.input_pos = 0;
    }
    else if (event->scancode == KEY_END) {
        term.input_pos = term.input_len;
    }
    else if (event->scancode == KEY_UP) {
        /* History (simplified) */
    }
    else if (event->scancode == KEY_TAB) {
        /* Tab completion (simplified) */
    }
    else if (event->ascii >= 32 && event->ascii < 127) {
        if (term.input_len < 510) {
            memmove(term.input_line + term.input_pos + 1,
                    term.input_line + term.input_pos,
                    term.input_len - term.input_pos + 1);
            term.input_line[term.input_pos] = event->ascii;
            term.input_pos++;
            term.input_len++;
        }
    }
}

/* Draw terminal */
void terminal_draw(terminal_t *term, u32 offset_x, u32 offset_y) {
    /* Background */
    gfx_fill_rect(offset_x, offset_y, term->width, term->height, term->bg);
    
    /* Calculate visible rows */
    u32 visible_rows = (term->height - 4) / FONT_HEIGHT;
    u32 start_row = term->row_count > visible_rows ? term->row_count - visible_rows : 0;
    
    /* Draw scrollback */
    u32 y = offset_y + 2;
    for (u32 i = 0; i < visible_rows && (start_row + i) < term->row_count; i++) {
        char row_text[TERM_COLS + 1];
        strncpy(row_text, term->buffer[(start_row + i) % TERM_SCROLLBACK], TERM_COLS);
        row_text[TERM_COLS] = 0;
        
        gfx_set_font_color(term->fg, term->bg);
        gfx_put_string(offset_x + 4, y, row_text);
        y += FONT_HEIGHT;
    }
    
    /* Draw input line */
    gfx_set_font_color(term->fg, term->bg);
    char input_display[512];
    snprintf(input_display, sizeof(input_display), "%s %s_", term->prompt, term->input_line);
    gfx_put_string(offset_x + 4, y, input_display);
}

/* Terminal main */
void terminal_main(void) {
    memset(&term, 0, sizeof(term));
    term.width = 800;
    term.height = 470;
    term.bg = RGB(15, 15, 20);
    term.fg = RGB(0, 255, 0);
    strncpy(term.cwd, "/home/root", 255);
    snprintf(term.prompt, 64, "%s$ ", term.cwd);
    
    keyboard_register_callback(term_key_handler);
    
    /* Welcome message */
    strncpy(term.buffer[0], "ZaroOS Terminal v1.0", TERM_COLS);
    strncpy(term.buffer[1], "Type 'help' for available commands.", TERM_COLS);
    strncpy(term.buffer[2], "", TERM_COLS);
    term.row_count = 3;
    
    while (1) {
        terminal_draw(&term, 0, 0);
        task_sleep(30);
    }
}
