/* ZaroOS - File Manager Application */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "vfs.h"
#include "sched.h"

typedef struct {
    char current_path[256];
    char entries[256][128];
    file_type_t entry_types[256];
    u32 entry_count;
    u32 selected;
    u32 scroll_offset;
    u32 x, y, width, height;
} file_manager_t;

static file_manager_t fm;

static void fm_refresh(file_manager_t *fm) {
    fm->entry_count = 0;
    fm->selected = 0;
    fm->scroll_offset = 0;
    
    s64 fd = vfs_open(fm->current_path, O_RDONLY, 0);
    if (fd < 0) return;
    
    dirent_t dirent;
    while (vfs_readdir(fd, &dirent) >= 0 && fm->entry_count < 256) {
        strncpy(fm->entries[fm->entry_count], dirent.name, 127);
        fm->entries[fm->entry_count][127] = 0;
        fm->entry_types[fm->entry_count] = dirent.type;
        fm->entry_count++;
    }
    vfs_close(fd);
}

static void fm_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    switch (event->scancode) {
    case KEY_UP:
        if (fm.selected > 0) fm.selected--;
        break;
    case KEY_DOWN:
        if (fm.selected + 1 < fm.entry_count) fm.selected++;
        break;
    case KEY_ENTER: {
        char *name = fm.entries[fm.selected];
        if (fm.entry_types[fm.selected] == FT_DIRECTORY) {
            if (strcmp(name, "..") == 0) {
                char *last = strrchr(fm.current_path, '/');
                if (last && last != fm.current_path) *last = 0;
                else fm.current_path[1] = 0;
            } else {
                if (fm.current_path[strlen(fm.current_path) - 1] != '/')
                    strcat(fm.current_path, "/");
                strcat(fm.current_path, name);
            }
            fm_refresh(&fm);
        }
        break;
    }
    case KEY_BACKSPACE: {
        char *last = strrchr(fm.current_path, '/');
        if (last && last != fm.current_path) *last = 0;
        else fm.current_path[1] = 0;
        fm_refresh(&fm);
        break;
    }
    }
}

void file_manager_draw(file_manager_t *fm) {
    gui_theme_t *t = gui_get_theme();
    
    /* Background */
    gfx_fill_rect(fm->x, fm->y, fm->width, fm->height, t->bg);
    
    /* Address bar */
    gfx_fill_rect(fm->x, fm->y, fm->width, 28, t->input_bg);
    gfx_set_font_color(t->fg, t->input_bg);
    gfx_put_string(fm->x + 8, fm->y + 6, fm->current_path);
    
    /* Column headers */
    gfx_set_font_color(RGB(150, 150, 150), t->bg);
    gfx_put_string(fm->x + 8, fm->y + 36, "Name");
    gfx_put_string(fm->x + 400, fm->y + 36, "Type");
    gfx_put_string(fm->x + 500, fm->y + 36, "Size");
    
    gfx_draw_line(fm->x, fm->y + 52, fm->x + fm->width, fm->y + 52, t->border);
    
    /* File listing */
    u32 max_visible = (fm->height - 56) / FONT_HEIGHT;
    for (u32 i = 0; i < max_visible && i < fm->entry_count; i++) {
        u32 idx = i;
        u32 item_y = fm->y + 56 + i * FONT_HEIGHT;
        
        if (idx == fm->selected) {
            gfx_fill_rect(fm->x, item_y, fm->width, FONT_HEIGHT, t->selection);
            gfx_set_font_color(COLOR_WHITE, t->selection);
        } else {
            gfx_set_font_color(t->fg, t->bg);
        }
        
        /* Icon + name */
        const char *icon = fm->entry_types[idx] == FT_DIRECTORY ? "[D]" : "[F]";
        char line[256];
        snprintf(line, sizeof(line), "%s %s", icon, fm->entries[idx]);
        gfx_put_string(fm->x + 8, item_y, line);
        
        /* Type */
        const char *type_str = fm->entry_types[idx] == FT_DIRECTORY ? "Directory" : "File";
        gfx_put_string(fm->x + 400, item_y, type_str);
    }
}

void file_manager_main(void) {
    memset(&fm, 0, sizeof(fm));
    strncpy(fm.current_path, "/", 255);
    fm.x = 0;
    fm.y = 0;
    fm.width = 700;
    fm.height = 400;
    
    fm_refresh(&fm);
    keyboard_register_callback(fm_key_handler);
    
    while (1) {
        file_manager_draw(&fm);
        task_sleep(30);
    }
}
