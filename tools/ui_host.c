// PocketCat shared UI host — one raylib renderer for desktop and Android.
//
// Cloudline-style Material surface: dark violet palette, rounded cards,
// real text through the bundled DejaVu font (Cyrillic on every platform).
// The host owns page/selection state; data lives in the .rn core and
// arrives through the slot table (bridge.h). Clicks become action kinds
// queued for act() in main.rn.
#include "bridge.h"
#include "catalog.h"

#include "raylib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Cloudline-flavoured Material palette ------------------------------- */
#define SURFACE 0x211f2b
#define SURFACE_HI 0x2b2836
#define TONAL 0x4a4059
#define ON_SURFACE 0xf1ecfa
#define MUTED 0xd4cddd
#define PRIMARY 0xd0bcff
#define ON_PRIMARY 0x381e72
#define PC_GOLD 0xffffd490
#define MINT 0xffa5ecd4
#define DANGER 0xffb3261e
#define OUTLINE 0x49454f

static Color rgb(unsigned hex) {
    return (Color){(unsigned char)((hex >> 16) & 0xff),
                   (unsigned char)((hex >> 8) & 0xff),
                   (unsigned char)(hex & 0xff), 255};
}

/* ---- host state --------------------------------------------------------- */
static int ready = 0;
static Font font;
static int smoke_frames = -1; /* PC_SMOKE=1: auto-close after ~30 frames */
static int page = 0;      /* 0 projects · 1 editor · 2 objects · 3 categories
                             4 blocks · 5 variables · 6 run */
static int sub = 0;       /* secondary screen inside a page */
static int cat = 0;       /* selected category (page 4) */
static int cpage = 0;     /* category page index */
static int bpage = 0;     /* block page index inside the category */
static int selobj = 0;    /* selected object position 0..2 */
static int selvar = 0;    /* selected variable position 0..3 */
static float hover_x = -1, hover_y = -1;

/* ---- vocabulary (mirrors include/util.rh) ------------------------------- */
static const char *obj_names[3] = {"Котик", "Звезда", "Игрок"};
static const char *var_names[4] = {"Очки", "Монеты", "Время", "Счёт"};
static const char *event_names[4] = {"Старт", "Возобновление", "Касание", "Постоянно"};

static const char *status_text(int c) {
    switch (c) {
        case 1: return "Сцена открыта";
        case 2: return "Блок добавлен";
        case 3: return "Объект создан";
        case 4: return "Объект удалён";
        case 5: return "Переменная создана";
        case 6: return "Проект сохранён в PocketCat-project.sav";
        case 7: return "Проект загружен из PocketCat-project.sav";
        case 8: return "Ошибка сохранения проекта";
        case 9: return "Файл PocketCat-project.sav не найден";
        case 10: return "Игра запущена";
        case 11: return "Игра остановлена";
        case 12: return "Сцена сброшена";
        case 13: return "Сцена создана";
        case 14: return "Слоты заполнены";
        case 15: return "Сцене нужен хотя бы один объект";
        case 16: return "Аргументы заданы";
        case 17: return "Событие выбрано";
        case 18: return "Объект выделен";
        case 19: return "Файл проекта повреждён";
        default: return "";
    }
}

static const char *native_title(int k) {
    switch (k) {
        case 0: return "Установить переменную";
        case 1: return "Запустить сцену";
        case 2: return "Возобновить сцену";
        case 3: return "Установить X";
        case 4: return "Установить Y";
        case 5: return "Изменить X";
        case 6: return "Изменить Y";
        case 7: return "Гравитация";
        case 8: return "Отскок";
        case 9: return "Ждать";
        case 10: return "Скажи";
        default: return "Блок";
    }
}

/* ---- drawing helpers ---------------------------------------------------- */
static void draw_text(const char *s, float x, float y, float size, Color c,
                      int center) {
    if (center) {
        float w = MeasureTextEx(font, s, size, 1.0f).x;
        x -= w / 2.0f;
    }
    DrawTextEx(font, s, (Vector2){x, y}, size, 1.0f, c);
}

static void draw_text_fit(const char *s, float x, float y, float max_w,
                          float size, Color c) {
    while (size > 11.0f && MeasureTextEx(font, s, size, 1.0f).x > max_w) {
        size -= 1.0f;
    }
    DrawTextEx(font, s, (Vector2){x, y}, size, 1.0f, c);
}

static int inside(float x, float y, float w, float h) {
    return hover_x >= x && hover_x < x + w && hover_y >= y && hover_y < y + h;
}

/* Immediate-mode button. Returns 1 on click (caller pushes / navigates). */
static int ubutton(float x, float y, float w, float h, const char *label,
                   int primary) {
    int hot = inside(x, y, w, h);
    int held = hot && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    int clicked = hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    Color bg = primary ? rgb(PRIMARY) : rgb(SURFACE_HI);
    Color fg = primary ? rgb(ON_PRIMARY) : rgb(ON_SURFACE);
    if (held) {
        bg = primary ? rgb(0xb69ef0) : rgb(TONAL);
    } else if (hot) {
        bg = primary ? rgb(0xbdb2ee) : rgb(0x332f3f);
    }
    DrawRectangleRounded((Rectangle){x, y, w, h}, 0.45f, 8, bg);
    if (!primary) {
        DrawRectangleRoundedLines((Rectangle){x, y, w, h}, 0.45f, 8,
                                  rgb(OUTLINE));
    }
    float size = h * 0.44f;
    float tw = MeasureTextEx(font, label, size, 1.0f).x;
    while (size > 11.0f && tw > w - 14.0f) {
        size -= 1.0f;
        tw = MeasureTextEx(font, label, size, 1.0f).x;
    }
    draw_text(label, x + w / 2.0f, y + (h - size) / 2.0f - 1.0f, size, fg, 1);
    return clicked;
}

/* Action button: click queues an act() kind. */
static int act_button(float x, float y, float w, float h, const char *label,
                      int kind, int a, int b, int primary) {
    if (ubutton(x, y, w, h, label, primary)) {
        bridge_push(kind, a, b);
        return 1;
    }
    return 0;
}

static void panel(float x, float y, float w, float h, Color c) {
    DrawRectangleRounded((Rectangle){x, y, w, h}, 0.18f, 8, c);
}

/* ---- stage preview (port of the old ui_sprite/ui_stage) ----------------- */
static Color shade(unsigned color, int bright) {
    int r0 = (int)(color >> 16 & 0xff);
    int g0 = (int)(color >> 8 & 0xff);
    int b0 = (int)(color & 0xff);
    int r = r0 * bright / 100, g = g0 * bright / 100, b = b0 * bright / 100;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    return (Color){(unsigned char)r, (unsigned char)g, (unsigned char)b, 255};
}

static void stage(float bx, float by, float bw, float bh, int64_t base) {
    DrawRectangleRounded((Rectangle){bx, by, bw, bh}, 0.06f, 6, rgb(0x0a4655));
    DrawRectangleRounded((Rectangle){bx + 3, by + 3, bw - 6, bh - 6}, 0.06f, 6,
                         (Color){0xed, 0xf3, 0xf1, 255});
    DrawRectangle((int)(bx + bw / 2 - 1), (int)(by + 6), 2, (int)(bh - 12),
                  (Color){0xdc, 0xe6, 0xe4, 255});
    DrawRectangle((int)(bx + 6), (int)(by + bh / 2 - 1), (int)(bw - 12), 2,
                  (Color){0xdc, 0xe6, 0xe4, 255});
    for (int p = 0; p < 3; p++) {
        int64_t o = base + p * 13;
        if (pc_slot(o) != 1 || pc_slot(o + 9) != 1) {
            continue;
        }
        int64_t ox = pc_slot(o + 1), oy = pc_slot(o + 2);
        int64_t oz = pc_slot(o + 3), ot = pc_slot(o + 7);
        int64_t oc = pc_slot(o + 8), ob = pc_slot(o + 6);
        float cx = bx + bw / 2, cy = by + bh / 2;
        float px = cx + (float)((ox * (int64_t)(bw * 1000)) / 480000) / 1000.0f;
        float py = cy - (float)((oy * (int64_t)(bh * 1000)) / 270000) / 1000.0f;
        float base_h = bh * 62.0f / 270.0f;
        float s = (float)((oz * (int64_t)(base_h * 1000)) / 100) / 1000.0f;
        if (s < 4) s = 4;
        if (s > bw) s = bw;
        float x0 = px - s / 2, y0 = py - s / 2;
        if (x0 < bx + 3) x0 = bx + 3;
        if (y0 < by + 3) y0 = by + 3;
        if (x0 + s > bx + bw - 3) x0 = bx + bw - 3 - s;
        if (y0 + s > by + bh - 3) y0 = by + bh - 3 - s;
        DrawRectangle((int)x0, (int)y0, (int)s, (int)s,
                      shade((unsigned)ot, (int)ob));
        Color wsh = shade(0xffffff, (int)ob);
        if (oc == 1) {
            DrawRectangle((int)(x0 + s / 4), (int)(y0 + s / 4), (int)(s / 2),
                          (int)(s / 2), wsh);
        } else if (oc == 2) {
            DrawRectangle((int)x0, (int)y0, (int)(s / 2), (int)(s / 2), wsh);
            DrawRectangle((int)(x0 + s / 2), (int)(y0 + s / 2),
                          (int)(s - s / 2), (int)(s - s / 2), wsh);
        } else if (oc == 3) {
            DrawRectangle((int)(x0 + s / 2 - 1), (int)(y0 + 2), 2,
                          (int)(s - 4), wsh);
            DrawRectangle((int)(x0 + 2), (int)(y0 + s / 2 - 1), (int)(s - 4),
                          2, wsh);
        } else if (oc == 4) {
            DrawRectangle((int)(x0 + s / 3), (int)(y0 + s / 3), (int)(s / 3),
                          (int)(s / 3), (Color){0, 0, 0, 255});
        } else if (oc == 5) {
            DrawRectangle((int)(x0 + s / 3), (int)(y0 + s / 3), (int)(s / 3),
                          (int)(s / 3), wsh);
        }
    }
}

/* ---- top / bottom chrome ------------------------------------------------ */
static void top_bar(const char *title) {
    float W = (float)GetScreenWidth();
    DrawRectangle(0, 0, (int)W, 56, rgb(SURFACE_HI));
    DrawRectangle(0, 56, (int)W, 2, rgb(TONAL));
    DrawRectangleRounded((Rectangle){14, 14, 28, 28}, 0.3f, 6, rgb(PRIMARY));
    DrawRectangleRounded((Rectangle){21, 21, 14, 14}, 0.3f, 6, rgb(SURFACE));
    draw_text("PocketCat", 52, 16, 22, rgb(ON_SURFACE), 0);
    float tw = MeasureTextEx(font, "PocketCat", 22, 1.0f).x;
    draw_text(title, 52 + tw + 18, 19, 18, rgb(MUTED), 0);
    int st = (int)pc_slot(PC_SLOT_STATUS);
    const char *s = status_text(st);
    if (s[0]) {
        float sw = MeasureTextEx(font, s, 17, 1.0f).x;
        DrawRectangleRounded((Rectangle){W - sw - 34, 12, sw + 24, 32}, 0.5f,
                             8, rgb(TONAL));
        draw_text(s, W - sw - 22, 18, 17, rgb(PC_GOLD), 0);
    }
    if (pc_slot(PC_SLOT_RUNNING) == 1) {
        DrawCircle((int)(W - 16), (int)(GetScreenHeight() - 16), 7,
                   rgb(MINT));
    }
}

/* ---- page 0: projects --------------------------------------------------- */
static void page_projects(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24, top = 76;
    float row_h = (H - top - 90) / 6.0f;
    if (row_h > 64) row_h = 64;
    for (int s = 0; s < 6; s++) {
        float y = top + s * (row_h + 8);
        int exists = (int)pc_slot(PC_SLOT_SC_E + s);
        int selected = (int)pc_slot(PC_SLOT_SCENE) == s;
        Color bg = selected ? rgb(0x332e40) : rgb(SURFACE_HI);
        panel(m, y, W - 2 * m, row_h, bg);
        if (selected) {
            DrawRectangleRounded((Rectangle){m, y, 6, row_h}, 0.5f, 6,
                                 rgb(PRIMARY));
        }
        char label[96];
        if (exists) {
            int objs = 0;
            for (int p = 0; p < 3; p++) {
                objs += (int)pc_slot(PC_SLOT_OB_E_ALL + s * 3 + p);
            }
            snprintf(label, sizeof label, "Сцена %d   ·   объектов %d", s + 1,
                     objs);
            draw_text_fit(label, m + 22, y + row_h / 2 - 12, W - 2 * m - 200,
                          21, rgb(ON_SURFACE));
            char go[32];
            snprintf(go, sizeof go, "Открыть");
            if (ubutton(W - m - 130, y + (row_h - 40) / 2, 110, 40, go, 0)) {
                bridge_push(PC_ACT_OPEN_SCENE, s, 0);
            }
        } else {
            snprintf(label, sizeof label, "Сцена %d   ·   пусто", s + 1);
            draw_text_fit(label, m + 22, y + row_h / 2 - 12, W - 2 * m - 200,
                          21, rgb(MUTED));
            if (ubutton(W - m - 130, y + (row_h - 40) / 2, 110, 40,
                        "Открыть", 0)) {
                bridge_push(PC_ACT_OPEN_SCENE, s, 0);
            }
        }
    }
    float by = H - 66;
    float bw = (W - 4 * m - 3 * 12) / 4.0f;
    act_button(m, by, bw, 44, "+ Новая сцена", PC_ACT_NEW_SCENE, 0, 0, 0);
    act_button(m + bw + 12, by, bw, 44, "Играть", PC_ACT_PLAY, 0, 0, 1);
    act_button(m + 2 * (bw + 12), by, bw, 44, "Сохранить", PC_ACT_SAVE, 0, 0,
               0);
    act_button(m + 3 * (bw + 12), by, bw, 44, "Загрузить", PC_ACT_LOAD, 0, 0,
               0);
}

/* ---- page 1: editor ----------------------------------------------------- */
static void page_editor(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    if (sub == 1) {
        /* arguments + delete object */
        float y = 90;
        panel(m, y, W - 2 * m, 120, rgb(SURFACE_HI));
        char buf[64];
        snprintf(buf, sizeof buf, "Аргумент 0: %d",
                 (int)pc_slot(PC_SLOT_ARG0));
        draw_text(buf, m + 24, y + 20, 22, rgb(ON_SURFACE), 0);
        snprintf(buf, sizeof buf, "Аргумент 1: %d",
                 (int)pc_slot(PC_SLOT_ARG1));
        draw_text(buf, m + 24, y + 74, 22, rgb(ON_SURFACE), 0);
        float bx = m + 320, bw = 90;
        act_button(bx, y + 16, bw, 40, "Арг0 +", PC_ACT_ARG0, 5, 0, 0);
        act_button(bx + bw + 10, y + 16, bw, 40, "Арг0 -", PC_ACT_ARG0, -5, 0,
                   0);
        act_button(bx, y + 70, bw, 40, "Арг1 +", PC_ACT_ARG1, 5, 0, 0);
        act_button(bx + bw + 10, y + 70, bw, 40, "Арг1 -", PC_ACT_ARG1, -5, 0,
                   0);
        act_button(W - m - 240, y + 16, 240, 94, "Удалить объект",
                   PC_ACT_DEL_OBJ, selobj, 0, 0);
        if (ubutton(m, H - 66, 200, 44, "< Назад", 0)) {
            sub = 0;
        }
        return;
    }

    /* event tabs */
    float tx = m;
    float tw = (W - 2 * m - 3 * 8) / 4.0f;
    int ev = (int)pc_slot(PC_SLOT_EVENT);
    for (int e = 0; e < 4; e++) {
        int active = ev == e;
        if (ubutton(tx, 72, tw, 38, event_names[e], active)) {
            bridge_push(PC_ACT_SET_EVENT, e, 0);
        }
        tx += tw + 8;
    }

    stage(m, 122, W - 2 * m, H * 0.40f, PC_SLOT_OBJ_EDIT);

    /* script strip */
    float sy = 122 + H * 0.40f + 10;
    float sh = H - sy - 66;
    panel(m, sy, W - 2 * m, sh, rgb(0x191722));
    int n = (int)pc_slot(PC_SLOT_BRICK_N);
    if (n == 0) {
        draw_text("Пусто - добавьте блок через \"Категории\"", m + 18,
                  sy + sh / 2 - 12, 20, rgb(MUTED), 0);
    }
    float rowh = sh / (n > 4 ? 4.0f : (float)(n > 0 ? n : 1));
    if (rowh > 46) rowh = 46;
    for (int i = 0; i < n && i < 4; i++) {
        int64_t o = PC_SLOT_BRICKS + i * 8;
        int64_t k = pc_slot(o), d = pc_slot(o + 1), u = pc_slot(o + 3);
        int64_t v = pc_slot(o + 4), c = pc_slot(o + 6), b = pc_slot(o + 7);
        float y = sy + 6 + i * (rowh + 4);
        panel(m + 10, y, W - 2 * m - 20, rowh - 4, rgb(SURFACE_HI));
        Color chip = rgb(TONAL);
        char title[128];
        if (k == 11 && b >= 0 && b < PC_BLOCK_COUNT) {
            chip = rgb((unsigned)PC_CAT_COLOR[c >= 0 && c < PC_CAT_COUNT ? c
                                                                       : 0]);
            snprintf(title, sizeof title, "%s", PC_BLOCK_TITLE[b]);
            if (d == 7 || d == 8) {
                snprintf(title, sizeof title, "%s  %lld < %lld",
                         PC_BLOCK_TITLE[b], (long long)u, (long long)v);
            }
        } else if (k == 11) {
            snprintf(title, sizeof title, "%s", d >= 9 ? "Конец" : "Блок");
        } else {
            snprintf(title, sizeof title, "%s", native_title((int)k));
        }
        DrawRectangleRounded((Rectangle){m + 18, y + 7, 22, rowh - 18}, 0.3f,
                             6, chip);
        draw_text_fit(title, m + 52, y + rowh / 2 - 12, W - 2 * m - 120, 19,
                      rgb(ON_SURFACE));
    }

    /* bottom nav */
    float by = H - 56;
    float bw = (W - 2 * m - 4 * 10) / 5.0f;
    if (ubutton(m, by, bw, 44, "< Проекты", 0)) {
        page = 0;
    }
    if (ubutton(m + (bw + 10), by, bw, 44, "Объекты", 0)) {
        page = 2;
    }
    if (ubutton(m + 2 * (bw + 10), by, bw, 44, "Категории", 0)) {
        page = 3;
        cpage = 0;
    }
    if (ubutton(m + 3 * (bw + 10), by, bw, 44, "Переменные", 0)) {
        page = 5;
    }
    act_button(m + 4 * (bw + 10), by, bw, 44, "Играть", PC_ACT_PLAY, 0, 0, 1);
    if (ubutton(W - m - 90, 72, 90, 38, "Ещё >", 0)) {
        sub = 1;
    }
}

/* ---- page 2: objects ---------------------------------------------------- */
static void page_objects(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    stage(m, 76, W - 2 * m, H * 0.34f, PC_SLOT_OBJ_EDIT);
    float top = 76 + H * 0.34f + 12;
    float row_h = 64;
    for (int p = 0; p < 3; p++) {
        int64_t o = PC_SLOT_OBJ_EDIT + p * 13;
        int exists = (int)pc_slot(o);
        float y = top + p * (row_h + 8);
        Color bg = selobj == p ? rgb(0x332e40) : rgb(SURFACE_HI);
        panel(m, y, W - 2 * m, row_h, bg);
        if (selobj == p) {
            DrawRectangleRounded((Rectangle){m, y, 6, row_h}, 0.5f, 6,
                                 rgb(PRIMARY));
        }
        if (exists) {
            Color swatch = shade((unsigned)pc_slot(o + 7),
                                 (int)pc_slot(o + 6));
            DrawRectangleRounded((Rectangle){m + 20, y + 12, 40, 40}, 0.2f, 6,
                                 swatch);
            draw_text(obj_names[p], m + 76, y + 10, 21, rgb(ON_SURFACE), 0);
            char buf[96];
            snprintf(buf, sizeof buf, "X %d   Y %d   размер %d%%   костюм %d",
                     (int)(pc_slot(o + 1) / 1000), (int)(pc_slot(o + 2) / 1000),
                     (int)pc_slot(o + 3), (int)pc_slot(o + 8));
            draw_text(buf, m + 76, y + 36, 16, rgb(MUTED), 0);
        } else {
            draw_text(obj_names[p], m + 20, y + 20, 20, rgb(MUTED), 0);
            draw_text("нет", m + 76, y + 22, 16, rgb(MUTED), 0);
        }
        if (ubutton(W - m - 110, y + 12, 90, 40, "Выбрать", 0)) {
            selobj = p;
        }
    }
    float by = H - 56;
    float bw = (W - 2 * m - 3 * 10) / 4.0f;
    if (ubutton(m, by, bw, 44, "< Редактор", 0)) {
        page = 1;
    }
    act_button(m + (bw + 10), by, bw, 44, "+ Объект", PC_ACT_ADD_OBJ, 0, 0, 0);
    act_button(m + 2 * (bw + 10), by, bw, 44, "Костюм (цикл)",
               PC_ACT_COSTUME, selobj, 0, 0);
    if (ubutton(m + 3 * (bw + 10), by, bw, 44, "Категории", 0)) {
        page = 3;
        cpage = 0;
    }
}

/* ---- page 3: categories ------------------------------------------------- */
static void page_categories(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    int pages = (PC_CAT_COUNT + 2) / 3;
    float card_h = (H - 76 - 90 - 2 * 12) / 3.0f;
    if (card_h > 170) card_h = 170;
    for (int k = 0; k < 3; k++) {
        int idx = cpage * 3 + k;
        if (idx >= PC_CAT_COUNT) {
            break;
        }
        float y = 76 + k * (card_h + 12);
        panel(m, y, W - 2 * m, card_h, rgb(SURFACE_HI));
        DrawRectangleRounded((Rectangle){m + 16, y + 16, card_h - 32,
                                         card_h - 32},
                             0.2f, 8, rgb((unsigned)PC_CAT_COLOR[idx]));
        DrawRectangleRounded((Rectangle){m + 26, y + 26, card_h - 52,
                                         card_h - 52},
                             0.2f, 8, rgb(SURFACE));
        draw_text_fit(PC_CAT_TITLE[idx], m + card_h + 4, y + 22,
                      W - 2 * m - card_h - 140, 23, rgb(ON_SURFACE));
        char buf[64];
        snprintf(buf, sizeof buf, "%d блоков", PC_CAT_SIZE[idx]);
        draw_text(buf, m + card_h + 4, y + card_h - 40, 17, rgb(MUTED), 0);
        if (ubutton(W - m - 130, y + (card_h - 44) / 2, 110, 44, "Открыть",
                    0)) {
            cat = idx;
            bpage = 0;
            page = 4;
        }
    }
    float by = H - 56;
    if (ubutton(m, by, 200, 44, "< Редактор", 0)) {
        page = 1;
    }
    if (ubutton(m + 220, by, 90, 44, "<", 0)) {
        if (cpage > 0) {
            cpage--;
        }
    }
    char buf[48];
    snprintf(buf, sizeof buf, "Стр. %d / %d", cpage + 1, pages);
    draw_text(buf, m + 340, by + 10, 20, rgb(MUTED), 0);
    if (ubutton(m + 470, by, 90, 44, ">", 0)) {
        if (cpage < pages - 1) {
            cpage++;
        }
    }
    act_button(W - m - 220, by, 220, 44, "Играть", PC_ACT_PLAY, 0, 0, 1);
}

/* ---- page 4: blocks ----------------------------------------------------- */
static void page_blocks(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    int size = PC_CAT_SIZE[cat];
    int pages = (size + 2) / 3;
    if (bpage >= pages) {
        bpage = pages - 1;
    }
    if (bpage < 0) {
        bpage = 0;
    }

    panel(m, 76, W - 2 * m, 56, rgb(SURFACE_HI));
    DrawRectangleRounded((Rectangle){m + 12, 86, 36, 36}, 0.2f, 6,
                         rgb((unsigned)PC_CAT_COLOR[cat]));
    draw_text_fit(PC_CAT_TITLE[cat], m + 62, 90, W - 2 * m - 380, 22,
                  rgb(ON_SURFACE));
    char buf[96];
    snprintf(buf, sizeof buf, "Арг0 %d   Арг1 %d",
             (int)pc_slot(PC_SLOT_ARG0), (int)pc_slot(PC_SLOT_ARG1));
    draw_text(buf, W - m - 320, 96, 17, rgb(MUTED), 0);

    float row_h = (H - 76 - 56 - 80 - 2 * 12) / 3.0f;
    if (row_h > 130) row_h = 130;
    for (int k = 0; k < 3; k++) {
        int local = bpage * 3 + k;
        int idx = PC_CAT_FIRST[cat] + local;
        float y = 144 + k * (row_h + 12);
        if (local < size) {
            panel(m, y, W - 2 * m, row_h, rgb(SURFACE_HI));
            DrawRectangleRounded((Rectangle){m + 16, y + 16, 40, 40}, 0.2f, 6,
                                 rgb((unsigned)PC_CAT_COLOR[PC_BLOCK_CAT[idx]]));
            draw_text_fit(PC_BLOCK_TITLE[idx], m + 72, y + 18,
                          W - 2 * m - 240, 21, rgb(ON_SURFACE));
            draw_text("Нажмите, чтобы добавить в сценарий", m + 72,
                      y + row_h - 34, 15, rgb(MUTED), 0);
            if (ubutton(W - m - 130, y + (row_h - 44) / 2, 110, 44, "Добавить",
                        1)) {
                bridge_push(PC_ACT_ADD_BLOCK, idx, 0);
            }
        } else {
            panel(m, y, W - 2 * m, row_h, rgb(0x191722));
        }
    }

    float by = H - 56;
    if (ubutton(m, by, 220, 44, "< Категории", 0)) {
        page = 3;
    }
    if (ubutton(m + 240, by, 90, 44, "<", 0)) {
        if (bpage > 0) {
            bpage--;
        }
    }
    snprintf(buf, sizeof buf, "Стр. %d / %d", bpage + 1, pages > 0 ? pages : 1);
    draw_text(buf, m + 360, by + 10, 20, rgb(MUTED), 0);
    if (ubutton(m + 500, by, 90, 44, ">", 0)) {
        if (bpage < pages - 1) {
            bpage++;
        }
    }
    act_button(W - m - 220, by, 220, 44, "Играть", PC_ACT_PLAY, 0, 0, 1);
}

/* ---- page 5: variables -------------------------------------------------- */
static void page_variables(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    float row_h = (H - 76 - 90 - 3 * 10) / 4.0f;
    if (row_h > 110) row_h = 110;
    for (int p = 0; p < 4; p++) {
        int64_t o = PC_SLOT_VAR_EDIT + p * 2;
        int exists = (int)pc_slot(o);
        int64_t value = pc_slot(o + 1);
        float y = 76 + p * (row_h + 10);
        Color bg = selvar == p ? rgb(0x332e40) : rgb(SURFACE_HI);
        panel(m, y, W - 2 * m, row_h, bg);
        if (selvar == p) {
            DrawRectangleRounded((Rectangle){m, y, 6, row_h}, 0.5f, 6,
                                 rgb(PRIMARY));
        }
        draw_text(var_names[p], m + 22, y + 14, 21, rgb(ON_SURFACE), 0);
        if (exists) {
            char buf[64];
            snprintf(buf, sizeof buf, "= %lld", (long long)value);
            draw_text(buf, m + 22, y + row_h - 36, 19, rgb(PC_GOLD), 0);
            float bar_w = (float)((value < 0 ? -value : value) % 1000) /
                          1000.0f * (W - 2 * m - 420);
            if (bar_w > W - 2 * m - 420) {
                bar_w = W - 2 * m - 420;
            }
            DrawRectangle((int)(m + 180), (int)(y + row_h / 2 - 5),
                          (int)bar_w, 10, rgb(TONAL));
            DrawRectangle((int)(m + 180), (int)(y + row_h / 2 - 5),
                          (int)(bar_w / 2 + 4), 10, rgb(PRIMARY));
        } else {
            draw_text("скрыта", m + 22, y + row_h - 34, 17, rgb(MUTED), 0);
        }
        if (ubutton(W - m - 110, y + (row_h - 40) / 2, 90, 40, "Выбрать",
                    0)) {
            selvar = p;
        }
    }
    float by = H - 56;
    float bw = (W - 2 * m - 5 * 10) / 6.0f;
    if (ubutton(m, by, bw, 44, "< Редактор", 0)) {
        page = 1;
    }
    act_button(m + (bw + 10), by, bw, 44, "Зн +", PC_ACT_VAR_DELTA, selvar, 5,
               0);
    act_button(m + 2 * (bw + 10), by, bw, 44, "Зн -", PC_ACT_VAR_DELTA, selvar,
               -5, 0);
    act_button(m + 3 * (bw + 10), by, bw, 44, "Показать", PC_ACT_VAR_SHOW,
               selvar, 0, 0);
    act_button(m + 4 * (bw + 10), by, bw, 44, "Скрыть", PC_ACT_VAR_HIDE,
               selvar, 0, 0);
    act_button(m + 5 * (bw + 10), by, bw, 44, "+ Переменная", PC_ACT_VAR_ADD,
               0, 0, 0);
}

/* ---- page 6: run -------------------------------------------------------- */
static void page_run(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    float m = 24;
    stage(m, 76, W - 2 * m, H - 76 - 80, PC_SLOT_OBJ_RUN);
    const char *mode = pc_slot(PC_SLOT_RUNNING) == 1 ? "Игра: идёт"
                                                      : "Игра: пауза";
    draw_text(mode, m, H - 64, 19, rgb(MINT), 0);
    float bx = W / 2 - 260, bw = 160;
    act_button(bx, H - 66, bw, 46, "Стоп", PC_ACT_STOP, 0, 0, 0);
    act_button(bx + bw + 20, H - 66, bw, 46, "Сброс", PC_ACT_RESET, 0, 0, 0);
    act_button(bx + 2 * (bw + 20), H - 66, bw, 46, "Шаг", PC_ACT_STEP, 0, 0, 1);
    if (ubutton(W - m - 160, H - 66, 160, 46, "< Редактор", 0)) {
        page = 1;
    }
}

/* ---- frame -------------------------------------------------------------- */
int ui_pump(void) {
    if (!ready) {
        InitWindow(1280, 720, "PocketCat");
        SetWindowMinSize(960, 540);
        SetTargetFPS(60);
        int cps[1000];
        for (int i = 0; i < 1000; i++) {
            cps[i] = 32 + i; /* ASCII + Latin-1 + Cyrillic block */
        }
        font = LoadFontEx("assets/font.ttf", 30, cps, 1000);
        if (font.texture.id == 0) {
            font = GetFontDefault();
        } else {
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
        }
        SetExitKey(KEY_NULL);
        if (getenv("PC_SMOKE") != 0) {
            smoke_frames = 0;
        }
        ready = 1;
    }
    if (WindowShouldClose()) {
        return 1;
    }
    Vector2 mouse = GetMousePosition();
    hover_x = mouse.x;
    hover_y = mouse.y;

    BeginDrawing();
    ClearBackground(rgb(SURFACE));
    const char *titles[7] = {"Мои проекты", "Редактор", "Объекты",
                             "Категории блоков", "Блоки", "Переменные",
                             "Игра"};
    top_bar(titles[page]);
    switch (page) {
        case 0: page_projects(); break;
        case 1: page_editor(); break;
        case 2: page_objects(); break;
        case 3: page_categories(); break;
        case 4: page_blocks(); break;
        case 5: page_variables(); break;
        default: page_run(); break;
    }
    EndDrawing();
    if (smoke_frames >= 0) {
        smoke_frames += 1;
        if (smoke_frames > 30) {
            return 1;
        }
    }
    return 0;
}
