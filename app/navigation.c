#include "navigation.h"

#include "lvgl.h"
#include "ui/ui.h"

/*
 * Application navigation only.
 * No serial diagnostics.
 * SquareLine-generated files in ui/ remain untouched.
 */

static void show_main_menu(void)
{
    if (ui_Settings_Container != NULL) {
        lv_obj_add_flag(ui_Settings_Container, LV_OBJ_FLAG_HIDDEN);
    }

    if (ui_MAIN_screen_menu != NULL) {
        lv_obj_remove_flag(ui_MAIN_screen_menu, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_settings(void)
{
    if (ui_MAIN_screen_menu != NULL) {
        lv_obj_add_flag(ui_MAIN_screen_menu, LV_OBJ_FLAG_HIDDEN);
    }

    if (ui_Settings_Container != NULL) {
        lv_obj_remove_flag(ui_Settings_Container, LV_OBJ_FLAG_HIDDEN);
    }

    /* Open Settings from the top of the scrollable content. */
    if (ui_SETTINGS_screen_menu != NULL) {
        lv_obj_scroll_to_y(ui_SETTINGS_screen_menu, 0, LV_ANIM_OFF);
    }
}

static void settings_button_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        show_settings();
    }
}

static void save_exit_button_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        show_main_menu();
    }
}

void app_navigation_init(void)
{
    /* Known startup state. */
    show_main_menu();

    if (ui_Setting_button != NULL) {
        lv_obj_add_flag(ui_Setting_button, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_add_event_cb(
            ui_Setting_button,
            settings_button_event_cb,
            LV_EVENT_RELEASED,
            NULL);
    }

    if (ui_Save_and_exit_button != NULL) {
        lv_obj_add_flag(ui_Save_and_exit_button, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_add_event_cb(
            ui_Save_and_exit_button,
            save_exit_button_event_cb,
            LV_EVENT_RELEASED,
            NULL);
    }
}