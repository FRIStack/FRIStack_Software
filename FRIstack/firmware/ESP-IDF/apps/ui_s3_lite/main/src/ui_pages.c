#include "lvgl.h"
#include "ui_pages.h"
#include "ui_state.h"
#include "ui_wifi.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* ── colour palette ────────────────────────────────────────────────────────
 * ILI9342C 320×240 landscape, tab bar 30 px → content 320×210.
 * ─────────────────────────────────────────────────────────────────────────*/
#define C_BG       lv_color_make(0x00, 0x00, 0x00)
#define C_SURF     lv_color_make(0x1F, 0x1F, 0x1E)
#define C_TAB_BG   lv_color_make(0x11, 0x11, 0x10)
#define C_SEP      lv_color_make(0x34, 0x34, 0x30)
#define C_BLUE     lv_color_make(0x29, 0x79, 0xFF)
#define C_GREEN    lv_color_make(0x78, 0x8C, 0x5D)
#define C_YELLOW   lv_color_make(0xD9, 0x77, 0x57)
#define C_CHARGE   lv_color_make(0xFF, 0xD4, 0x3B)
#define C_RED      lv_color_make(0xC0, 0x39, 0x2B)
#define C_GREY     lv_color_make(0x50, 0x50, 0x50)
#define C_TXT      lv_color_make(0xFA, 0xF9, 0xF5)
#define C_TXT2     lv_color_make(0xB0, 0xAE, 0xA5)
#define C_BAR_BG   lv_color_make(0x2A, 0x2A, 0x28)
#define C_CLAUDE   lv_color_make(0xD9, 0x77, 0x57)

#define UI_TAB_BAR_SIZE       30
#define UI_TAB_HIDE_IDLE_MS   10000
#define UI_TAB_IDLE_CHECK_MS  250

/* ── primitives ─────────────────────────────────────────────────────────────*/

static lv_obj_t *mk_dot(lv_obj_t *p, int x, int y, lv_color_t col)
{
    lv_obj_t *d = lv_obj_create(p);
    lv_obj_set_size(d, 9, 9);
    lv_obj_set_pos(d, x, y);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(d, col, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(d, 0, LV_PART_MAIN);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_SCROLLABLE);
    return d;
}

static lv_obj_t *mk_lbl(lv_obj_t *p, int x, int y, const char *t, lv_color_t col)
{
    lv_obj_t *l = lv_label_create(p);
    lv_label_set_text(l, t);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_text_color(l, col, LV_PART_MAIN);
    return l;
}

static void use_font_24(lv_obj_t *obj)
{
#if LV_FONT_MONTSERRAT_24
    lv_obj_set_style_text_font(obj, &lv_font_montserrat_24, LV_PART_MAIN);
#endif
}

static void use_font_28(lv_obj_t *obj)
{
#if LV_FONT_MONTSERRAT_28
    lv_obj_set_style_text_font(obj, &lv_font_montserrat_28, LV_PART_MAIN);
#endif
}

static lv_obj_t *mk_bar_h(lv_obj_t *p, int x, int y, int w, int h, lv_color_t fill);

static lv_obj_t *mk_bar(lv_obj_t *p, int x, int y, int w, lv_color_t fill)
{
    return mk_bar_h(p, x, y, w, 12, fill);
}

static lv_obj_t *mk_bar_h(lv_obj_t *p, int x, int y, int w, int h, lv_color_t fill)
{
    lv_obj_t *b = lv_bar_create(p);
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_bar_set_range(b, 0, 100);
    lv_bar_set_value(b, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, C_BAR_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, fill, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 5, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    return b;
}

static lv_obj_t *mk_sep_w(lv_obj_t *p, int y, int w)
{
    lv_obj_t *s = lv_obj_create(p);
    lv_obj_set_size(s, w, 1);
    lv_obj_set_pos(s, 8, y);
    lv_obj_set_style_bg_color(s, C_SEP, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
    lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}

static lv_obj_t *mk_sep(lv_obj_t *p, int y)
{
    return mk_sep_w(p, y, 304);
}

static lv_obj_t *mk_card(lv_obj_t *p, int x, int y, int w, int h)
{
    lv_obj_t *c = lv_obj_create(p);
    lv_obj_set_size(c, w, h);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_style_bg_color(c, C_SURF, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(c, 6, LV_PART_MAIN);
    lv_obj_set_style_border_width(c, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(c, 6, LV_PART_MAIN);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t *mk_ta(lv_obj_t *p, int x, int y, int w, const char *placeholder)
{
    lv_obj_t *ta = lv_textarea_create(p);
    lv_obj_set_size(ta, w, 34);
    lv_obj_set_pos(ta, x, y);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder);
    lv_obj_set_style_bg_color(ta, C_SURF, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(ta, C_SEP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ta, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(ta, 5, LV_PART_MAIN);
    lv_obj_set_style_text_color(ta, C_TXT, LV_PART_MAIN);
    lv_obj_set_style_text_color(ta, C_TXT2, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_pad_left(ta, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ta, 8, LV_PART_MAIN);
    return ta;
}

static lv_obj_t *mk_button(lv_obj_t *p, int x, int y, int w, int h, const char *text)
{
    lv_obj_t *btn = lv_button_create(p);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, C_CLAUDE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(btn, 6, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_center(lbl);
    lv_obj_set_style_text_color(lbl, C_BG, LV_PART_MAIN);
    return btn;
}

static lv_obj_t *mk_block(lv_obj_t *p, int x, int y, int w, int h, lv_color_t col)
{
    lv_obj_t *b = lv_obj_create(p);
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_bg_color(b, col, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 0, LV_PART_MAIN);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    return b;
}

static void tab_bg(lv_obj_t *t)
{
    lv_obj_set_style_bg_color(t, C_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(t, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(t, 0, LV_PART_MAIN);
}

/* ── live widgets ───────────────────────────────────────────────────────────*/

/* WiFi page */
static lv_obj_t *s_wifi_ssid_ta;
static lv_obj_t *s_wifi_pass_ta;
static lv_obj_t *s_wifi_status_lbl;
static lv_obj_t *s_wifi_current_lbl;
static lv_obj_t *s_ui_battery_lbl;
static lv_obj_t *s_ui_battery_bar;
static lv_obj_t *s_ui_battery_status_lbl;
static lv_obj_t *s_keyboard;
static lv_obj_t *s_tabview;
static bool s_tab_bar_hidden;

/* LVGL periodic timer → calls ui_pages_update from LVGL task */
static void refresh_timer_cb(lv_timer_t *t)
{
    (void)t;
    ui_pages_update();
}

static void set_tab_bar_hidden(bool hidden)
{
    if (s_tabview == NULL || s_tab_bar_hidden == hidden) {
        return;
    }

    lv_obj_t *tab_bar = lv_tabview_get_tab_bar(s_tabview);
    if (hidden) {
        lv_tabview_set_tab_bar_size(s_tabview, 0);
        lv_obj_add_flag(tab_bar, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(tab_bar, LV_OBJ_FLAG_HIDDEN);
        lv_tabview_set_tab_bar_size(s_tabview, UI_TAB_BAR_SIZE);
    }

    s_tab_bar_hidden = hidden;
}

static void nav_idle_timer_cb(lv_timer_t *t)
{
    (void)t;
    set_tab_bar_hidden(lv_display_get_inactive_time(NULL) >= UI_TAB_HIDE_IDLE_MS);
}

static bool label_set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (label == NULL) {
        return false;
    }

    const char *current = lv_label_get_text(label);
    if (current != NULL && strcmp(current, text) == 0) {
        return false;
    }

    lv_label_set_text(label, text);
    return true;
}

static void bar_set_value_if_changed(lv_obj_t *bar, uint8_t value)
{
    if (bar != NULL && lv_bar_get_value(bar) != value) {
        lv_bar_set_value(bar, value, LV_ANIM_OFF);
    }
}

static uint8_t pct_clamp(uint8_t pct)
{
    return pct > 100 ? 100 : pct;
}

static void keyboard_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        lv_keyboard_set_textarea(s_keyboard, NULL);
        lv_obj_add_flag(s_keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static void textarea_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        lv_obj_t *ta = lv_event_get_target_obj(e);
        lv_keyboard_set_textarea(s_keyboard, ta);
        lv_obj_clear_flag(s_keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static void wifi_save_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    const char *ssid = lv_textarea_get_text(s_wifi_ssid_ta);
    const char *pass = lv_textarea_get_text(s_wifi_pass_ta);
    bool ok = ui_wifi_set_credentials(ssid, pass);

    lv_label_set_text(s_wifi_status_lbl, ok ? "Saved. Reconnecting..." : "Save failed");

    lv_keyboard_set_textarea(s_keyboard, NULL);
    lv_obj_add_flag(s_keyboard, LV_OBJ_FLAG_HIDDEN);
}

/* ── stack page ─────────────────────────────────────────────────────────────*/
static void build_stack(lv_obj_t *t)
{
    tab_bg(t);
    mk_lbl(t,  8,  6, "BOARD",     C_TXT2);
    mk_lbl(t, 112, 6, "STATUS",    C_TXT2);
    mk_lbl(t, 232, 6, "HB",        C_TXT2);
    mk_sep(t, 24);

    /* board rows */
    mk_dot(t,  8, 34, C_GREY); mk_lbl(t, 24,  30, "CORE  S3", C_TXT); mk_lbl(t, 112,  30, "OFFLINE", C_GREY);
    mk_dot(t,  8, 64, C_GREY); mk_lbl(t, 24,  60, "IOT   C6", C_TXT); mk_lbl(t, 112,  60, "OFFLINE", C_GREY);
    mk_dot(t,  8, 94, C_GREY); mk_lbl(t, 24,  90, "NODE  H2", C_TXT); mk_lbl(t, 112,  90, "OFFLINE", C_GREY);

    mk_sep(t, 116);
    mk_lbl(t, 8, 124, "CAN", C_TXT2);
    mk_dot(t, 44, 127, C_GREY);
    mk_lbl(t, 58, 124, "BUS OFFLINE", C_GREY);
    mk_lbl(t, 226, 124, "500 kbps", C_TXT2);

    mk_sep(t, 148);
    mk_lbl(t, 8, 156, "USB",     C_TXT2); mk_lbl(t, 50, 156, "---",     C_TXT);
    mk_lbl(t, 8, 176, "Charger", C_TXT2); mk_lbl(t, 80, 176, "OFFLINE", C_GREY);
}

/* ── SD page ────────────────────────────────────────────────────────────────*/
static void build_sd(lv_obj_t *t)
{
    tab_bg(t);

    lv_obj_t *c1 = mk_card(t, 8, 6, 304, 62);
    mk_lbl(c1,  0,  0, "CORE SD",  C_TXT);
    mk_dot(c1, 74,  3, C_GREY);
    mk_lbl(c1, 88,  0, "OFFLINE",  C_GREY);
    mk_lbl(c1,  0, 20, "Used",     C_TXT2);
    mk_bar(c1, 42, 22, 204, C_BLUE);
    mk_lbl(c1, 252, 20, "--%",     C_TXT2);
    mk_lbl(c1,  0, 38, "Mode",     C_TXT2);
    mk_lbl(c1, 42, 38, "---",      C_TXT2);

    lv_obj_t *c2 = mk_card(t, 8, 76, 304, 62);
    mk_lbl(c2,  0,  0, "IOT SD",   C_TXT);
    mk_dot(c2, 70,  3, C_GREY);
    mk_lbl(c2, 84,  0, "OFFLINE",  C_GREY);
    mk_lbl(c2,  0, 20, "Used",     C_TXT2);
    mk_bar(c2, 42, 22, 204, C_BLUE);
    mk_lbl(c2, 252, 20, "--%",     C_TXT2);
    mk_lbl(c2,  0, 38, "Mode",     C_TXT2);
    mk_lbl(c2, 42, 38, "---",      C_TXT2);

    lv_obj_t *c3 = mk_card(t, 8, 146, 304, 30);
    mk_lbl(c3,  0, 4, "UI SD",    C_TXT);
    mk_dot(c3, 56, 7, C_GREY);
    mk_lbl(c3, 70, 4, "N/A",      C_TXT2);
}

/* ── Power page ─────────────────────────────────────────────────────────────*/
static void build_power(lv_obj_t *t)
{
    tab_bg(t);

    lv_obj_t *c1 = mk_card(t, 8, 6, 304, 86);
    mk_lbl(c1, 0,  0, "FRIstack CORE",    C_TXT);
    mk_sep(c1, 18);
    mk_lbl(c1, 0, 26, "Charger",  C_TXT2); mk_lbl(c1, 80, 26, "OFFLINE", C_GREY);
    mk_lbl(c1, 0, 44, "Battery",  C_TXT2); mk_lbl(c1, 80, 44, "--%",     C_TXT);
    mk_bar(c1, 80, 46, 160, C_GREEN);
    mk_lbl(c1, 0, 62, "USB path", C_TXT2); mk_lbl(c1, 80, 62, "---",     C_TXT);

    lv_obj_t *c2 = mk_card(t, 8, 100, 304, 76);
    mk_lbl(c2, 0,  0, "CoreS3 Lite (UI)", C_TXT);
    mk_sep(c2, 18);
    mk_lbl(c2, 0, 26, "Battery", C_TXT2);
    s_ui_battery_lbl = mk_lbl(c2, 80, 24, "--%", C_TXT);
    s_ui_battery_bar = mk_bar_h(c2, 124, 31, 116, 8, C_GREEN);
    mk_lbl(c2, 0, 48, "State", C_TXT2);
    s_ui_battery_status_lbl = mk_lbl(c2, 80, 48, "---", C_TXT);
}

/* ── WiFi page ─────────────────────────────────────────────────────────────*/
static void build_wifi(lv_obj_t *t)
{
    tab_bg(t);
    lv_obj_add_flag(t, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(t, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(t, LV_SCROLLBAR_MODE_AUTO);

    char ssid[33] = {0};
    char pass[65] = {0};
    ui_wifi_get_credentials(ssid, sizeof(ssid), pass, sizeof(pass));

    mk_lbl(t, 8, 6, "Hotspot", C_TXT);
    s_wifi_status_lbl = mk_lbl(t, 86, 6, "Ready", C_TXT2);
    s_wifi_current_lbl = mk_lbl(t, 8, 26, "", C_TXT2);

    mk_lbl(t, 8, 50, "SSID", C_TXT2);
    s_wifi_ssid_ta = mk_ta(t, 64, 42, 248, "Network name");
    lv_textarea_set_max_length(s_wifi_ssid_ta, 32);
    lv_textarea_set_text(s_wifi_ssid_ta, ssid);
    lv_obj_add_event_cb(s_wifi_ssid_ta, textarea_event_cb, LV_EVENT_ALL, NULL);

    mk_lbl(t, 8, 92, "Pass", C_TXT2);
    s_wifi_pass_ta = mk_ta(t, 64, 84, 248, "Password");
    lv_textarea_set_max_length(s_wifi_pass_ta, 64);
    lv_textarea_set_password_mode(s_wifi_pass_ta, true);
    lv_textarea_set_text(s_wifi_pass_ta, pass);
    lv_obj_add_event_cb(s_wifi_pass_ta, textarea_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t *save = mk_button(t, 8, 128, 146, 34, "Save hotspot");
    lv_obj_add_event_cb(save, wifi_save_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *fallback = mk_card(t, 162, 128, 150, 58);
    mk_lbl(fallback, 0, 0, "Fallback", C_TXT2);
    mk_lbl(fallback, 0, 18, UI_WIFI_FALLBACK_SSID, C_TXT);
    mk_lbl(fallback, 0, 36, UI_WIFI_FALLBACK_PASS, C_TXT2);
}

/* ── Diag page ──────────────────────────────────────────────────────────────*/
static void build_diag(lv_obj_t *t)
{
    tab_bg(t);

    mk_lbl(t, 8,  6, "CAN bus",   C_TXT2); mk_sep(t, 22);
    mk_lbl(t, 8, 28, "TX ok",     C_TXT2); mk_lbl(t, 130, 28, "---", C_TXT);
    mk_lbl(t, 8, 46, "RX ok",     C_TXT2); mk_lbl(t, 130, 46, "---", C_TXT);
    mk_lbl(t, 8, 64, "TX err",    C_TXT2); mk_lbl(t, 130, 64, "---", C_RED);
    mk_lbl(t, 8, 82, "RX drop",   C_TXT2); mk_lbl(t, 130, 82, "---", C_YELLOW);
    mk_lbl(t, 8,100, "Bus-off",   C_TXT2); mk_lbl(t, 130,100, "---", C_RED);

    mk_sep(t, 120);
    mk_lbl(t, 8, 128, "System",   C_TXT2); mk_sep(t, 144);
    mk_lbl(t, 8, 150, "Board ID", C_TXT2); mk_lbl(t, 130, 150, "---",     C_TXT);
    mk_lbl(t, 8, 168, "FW",       C_TXT2); mk_lbl(t, 130, 168, "Phase 2", C_BLUE);
    mk_lbl(t, 8, 186, "CAN baud", C_TXT2); mk_lbl(t, 130, 186, "500 k",   C_TXT);
}

/* ── tabview init ───────────────────────────────────────────────────────────*/

void ui_pages_init(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, C_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *tv = lv_tabview_create(scr);
    lv_tabview_set_tab_bar_position(tv, LV_DIR_TOP);
    lv_tabview_set_tab_bar_size(tv, UI_TAB_BAR_SIZE);
    lv_obj_set_size(tv, 320, 240);
    lv_obj_align(tv, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(tv, C_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tv, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(tv, 0, LV_PART_MAIN);

    s_tabview = tv;
    lv_obj_t *btns = lv_tabview_get_tab_bar(tv);
    lv_obj_set_style_bg_color(btns, C_TAB_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btns, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(btns, C_TXT2, LV_PART_ITEMS);
    lv_obj_set_style_text_color(btns, C_TXT,  LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(btns, C_SURF, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(btns, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(btns, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(btns, C_CLAUDE, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(btns, 2, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(btns, 0, LV_PART_MAIN);

    /* tab order: Stack first */
    build_stack (lv_tabview_add_tab(tv, "Stack"));
    build_sd    (lv_tabview_add_tab(tv, "SD"));
    build_power (lv_tabview_add_tab(tv, "Power"));
    build_wifi  (lv_tabview_add_tab(tv, "WiFi"));
    build_diag  (lv_tabview_add_tab(tv, "Diag"));

    s_keyboard = lv_keyboard_create(scr);
    lv_obj_set_size(s_keyboard, 320, 118);
    lv_obj_align(s_keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_mode(s_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_set_style_bg_color(s_keyboard, C_TAB_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_keyboard, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_flag(s_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_keyboard, keyboard_event_cb, LV_EVENT_ALL, NULL);

    /* refresh UI from state every second (runs in LVGL task — safe) */
    lv_timer_create(refresh_timer_cb, 1000, NULL);
    lv_timer_create(nav_idle_timer_cb, UI_TAB_IDLE_CHECK_MS, NULL);
}

/* ── live update from ui_state ──────────────────────────────────────────────
 * Called by the LVGL timer (1 s) — always in LVGL task context.
 * ─────────────────────────────────────────────────────────────────────────*/
void ui_pages_update(void)
{
    ui_state_t snapshot;
    ui_state_snapshot(&snapshot);

    const ui_state_t *st = &snapshot;
    char buf[128];

    if (s_wifi_status_lbl != NULL && s_wifi_current_lbl != NULL) {
        const ui_wifi_status_t *w = &st->wifi;
        const char *ssid = w->ssid[0] != '\0' ? w->ssid : UI_WIFI_FALLBACK_SSID;
        snprintf(buf, sizeof(buf), "SSID: %s", ssid);
        label_set_text_if_changed(s_wifi_current_lbl, buf);

        if (w->connected) {
            label_set_text_if_changed(s_wifi_status_lbl, "Connected");
            lv_obj_set_style_text_color(s_wifi_status_lbl, C_GREEN, LV_PART_MAIN);
        } else if (w->connecting) {
            snprintf(buf, sizeof(buf), "Connecting %u", w->retry_count);
            label_set_text_if_changed(s_wifi_status_lbl, buf);
            lv_obj_set_style_text_color(s_wifi_status_lbl, C_YELLOW, LV_PART_MAIN);
        } else {
            label_set_text_if_changed(s_wifi_status_lbl, "Offline");
            lv_obj_set_style_text_color(s_wifi_status_lbl, C_GREY, LV_PART_MAIN);
        }
    }

#define BAT_COLOR(pct) ((pct) <= 15 ? C_RED : (pct) <= 35 ? C_YELLOW : C_GREEN)

    bool batt_known = st->battery_present && st->battery_percent <= 100;
    lv_color_t batt_col = batt_known ? BAT_COLOR(st->battery_percent) : C_GREY;
    if (batt_known) {
        snprintf(buf, sizeof(buf), "%u%%", st->battery_percent);
    } else {
        snprintf(buf, sizeof(buf), "--%%");
    }

    if (s_ui_battery_lbl != NULL) {
        label_set_text_if_changed(s_ui_battery_lbl, buf);
        lv_obj_set_style_text_color(s_ui_battery_lbl, batt_col, LV_PART_MAIN);
    }
    if (s_ui_battery_bar != NULL) {
        bar_set_value_if_changed(s_ui_battery_bar, batt_known ? st->battery_percent : 0);
        lv_obj_set_style_bg_color(s_ui_battery_bar, batt_col, LV_PART_INDICATOR);
    }
    if (s_ui_battery_status_lbl != NULL) {
        const char *txt = st->battery_status[0] != '\0' ? st->battery_status : "---";
        label_set_text_if_changed(s_ui_battery_status_lbl, txt);
        lv_obj_set_style_text_color(s_ui_battery_status_lbl,
                                    st->battery_charging ? C_CLAUDE : batt_col,
                                    LV_PART_MAIN);
    }

#undef BAT_COLOR
}
