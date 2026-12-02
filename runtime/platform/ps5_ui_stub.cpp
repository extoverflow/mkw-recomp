// The native UI (runtime/ui/shell, its registry, pages and overlay: upstream 1/12/2026, opt-in with MKW_UI) is not
// built for the PS5 (tools/build/build.py's PS5_WITHOUT_DIRS: the console keeps its own front end and the game's own
// menus, and never shows that screen). The classic menu and the plugin UI extension still call into it, so this answers
// their calls inertly: nothing wanted, nothing drawn, no documents or textures kept, and the registry's questions
// declined with a reason.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <vector>

#include "overlay.h"
#include "shell.h"
#include "shell_themes.h"
#include "registry.h"
#include "registry_tex.h"

int overlay_wanted(void) { return 0; }
int overlay_switch(void) { return 0; }
void overlay_fonts(float scale) { (void)scale; }
int overlay_frame(const MenuTarget *t, int open) { (void)t, (void)open; return 0; }
int overlay_picture_height(int picture_h) { (void)picture_h; return 0; }

int ui_reg_owner_open(uint32_t owner, const char *name) { (void)owner, (void)name; return 0; }
void ui_reg_owner_close(uint32_t owner) { (void)owner; }
uint32_t ui_reg_set(const UiReg *r, const char **why) {
    (void)r;
    if (why) *why = "the native UI is not built on this console";
    return 0;
}
int ui_reg_remove(uint32_t owner, uint32_t kind, const char *id) { (void)owner, (void)kind, (void)id; return 0; }
void ui_reg_invalidate(void) {}
int ui_reg_nav_request(uint32_t owner, const char *page_id) { (void)owner, (void)page_id; return 0; }
void ui_reg_notice(uint32_t owner, uint32_t kind, const char *detail) { (void)owner, (void)kind, (void)detail; }
void ui_reg_set_log(void (*line)(const char *text)) { (void)line; }
const char *ui_reg_i18n(const char *key) { return key; }   // the caller's own text
void ui_reg_set_mod_text(const char *(*text)(uint32_t owner, const char *key), const char *(*language)(void)) {
    (void)text, (void)language;
}
void ui_reg_set_textures(const UiTextures *t) { (void)t; }
void ui_reg_set_guard(int on) { (void)on; }

size_t ui_str_copy(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return 0;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
    return n;
}

uint32_t ui_tex_create(uint32_t owner, int width, int height, const uint8_t *rgba, int row_bytes, int flags) {
    (void)owner, (void)width, (void)height, (void)rgba, (void)row_bytes, (void)flags;
    return 0;
}
int ui_tex_update(uint32_t owner, uint32_t texture, const uint8_t *rgba, int row_bytes) {
    (void)owner, (void)texture, (void)rgba, (void)row_bytes;
    return 0;
}

// ---- the native start screen's shell (runtime/ui/shell/host/shell.h): the console keeps the classic launcher path
// (platform/ps5_frontend.c launcher_run), so nothing here starts a screen; main.c's calls answer as "no native UI".
int shell_native(void) { return 0; }
int shell_switch_wanted(int running) { (void)running; return 0; }
void shell_hooks(void) {}
int shell_run(void) { return 2; }   // launcher.h LAUNCHER_FAILED: no start screen was run
void shell_set_romfs(const char *romfs) { (void)romfs; }
void shell_set_exefs(const char *exefs) { (void)exefs; }
void shell_start_page(const char *page_id) { (void)page_id; }
void shell_from_game(void) {}
int shell_gb_install(const char *url) { (void)url; return 0; }

// ---- the rest of the registry's API the classic menu and the plugin UI extension call
uint32_t ui_reg_ask(const UiAsk *a, const char **why) {
    (void)a;
    if (why) *why = "the native UI is not built on this console";
    return 0;
}
int ui_reg_doc_set(uint32_t owner, const char *id, const char *utf8, size_t len, const char **why) {
    (void)owner, (void)id, (void)utf8, (void)len;
    if (why) *why = "the native UI is not built on this console";
    return 0;
}
void ui_reg_owner_on_fault(uint32_t owner, void (*cb)(void *user), void *user) { (void)owner, (void)cb, (void)user; }
size_t ui_str_format(char *dst, size_t cap, const char *text, const char *const *names, const char *const *values, int n) {
    (void)names, (void)values, (void)n;   // no substitutions: the text as it stands
    return ui_str_copy(dst, cap, text);
}
void ui_tex_destroy(uint32_t owner, uint32_t texture) { (void)owner, (void)texture; }

// shell_themes.h: the mods' themes for the native UI's settings row; there is no native UI here
namespace shell {
const std::vector<ThemeChoice> &ModThemes() {
    static const std::vector<ThemeChoice> none;
    return none;
}
} // namespace shell
