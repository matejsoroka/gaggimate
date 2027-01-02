#include "shot_plan_view.h"
#include <cstdio>
#include <cstring>

using Weigh = shotplan::DoseWeigher::Step;

namespace {
constexpr int TEXT = 0, BACKGROUND = 1, ACCENT = 2, SURFACE = 10; // theme_colors slots
constexpr uint32_t ON_ACCENT = 0x131313;                          // the accent is the same bright green in every theme
bool isPrimary(int action) {
    return action == static_cast<int>(ShotPlanAction::Next) || action == static_cast<int>(ShotPlanAction::Brew);
}

lv_obj_t *page(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    lv_obj_clear_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    return obj;
}
} // namespace

void ShotPlanView::setText(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

void ShotPlanView::setVisible(lv_obj_t *obj, bool visible) {
    if (visible == lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN))
        visible ? lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void ShotPlanView::setEnabled(lv_obj_t *obj, bool enabled) {
    if (enabled == lv_obj_has_state(obj, LV_STATE_DISABLED))
        enabled ? lv_obj_clear_state(obj, LV_STATE_DISABLED) : lv_obj_add_state(obj, LV_STATE_DISABLED);
}

lv_obj_t *ShotPlanView::label(lv_obj_t *parent, const lv_font_t *font, lv_coord_t y) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(obj, LV_ALIGN_CENTER, 0, y);
    lv_label_set_text(obj, "");
    return obj;
}

void ShotPlanView::onEvent(lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    auto *view = static_cast<ShotPlanView *>(lv_event_get_user_data(e));
    const lv_obj_t *target = lv_event_get_current_target(e);
    for (int i = 0; i < BUTTONS; i++) {
        if (view->buttons[i] != target)
            continue;
        const auto action = static_cast<ShotPlanAction>(i);
        const bool repeats = action == ShotPlanAction::Less || action == ShotPlanAction::More ||
                             action == ShotPlanAction::GrindLess || action == ShotPlanAction::GrindMore;
        // A slow press still counts for the normal buttons; plus and minus keep counting while held.
        if (repeats ? code == LV_EVENT_SHORT_CLICKED || code == LV_EVENT_LONG_PRESSED_REPEAT : code == LV_EVENT_CLICKED)
            view->callback(action);
        return;
    }
}

lv_obj_t *ShotPlanView::button(lv_obj_t *parent, ShotPlanAction action, const char *text, const lv_font_t *font, lv_coord_t x,
                               lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *obj = lv_btn_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_align(obj, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(obj, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_style_opa(obj, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_set_ext_click_area(obj, 6);
    lv_obj_add_event_cb(obj, onEvent, LV_EVENT_ALL, this);
    lv_obj_t *caption = lv_label_create(obj);
    lv_obj_set_style_text_font(caption, font, 0);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    buttons[static_cast<int>(action)] = obj;
    return obj;
}

void ShotPlanView::create(lv_obj_t *screen, ShotPlanCallback onAction) {
    parentScreen = screen;
    callback = onAction;
    currentTheme = nullptr;
    root = page(screen);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE); // keeps taps off the brew screen below
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    weighPage = page(root);
    lv_label_set_text(label(weighPage, &lv_font_montserrat_24, -172), "Coffee in");
    weight = label(weighPage, &lv_font_montserrat_48, -100);
    hint = label(weighPage, &lv_font_montserrat_20, -28);
    lv_obj_set_width(hint, 380);
    button(weighPage, ShotPlanAction::Zero, "Zero", &lv_font_montserrat_24, -88, 62, 156, 64);
    button(weighPage, ShotPlanAction::Next, "Next", &lv_font_montserrat_24, 88, 62, 156, 64);
    button(weighPage, ShotPlanAction::Cancel, "Cancel", &lv_font_montserrat_20, -66, 144, 120, 52);
    button(weighPage, ShotPlanAction::Skip, "Skip", &lv_font_montserrat_20, 66, 144, 120, 52);

    planPage = page(root);
    dose = label(planPage, &lv_font_montserrat_24, -190);
    lv_label_set_text(label(planPage, &lv_font_montserrat_20, -148), "Coffee out");
    out = label(planPage, &lv_font_montserrat_48, -106);
    ratio = label(planPage, &lv_font_montserrat_20, -62);
    lv_obj_set_width(ratio, 220);
    button(planPage, ShotPlanAction::Less, LV_SYMBOL_MINUS, &lv_font_montserrat_34, -154, -100, 80, 80);
    button(planPage, ShotPlanAction::More, LV_SYMBOL_PLUS, &lv_font_montserrat_34, 154, -100, 80, 80);
    lv_label_set_text(label(planPage, &lv_font_montserrat_20, -16), "Grinder");
    grind = label(planPage, &lv_font_montserrat_48, 26);
    button(planPage, ShotPlanAction::GrindLess, LV_SYMBOL_MINUS, &lv_font_montserrat_34, -154, 12, 80, 80);
    button(planPage, ShotPlanAction::GrindMore, LV_SYMBOL_PLUS, &lv_font_montserrat_34, 154, 12, 80, 80);
    button(planPage, ShotPlanAction::Brew, "Brew", &lv_font_montserrat_34, 0, 106, 240, 72);
    button(planPage, ShotPlanAction::Back, "Back", &lv_font_montserrat_20, 0, 178, 120, 48);
}

void ShotPlanView::applyTheme(const uint32_t *theme) {
    currentTheme = theme;
    lv_obj_set_style_bg_color(root, lv_color_hex(theme[BACKGROUND]), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(theme[TEXT]), 0); // inherited by the labels
    for (int i = 0; i < BUTTONS; i++) {
        lv_obj_set_style_bg_color(buttons[i], lv_color_hex(theme[isPrimary(i) ? ACCENT : SURFACE]), 0);
        lv_obj_set_style_text_color(buttons[i], lv_color_hex(isPrimary(i) ? ON_ACCENT : theme[TEXT]), 0);
        lv_obj_set_style_bg_color(buttons[i], lv_color_hex(theme[SURFACE]), LV_STATE_DISABLED);
        lv_obj_set_style_text_color(buttons[i], lv_color_hex(theme[TEXT]), LV_STATE_DISABLED);
        // The black theme has black surfaces, so the buttons need an outline there.
        lv_obj_set_style_border_width(buttons[i], isPrimary(i) ? 0 : 2, 0);
        lv_obj_set_style_border_color(buttons[i], lv_color_hex(theme[TEXT]), 0);
        lv_obj_set_style_border_opa(buttons[i], LV_OPA_30, 0);
    }
}

void ShotPlanView::update(lv_obj_t *screen, const ShotPlanPlugin::View &state, bool visible, const uint32_t *theme,
                          ShotPlanCallback onAction) {
    if (screen == nullptr)
        return;
    if (root == nullptr || parentScreen != screen || !lv_obj_is_valid(root)) {
        if (!visible)
            return;
        create(screen, onAction);
    }
    setVisible(root, visible);
    if (!visible)
        return;
    if (currentTheme != theme)
        applyTheme(theme);
    lv_obj_move_foreground(root);

    const bool planning = state.step == ShotPlanPlugin::Step::PLAN;
    setVisible(weighPage, !planning);
    setVisible(planPage, planning);
    char text[96];
    if (planning) {
        snprintf(text, sizeof(text), "Coffee in  %.1f g", state.dose);
        setText(dose, text);
        snprintf(text, sizeof(text), "%.1f g", state.out);
        setText(out, text);
        if (state.connected)
            snprintf(text, sizeof(text), "Ratio 1 : %.1f", state.dose > 0 ? state.out / state.dose : 0);
        else
            snprintf(text, sizeof(text), "No scale: timed shot");
        setText(ratio, text);
        const std::string setting = shotplan::grindText(state.grind);
        setText(grind, setting.empty() ? "--" : setting.c_str());
        return;
    }

    const bool ready = state.connected && state.dose > 0;
    const bool held = ready && state.lifted;
    if (!state.connected)
        snprintf(text, sizeof(text), "-- g");
    else if (state.lifted && !held)
        snprintf(text, sizeof(text), "0.0 g");
    else // no "-0.0"
        snprintf(text, sizeof(text), "%.1f g",
                 held ? state.dose : (state.weight > -0.05f && state.weight < 0.05f ? 0.0f : state.weight));
    setText(weight, text);

    const char *message;
    if (!state.connected)
        message = "Scale not connected.\nTurn it on, or skip weighing.";
    else if (state.weigh == Weigh::TARING)
        message = "Zeroing...";
    else if (state.tooMuch)
        message = "Over 40 g, too much coffee.\nOnly the cup? Tap Zero.";
    else if (ready)
        message = state.weigh == Weigh::CUP ? "Dose ready.\nOnly the cup? Tap Zero." : "Dose ready";
    else if (state.weigh == Weigh::COFFEE)
        message = state.lifted ? "Fill the cup and\nput it back on the scale" : "Add coffee";
    else
        message = "Put the empty cup\non the scale";
    setText(hint, message);
    setEnabled(buttons[static_cast<int>(ShotPlanAction::Zero)], state.connected);
    setEnabled(buttons[static_cast<int>(ShotPlanAction::Next)], ready);
}
