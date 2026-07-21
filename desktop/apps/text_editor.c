/* ZaroOS - Text Editor */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "vfs.h"
#include "sched.h"

typedef struct {
    char *lines[10000];
    u32 line_count;
    u32 cursor_row;
    u32 cursor_col;
    u32 scroll_row;
    u32 scroll_col;
    char filepath[256];
    bool modified;
    u32 x, y, width, height;
} text_editor_t;

static text_editor_t editor;

static void editor_insert_char(text_editor_t *ed, char c) {
    char *line = ed->lines[ed->cursor_row];
    u32 len = strlen(line);
    
    if (len < 1023) {
        memmove(line + ed->cursor_col + 1, line + ed->cursor_col, len - ed->cursor_col + 1);
        line[ed->cursor_col] = c;
        ed->cursor_col++;
        ed->modified = true;
    }
}

static void editor_insert_newline(text_editor_t *ed) {
    if (ed->line_count >= 10000) return;
    
    char *line = ed->lines[ed->cursor_row];
    
    /* Shift all lines down */
    for (s32 i = ed->line_count; i > (s32)ed->cursor_row; i--) {
        ed->lines[i] = ed->lines[i - 1];
    }
    
    /* Split current line */
    char *new_line = kmalloc(1024);
    memset(new_line, 0, 1024);
    
    if (ed->cursor_col < strlen(line)) {
        strncpy(new_line, line + ed->cursor_col, 1023);
    }
    line[ed->cursor_col] = 0;
    
    ed->lines[ed->cursor_row + 1] = new_line;
    ed->line_count++;
    ed->cursor_row++;
    ed->cursor_col = 0;
    ed->modified = true;
}

static void editor_backspace(text_editor_t *ed) {
    if (ed->cursor_col > 0) {
        char *line = ed->lines[ed->cursor_row];
        u32 len = strlen(line);
        memmove(line + ed->cursor_col - 1, line + ed->cursor_col, len - ed->cursor_col + 1);
        ed->cursor_col--;
        ed->modified = true;
    } else if (ed->cursor_row > 0) {
        /* Join with previous line */
        char *prev = ed->lines[ed->cursor_row - 1];
        char *curr = ed->lines[ed->cursor_row];
        u32 prev_len = strlen(prev);
        
        strncat(prev, curr, 1023 - prev_len);
        ed->cursor_col = prev_len;
        
        /* Shift lines up */
        kfree(curr);
        for (u32 i = ed->cursor_row; i < ed->line_count - 1; i++) {
            ed->lines[i] = ed->lines[i + 1];
        }
        ed->line_count--;
        ed->cursor_row--;
        ed->modified = true;
    }
}

static void editor_delete(text_editor_t *ed) {
    char *line = ed->lines[ed->cursor_row];
    u32 len = strlen(line);
    
    if (ed->cursor_col < len) {
        memmove(line + ed->cursor_col, line + ed->cursor_col + 1, len - ed->cursor_col);
        ed->modified = true;
    }
}

static void editor_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    /* Ctrl+S save */
    if ((event->modifiers & MOD_LCTRL) && event->scancode == KEY_S) {
        if (editor.filepath[0]) {
            s64 fd = vfs_open(editor.filepath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                for (u32 i = 0; i < editor.line_count; i++) {
                    vfs_write(fd, editor.lines[i], strlen(editor.lines[i]));
                    vfs_write(fd, "\n", 1);
                }
                vfs_close(fd);
                editor.modified = false;
            }
        }
        return;
    }
    
    switch (event->scancode) {
    case KEY_BACKSPACE:
        editor_backspace(&editor);
        break;
    case KEY_DELETE:
        editor_delete(&editor);
        break;
    case KEY_ENTER:
        editor_insert_newline(&editor);
        break;
    case KEY_LEFT:
        if (editor.cursor_col > 0) editor.cursor_col--;
        else if (editor.cursor_row > 0) {
            editor.cursor_row--;
            editor.cursor_col = strlen(editor.lines[editor.cursor_row]);
        }
        break;
    case KEY_RIGHT:
        if (editor.cursor_col < strlen(editor.lines[editor.cursor_row])) editor.cursor_col++;
        else if (editor.cursor_row + 1 < editor.line_count) {
            editor.cursor_row++;
            editor.cursor_col = 0;
        }
        break;
    case KEY_UP:
        if (editor.cursor_row > 0) {
            editor.cursor_row--;
            u32 len = strlen(editor.lines[editor.cursor_row]);
            if (editor.cursor_col > len) editor.cursor_col = len;
        }
        break;
    case KEY_DOWN:
        if (editor.cursor_row + 1 < editor.line_count) {
            editor.cursor_row++;
            u32 len = strlen(editor.lines[editor.cursor_row]);
            if (editor.cursor_col > len) editor.cursor_col = len;
        }
        break;
    case KEY_HOME:
        editor.cursor_col = 0;
        break;
    case KEY_END:
        editor.cursor_col = strlen(editor.lines[editor.cursor_row]);
        break;
    case KEY_PGUP:
        editor.cursor_row = editor.cursor_row > 20 ? editor.cursor_row - 20 : 0;
        break;
    case KEY_PGDN:
        editor.cursor_row = editor.cursor_row + 20 < editor.line_count ?
                            editor.cursor_row + 20 : editor.line_count - 1;
        break;
    default:
        if (event->ascii >= 32 && event->ascii < 127) {
            editor_insert_char(&editor, event->ascii);
        }
        break;
    }
    
    /* Scroll to keep cursor visible */
    u32 visible_rows = (editor.height - 30) / FONT_HEIGHT;
    if (editor.cursor_row < editor.scroll_row) editor.scroll_row = editor.cursor_row;
    if (editor.cursor_row >= editor.scroll_row + visible_rows) {
        editor.scroll_row = editor.cursor_row - visible_rows + 1;
    }
}

void text_editor_draw(text_editor_t *ed) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(ed->x, ed->y, ed->width, ed->height, t->bg);
    
    /* Status bar */
    char status[256];
    snprintf(status, sizeof(status), " %s%s - Line %d, Col %d  |  Ctrl+S to save",
             ed->filepath[0] ? ed->filepath : "[Untitled]",
             ed->modified ? " *" : "",
             ed->cursor_row + 1, ed->cursor_col + 1);
    
    gfx_fill_rect(ed->x, ed->y + ed->height - 22, ed->width, 22, t->title_bar);
    gfx_set_font_color(t->title_bar_text, t->title_bar);
    gfx_put_string(ed->x + 4, ed->y + ed->height - 18, status);
    
    /* Line numbers area */
    gfx_fill_rect(ed->x, ed->y, 40, ed->height - 22, RGB(30, 30, 35));
    gfx_draw_line(ed->x + 39, ed->y, ed->x + 39, ed->y + ed->height - 22, t->border);
    
    /* Draw text */
    u32 visible_rows = (ed->height - 30) / FONT_HEIGHT;
    
    for (u32 i = 0; i < visible_rows; i++) {
        u32 line_idx = ed->scroll_row + i;
        if (line_idx >= ed->line_count) break;
        
        u32 ty = ed->y + 2 + i * FONT_HEIGHT;
        
        /* Line number */
        char num_str[8];
        snprintf(num_str, sizeof(num_str), "%4d", line_idx + 1);
        
        if (line_idx == ed->cursor_row) {
            gfx_fill_rect(ed->x, ty, ed->width, FONT_HEIGHT, RGB(40, 40, 50));
            gfx_set_font_color(RGB(120, 120, 120), RGB(40, 40, 50));
        } else {
            gfx_set_font_color(RGB(80, 80, 80), RGB(30, 30, 35));
        }
        gfx_put_string(ed->x + 4, ty, num_str);
        
        /* Line content */
        if (line_idx == ed->cursor_row) {
            gfx_set_font_color(t->fg, RGB(40, 40, 50));
        } else {
            gfx_set_font_color(t->fg, t->bg);
        }
        
        char *line = ed->lines[line_idx];
        gfx_put_string(ed->x + 44, ty, line);
    }
    
    /* Cursor */
    u32 cursor_y = ed->y + 2 + (ed->cursor_row - ed->scroll_row) * FONT_HEIGHT;
    u32 cursor_x = ed->x + 44 + ed->cursor_col * FONT_WIDTH;
    if (cursor_y >= ed->y && cursor_y < ed->y + ed->height - 24) {
        gfx_draw_line(cursor_x, cursor_y, cursor_x, cursor_y + FONT_HEIGHT - 1, t->fg);
    }
}

void text_editor_main(void) {
    memset(&editor, 0, sizeof(editor));
    editor.line_count = 1;
    editor.lines[0] = kmalloc(1024);
    memset(editor.lines[0], 0, 1024);
    editor.x = 0;
    editor.y = 0;
    editor.width = 700;
    editor.height = 400;
    
    keyboard_register_callback(editor_key_handler);
    
    while (1) {
        text_editor_draw(&editor);
        task_sleep(30);
    }
}
