#ifndef SHOT_PLAN_VIEW_H
#define SHOT_PLAN_VIEW_H

#include <display/plugins/ShotPlanPlugin.h>
#include <lvgl.h>

enum class ShotPlanAction { Cancel, Zero, Skip, Next, Back, Less, More, GrindLess, GrindMore, Brew };
using ShotPlanCallback = void (*)(ShotPlanAction action);

// Full-screen overlay for the weigh -> plan -> brew flow. Created at runtime, so EEZ exports stay untouched.
class ShotPlanView {
  public:
    // UI task only. `theme` is a row of theme_colors.
    void update(lv_obj_t *screen, const ShotPlanPlugin::View &state, bool visible, const uint32_t *theme,
                ShotPlanCallback onAction);

  private:
    void create(lv_obj_t *screen, ShotPlanCallback onAction);
    void applyTheme(const uint32_t *theme);
    lv_obj_t *button(lv_obj_t *parent, ShotPlanAction action, const char *text, const lv_font_t *font, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h);
    static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_coord_t y);
    static void setText(lv_obj_t *label, const char *text);
    static void setVisible(lv_obj_t *obj, bool visible);
    static void setEnabled(lv_obj_t *obj, bool enabled);
    static void onEvent(lv_event_t *e);

    static constexpr int BUTTONS = 10;
    lv_obj_t *parentScreen = nullptr;
    lv_obj_t *root = nullptr;
    lv_obj_t *weighPage = nullptr;
    lv_obj_t *planPage = nullptr;
    lv_obj_t *buttons[BUTTONS] = {}; // indexed by ShotPlanAction
    lv_obj_t *weight = nullptr;
    lv_obj_t *hint = nullptr;
    lv_obj_t *dose = nullptr;
    lv_obj_t *out = nullptr;
    lv_obj_t *ratio = nullptr;
    lv_obj_t *grind = nullptr;
    const uint32_t *currentTheme = nullptr;
    ShotPlanCallback callback = nullptr;
};

#endif // SHOT_PLAN_VIEW_H
