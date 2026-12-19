#include "ui/ui.h"
#include "knomi.h"
#include "moonraker.h"
#include "lv_overlay.h"
#include "../knomi_power.h"

typedef enum {
    LV_MOONRAKER_STATE_IDLE = 0,
    LV_MOONRAKER_STATE_HOMING,
    LV_MOONRAKER_STATE_PROBING,
    LV_MOONRAKER_STATE_QGLING,
    LV_MOONRAKER_STATE_SHAPING,
    LV_MOONRAKER_STATE_PID,
    LV_MOONRAKER_STATE_CLEANING,
    LV_MOONRAKER_STATE_FILAMENT,
    LV_MOONRAKER_STATE_PAUSED,
    LV_MOONRAKER_STATE_NOZZLE_HEATING,
    LV_MOONRAKER_STATE_BED_HEATING,
    LV_MOONRAKER_STATE_PRINTING,
    LV_MOONRAKER_STATE_HOT,
    LV_MOONRAKER_STATE_HOT_WARN,
    LV_MOONRAKER_STATE_HOT_DANGER,
    LV_MOONRAKER_STATE_BED_HOT,
    LV_SCREEN_STATE_INIT,
    LV_SCREEN_STATE_IDLE,
    LV_SCREEN_HEATED,
    LV_SCREEN_PRINT,
    LV_SCREEN_PRINT_OK,
    LV_SCREEN_PRINTED,
    LV_SCREEN_STATE_PLAYING,
} lv_screen_state_t;

lv_obj_t * ui_img_main_gif;

static char string_buffer[8];
static lv_screen_state_t lv_screen_state = LV_MOONRAKER_STATE_IDLE;
static lv_obj_t * ui_ScreenIdle = NULL;
static lv_obj_t * ui_ScreenNow = NULL;

#define GIF_NONE GIF_SLOT_NUM
static void lv_goto_busy_screen(lv_obj_t * screen, lv_screen_state_t state, knomi_gif_slot_t gif) {
    if (lv_screen_state == state) return;
    lv_screen_state = state;

    //
    if (gif != GIF_NONE) knomi_gif_show(ui_img_main_gif, gif);
    lv_obj_clear_flag(ui_ScreenMainGif, LV_OBJ_FLAG_CLICKABLE);

    // backup now screen, cause lv_scr_act() is delayed updates
    if (ui_ScreenNow == NULL) ui_ScreenNow = lv_scr_act();
    if (screen && screen != ui_ScreenNow) {
        // backup screen before jump
        if (ui_ScreenIdle == NULL) ui_ScreenIdle = ui_ScreenNow;
        ui_ScreenNow = screen;
        _ui_screen_change(&screen, LV_SCR_LOAD_ANIM_MOVE_BOTTOM, 500, 0, NULL);
    }
}

static void lv_goto_idle_screen(void) {
    if (lv_screen_state == LV_MOONRAKER_STATE_IDLE) return;
    lv_screen_state = LV_MOONRAKER_STATE_IDLE;

    //
    knomi_gif_show(ui_img_main_gif, knomi_gif_idle_slot(0));
    lv_obj_add_flag(ui_ScreenMainGif, LV_OBJ_FLAG_CLICKABLE);

    // goto the screen backed up before
    if (ui_ScreenIdle && (ui_ScreenIdle != lv_scr_act())) {
        _ui_screen_change(&ui_ScreenIdle, LV_SCR_LOAD_ANIM_MOVE_TOP, 500, 0, NULL);
    }
    ui_ScreenIdle = NULL;
    ui_ScreenNow = NULL;
}


#define TEMPERATURE_ERROR_RANGE 2

bool moonraker_nozzle_is_heating(void) {
    if (moonraker.data.heating_nozzle)
        return true;
    if (moonraker.data.nozzle_actual + TEMPERATURE_ERROR_RANGE < moonraker.data.nozzle_target)
        return true;
    if ((moonraker.data.nozzle_target != 0) && (moonraker.data.nozzle_target + TEMPERATURE_ERROR_RANGE < moonraker.data.nozzle_actual))
        return true;
    return false;
}

bool moonraker_bed_is_heating(void) {
    if (moonraker.data.heating_bed)
        return true;
    if (moonraker.data.bed_actual + TEMPERATURE_ERROR_RANGE < moonraker.data.bed_target)
        return true;
    if ((moonraker.data.bed_target != 0) && (moonraker.data.bed_target + TEMPERATURE_ERROR_RANGE < moonraker.data.bed_actual))
        return true;
    return false;
}

// ---- "hotend hot" / "bed hot" screens ---------------------------------------
// While not printing, any time the nozzle (or bed) has a target or is still warm,
// show its "hot" GIF slot with the live temperature on top. Each screen only runs
// when a GIF was uploaded to its slot, so one KNOMI can watch the hotend and another
// the bed. With nothing uploaded the KNOMI behaves exactly as before.
#define HOT_ON_TEMP      50   // nozzle: show at or above this (C), or whenever a target is set
#define HOT_OFF_TEMP     45   // nozzle: hide again below this with no target (no flicker)
#define BED_HOT_ON_TEMP  40   // bed: same idea, lower because a bed is unsafe to touch sooner
#define BED_HOT_OFF_TEMP 37

static bool warm(bool &state, int16_t actual, int16_t target, int16_t on, int16_t off) {
    if (target > 0 || actual >= on) state = true;
    else if (actual < off) state = false;
    return state;
}
static bool nozzle_hot(void) {
    static bool hot = false;
    return warm(hot, moonraker.data.nozzle_actual, moonraker.data.nozzle_target, HOT_ON_TEMP, HOT_OFF_TEMP);
}
static bool bed_hot(void) {
    static bool hot = false;
    return warm(hot, moonraker.data.bed_actual, moonraker.data.bed_target, BED_HOT_ON_TEMP, BED_HOT_OFF_TEMP);
}

static lv_obj_t * hot_label = NULL;
static void hot_overlay_update(void) {
    bool nozzle = lv_screen_state == LV_MOONRAKER_STATE_HOT || lv_screen_state == LV_MOONRAKER_STATE_HOT_WARN ||
                  lv_screen_state == LV_MOONRAKER_STATE_HOT_DANGER;
    bool bed = lv_screen_state == LV_MOONRAKER_STATE_BED_HOT;
    bool show = nozzle || bed;
    if (!hot_label) {
        if (!show) return;
        hot_label = lv_label_create(ui_ScreenMainGif);
        lv_obj_set_style_text_font(hot_label, &ui_font_InterSemiBold24, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(hot_label, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(hot_label, LV_OPA_60, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_radius(hot_label, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_pad_hor(hot_label, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_pad_ver(hot_label, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_clear_flag(hot_label, LV_OBJ_FLAG_CLICKABLE);
    }
    if (!show) {
        lv_obj_add_flag(hot_label, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    static int16_t last_a = INT16_MIN, last_t = INT16_MIN;
    const moonraker_data_t &d = moonraker.data;
    int16_t actual = bed ? d.bed_actual : d.nozzle_actual;
    int16_t target = bed ? d.bed_target : d.nozzle_target;
    if (actual != last_a || target != last_t) {
        last_a = actual;
        last_t = target;
        char buf[24];
        if (target > 0) snprintf(buf, sizeof(buf), "%d / %d\xe2\x84\x83", actual, target);
        else snprintf(buf, sizeof(buf), "%d\xe2\x84\x83", actual);   // heater off, cooling down
        lv_label_set_text(hot_label, buf);
        // orange while heated, white while cooling with the heater off
        lv_obj_set_style_text_color(hot_label, lv_color_hex(target > 0 ? 0xFF8A1E : 0xFFFFFF),
                                    LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    // nozzle temp sits at the bottom by the hot end; the bed screen keeps it at the top
    if (bed) lv_obj_align(hot_label, LV_ALIGN_TOP_MID, 0, 14);
    else lv_obj_align(hot_label, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_move_foreground(hot_label);
    lv_obj_clear_flag(hot_label, LV_OBJ_FLAG_HIDDEN);
}

// Heatbreak readout at the top of the hotend GIF ("Hotend hot" screen only).
// Cyan while cool, orange from 45 C, red from 52 C (Zote's chube_heatbreak shuts down at 60 C).
// Heatbreak levels: 0 normal, 1 warning, 2 danger. Zote's chube_heatbreak has
// max_temp 60, so Klipper shuts down above 60 C; danger shows before that.
#define HB_WARN_ON    45
#define HB_DANGER_ON  55
#define HB_HYST        2   // must drop this far below a threshold to step back down
static int heatbreak_level(void) {
    static int level = 0;
    const moonraker_data_t &d = moonraker.data;
    if (!d.heatbreak_valid) { level = 0; return 0; }
    int t = d.heatbreak_actual;
    int want = t >= HB_DANGER_ON ? 2 : t >= HB_WARN_ON ? 1 : 0;
    if (want > level) level = want;
    else if (level == 2 && t < HB_DANGER_ON - HB_HYST) level = (t >= HB_WARN_ON ? 1 : 0);
    else if (level == 1 && t < HB_WARN_ON - HB_HYST) level = 0;
    return level;
}

static lv_obj_t * hb_label = NULL;
static void heatbreak_overlay_update(void) {
    const moonraker_data_t &d = moonraker.data;
    bool show = (lv_screen_state == LV_MOONRAKER_STATE_HOT || lv_screen_state == LV_MOONRAKER_STATE_HOT_WARN ||
                 lv_screen_state == LV_MOONRAKER_STATE_HOT_DANGER) && d.heatbreak_valid;
    if (!hb_label) {
        if (!show) return;
        hb_label = lv_label_create(ui_ScreenMainGif);
        lv_obj_align(hb_label, LV_ALIGN_TOP_MID, 0, 14);   // up by the cooling rings
        lv_obj_set_style_text_font(hb_label, &ui_font_InterSemiBold18, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(hb_label, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(hb_label, LV_OPA_60, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_radius(hb_label, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_pad_hor(hb_label, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_pad_ver(hb_label, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_clear_flag(hb_label, LV_OBJ_FLAG_CLICKABLE);
    }
    if (!show) {
        lv_obj_add_flag(hb_label, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    static int16_t last = INT16_MIN;
    if (d.heatbreak_actual != last) {
        last = d.heatbreak_actual;
        char buf[20];
        snprintf(buf, sizeof(buf), "HB %d\xe2\x84\x83", d.heatbreak_actual);
        lv_label_set_text(hb_label, buf);
        uint32_t col = d.heatbreak_actual >= HB_DANGER_ON ? 0xFF3B30 : d.heatbreak_actual >= HB_WARN_ON ? 0xFF8A1E : 0x5CE1E6;
        lv_obj_set_style_text_color(hb_label, lv_color_hex(col), LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    lv_obj_move_foreground(hb_label);
    lv_obj_clear_flag(hb_label, LV_OBJ_FLAG_HIDDEN);
}

static void lv_loop_moonraker_change_screen_inner(void);

// screen change according to moonraker status
void lv_loop_moonraker_change_screen(void) {
    lv_loop_moonraker_change_screen_inner();
    hot_overlay_update();
    heatbreak_overlay_update();
}

static void lv_loop_moonraker_change_screen_inner(void) {

    static lv_screen_state_t screen_state = LV_SCREEN_STATE_INIT;
    // "Preview on KNOMI" from the print screen designer
    static bool previewing = false;
    if (print_layout_preview_active() && !moonraker.data.printing) {
        if (!previewing) knomi_power_wake();
        previewing = true;
        lv_goto_busy_screen(ui_ScreenPrinting, LV_MOONRAKER_STATE_PRINTING, GIF_NONE);
        return;
    }
    previewing = false;
    // if (moonraker.data.printing) {
    //     if (lv_screen_state == 0) {
    //         lv_goto_busy_screen(ui_ScreenPrinting, LV_MOONRAKER_STATE_PRINTING, GIF_NONE);
    //         return;
    //     }
    // }
    if (moonraker.data.homing) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_HOMING, GIF_SLOT_HOMING);
        return;
    }
    if (moonraker.data.probing) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_PROBING, GIF_SLOT_PROBING);
        return;
    }
    if (moonraker.data.qgling) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_QGLING, GIF_SLOT_QGLING);
        return;
    }
    if (moonraker.data.shaping) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_SHAPING, GIF_SLOT_SHAPING);
        return;
    }
    if (moonraker.data.pid_tuning) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_PID, GIF_SLOT_PID);
        return;
    }
    if (moonraker.data.cleaning) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_CLEANING, GIF_SLOT_CLEANING);
        return;
    }
    if (moonraker.data.filament) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_FILAMENT, GIF_SLOT_FILAMENT);
        return;
    }
    // paused: print screen with the paused animation (swipe down = resume, up = cancel).
    // Ahead of the heating checks so a cooling nozzle during a pause doesn't take over.
    if (moonraker.data.printing && (moonraker.data.pause || moonraker.data.paused_ext)) {
        lv_goto_busy_screen(ui_ScreenPrinting, LV_MOONRAKER_STATE_PAUSED, GIF_NONE);
        return;
    }
    // hotend / bed hot while not printing: its GIF with the live temperature.
    // Not while the print-finished animations are still due (screen_state INIT only).
    // (the hotend wins if both slots have a GIF and both are hot)
    if (!moonraker.data.printing && screen_state == LV_SCREEN_STATE_INIT) {
        bool nozzle_on = !knomi_gif_coaster_shows(GIF_SLOT_HOT) && nozzle_hot();
        bool bed_on = !nozzle_on && !knomi_gif_coaster_shows(GIF_SLOT_BED_HOT) && bed_hot();
        if (nozzle_on || bed_on) {
            if (nozzle_on) {
                // swap the GIF by heatbreak level; fall back if that slot has no GIF
                int lvl = heatbreak_level();
                bool has_warn = !knomi_gif_coaster_shows(GIF_SLOT_HOT_WARN);
                bool has_danger = !knomi_gif_coaster_shows(GIF_SLOT_HOT_DANGER);
                if (lvl == 2 && has_danger)
                    lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_HOT_DANGER, GIF_SLOT_HOT_DANGER);
                else if (lvl >= 1 && has_warn)
                    lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_HOT_WARN, GIF_SLOT_HOT_WARN);
                else
                    lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_HOT, GIF_SLOT_HOT);
            }
            else lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_BED_HOT, GIF_SLOT_BED_HOT);
            // can last hours (idle_timeout keeps it hot): leave the screen swipeable for the menus
            lv_obj_add_flag(ui_ScreenMainGif, LV_OBJ_FLAG_CLICKABLE);
            return;
        }
    }
    bool nozzle_heating = moonraker_nozzle_is_heating();
    bool bed_heating = moonraker_bed_is_heating();
    if (nozzle_heating && (knomi_config.heat_screens & 0x01)) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_NOZZLE_HEATING, GIF_SLOT_IDLE2);  // Coaster straining
        if (moonraker.data.printing)
            screen_state = LV_SCREEN_HEATED;
        return;
    }
    if (bed_heating && (knomi_config.heat_screens & 0x02)) {
        lv_goto_busy_screen(ui_ScreenMainGif, LV_MOONRAKER_STATE_BED_HEATING, GIF_SLOT_IDLE2);
        if (moonraker.data.printing)
            screen_state = LV_SCREEN_HEATED;
        return;
    }
    if ((nozzle_heating || bed_heating) && moonraker.data.printing) {
        // heating screens turned off on the web page: show the print screen while it heats
        screen_state = LV_SCREEN_HEATED;
        lv_goto_busy_screen(ui_ScreenPrinting, LV_MOONRAKER_STATE_PRINTING, GIF_NONE);
        return;
    }

    static lv_screen_state_t playing_next_state = LV_SCREEN_STATE_INIT;
    static uint32_t playing_ms = 0;
    static lv_screen_state_t playing_state;
    static knomi_gif_slot_t playing_img;
    switch (screen_state) {
        case LV_SCREEN_STATE_INIT:
            if (moonraker.data.printing) {
                if (moonraker.data.bed_actual + TEMPERATURE_ERROR_RANGE > moonraker.data.bed_target &&
                  moonraker.data.nozzle_actual + TEMPERATURE_ERROR_RANGE > moonraker.data.nozzle_target) {
                    screen_state = LV_SCREEN_HEATED;
                    return;
                }
            }
            break;
        case LV_SCREEN_STATE_IDLE:
            if (!moonraker.data.printing) {
                screen_state = LV_SCREEN_PRINT_OK;
                return;
            }
            break;
        case LV_SCREEN_HEATED:
            playing_state = LV_SCREEN_HEATED;
            playing_img = GIF_SLOT_HEATED;
            screen_state = LV_SCREEN_STATE_PLAYING;
            playing_next_state = LV_SCREEN_PRINT;
            playing_ms = millis() + knomi_config.heated_s * 1000UL;
            return;
        case LV_SCREEN_PRINT:
            lv_goto_busy_screen(ui_ScreenMainGif, LV_SCREEN_PRINT, GIF_SLOT_PRINT);
            if (moonraker.data.progress >= 1 || !moonraker.data.printing)
                screen_state = LV_SCREEN_STATE_IDLE;
            return;
        case LV_SCREEN_STATE_PLAYING:
            if (playing_ms > millis()) {
                lv_goto_busy_screen(ui_ScreenMainGif, playing_state, playing_img);
                return;
            }
            screen_state = playing_next_state;
            return;
        case LV_SCREEN_PRINT_OK:
            playing_state = LV_SCREEN_PRINT_OK;
            playing_img = GIF_SLOT_PRINT_OK;
            screen_state = LV_SCREEN_STATE_PLAYING;
            playing_next_state = LV_SCREEN_PRINTED;
            playing_ms = millis() + knomi_config.print_ok_s * 1000UL;
            return;
        case LV_SCREEN_PRINTED:
            playing_state = LV_SCREEN_PRINTED;
            playing_img = GIF_SLOT_PRINTED;
            screen_state = LV_SCREEN_STATE_PLAYING;
            playing_next_state = LV_SCREEN_STATE_INIT;
            playing_ms = millis() + knomi_config.printed_s * 1000UL;
            return;
    }

    // Printing must be lastest, the lowest priority
    // That The status screen(homing, heating, etc.) can occupy this screen
    if (moonraker.data.printing) {
        lv_goto_busy_screen(ui_ScreenPrinting, LV_MOONRAKER_STATE_PRINTING, GIF_NONE);
        return;
    }
    // back to previous screen
    lv_goto_idle_screen();

    if (lv_scr_act() == ui_ScreenMainGif) {
        static uint8_t gif_idle_index = 0;
        static uint32_t gif_idle_ms = 0;
        // switch now if the face on screen isn't an enabled idle one (after a
        // busy animation, or it was unticked on the web page), else every idle_rotate_s
        bool showing_idle = knomi_gif_idle_enabled(knomi_gif_shown_slot(ui_img_main_gif));
        bool rotate_due = knomi_config.idle_rotate_s && (int32_t)(millis() - gif_idle_ms) >= 0;
        if (!showing_idle || rotate_due) {
            uint8_t idle_n = knomi_gif_idle_count();
            if (idle_n == 0) idle_n = 1;
            if (!knomi_config.idle_rotate_s) gif_idle_index = 0;
            gif_idle_index %= idle_n;
            knomi_gif_show(ui_img_main_gif, knomi_gif_idle_slot(gif_idle_index));
            gif_idle_index = (gif_idle_index + 1) % idle_n;
            gif_idle_ms = millis() + knomi_config.idle_rotate_s * 1000UL;
        }
    }
}

// modify all temperature label
void lv_loop_moonraker_change_screen_value(void) {
    // nozzle target
    static int16_t nozzle_target;
    if (nozzle_target != moonraker.data.nozzle_target) {
        nozzle_target = moonraker.data.nozzle_target;
        snprintf(string_buffer, sizeof(string_buffer), "%d℃", nozzle_target);
        lv_label_set_text(ui_label_extruder_target, string_buffer);
        lv_label_set_text(ui_label_temp_nozzle_target, string_buffer);
        lv_label_set_text(ui_label_heating_nozzle_target, string_buffer);
    }
    // nozzle actual
    static int16_t nozzle_actual;
    if (nozzle_actual != moonraker.data.nozzle_actual) {
        nozzle_actual = moonraker.data.nozzle_actual;
        snprintf(string_buffer, sizeof(string_buffer), "%d℃", nozzle_actual);
        lv_label_set_text(ui_label_extruder_actual, string_buffer);
        lv_label_set_text(ui_label_temp_nozzle_actual, string_buffer);
        lv_label_set_text(ui_label_heating_nozzle_actual, string_buffer);
    }
    // bed target
    static int16_t bed_target;
    if (bed_target != moonraker.data.bed_target) {
        bed_target = moonraker.data.bed_target;
        snprintf(string_buffer, sizeof(string_buffer), "%d℃", bed_target);
        lv_label_set_text(ui_label_temp_bed_target, string_buffer);
        lv_label_set_text(ui_label_heating_bed_target, string_buffer);
    }
    // bed actual
    static int16_t bed_actual;
    if (bed_actual != moonraker.data.bed_actual) {
        bed_actual = moonraker.data.bed_actual;
        snprintf(string_buffer, sizeof(string_buffer), "%d℃", bed_actual);
        lv_label_set_text(ui_label_temp_bed_actual, string_buffer);
        lv_label_set_text(ui_label_heating_bed_actual, string_buffer);
    }
    // progress
    static uint8_t progress;
    if (progress != moonraker.data.progress) {
        progress = moonraker.data.progress;
        lv_arc_set_value(ui_arc_printing_progress, progress);
        snprintf(string_buffer, sizeof(string_buffer), "%d%%", progress);
        lv_label_set_text(ui_label_printing_progress, string_buffer);
    }
#ifdef LIS2DW_SUPPORT
    // accelerometer (only while that screen shows: it was animating hidden sliders ~180 times a second)
    if (lv_scr_act() == ui_ScreenPrinting) {
        lv_slider_set_value(ui_slider_printing_acc_x, abs(lis2dw12_acc[0]) / 10, LV_ANIM_ON);
        lv_slider_set_value(ui_slider_printing_acc_y, abs(lis2dw12_acc[1]) / 10, LV_ANIM_ON);
        lv_slider_set_value(ui_slider_printing_acc_z, abs(lis2dw12_acc[2]) / 10, LV_ANIM_ON); // gravity already removed
    }
#endif

    lv_print_info_update();

    if ((moonraker.data.nozzle_target != 0) && (lv_scr_act() == ui_ScreenHeatingNozzle)) {
        lv_slider_set_value(ui_slider_heating_nozzle, moonraker.data.nozzle_actual * 100 / moonraker.data.nozzle_target, LV_ANIM_ON);
    }
    if ((moonraker.data.bed_target != 0) && (lv_scr_act() == ui_ScreenHeatingBed)) {
        lv_slider_set_value(ui_slider_heating_bed, moonraker.data.bed_actual * 100 / moonraker.data.bed_target, LV_ANIM_ON);
    }
}
