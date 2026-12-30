#ifndef CEA_INPUT_H
#define CEA_INPUT_H

/*
 * Semantic command enum, sticky modifiers, hardware-key short/long press
 * tracker, 4-corner touch-zone gesture recognizer, and INI keymap router.
 */

#include "cea/cea_types.h"
#include <string>
#include <vector>

#ifdef __cplusplus

namespace cea {

enum CeaCommandId {
    CEA_CMD_NONE = 0,

    /* Navigation & focus */
    CEA_CMD_READ_FOCUS,
    CEA_CMD_NEXT_CONTROL,
    CEA_CMD_PREV_CONTROL,
    CEA_CMD_GOTO_MENU,
    CEA_CMD_GOTO_TASKBAR,
    CEA_CMD_PRESS_SOFTKEY1,
    CEA_CMD_PRESS_SOFTKEY2,
    CEA_CMD_SPEAK_SOFTKEYS,

    /* Review cursor (OSM) */
    CEA_CMD_REVIEW_TOGGLE,
    CEA_CMD_REVIEW_UP,
    CEA_CMD_REVIEW_DOWN,
    CEA_CMD_REVIEW_LEFT,
    CEA_CMD_REVIEW_RIGHT,
    CEA_CMD_REVIEW_PREV_WORD,
    CEA_CMD_REVIEW_NEXT_WORD,
    CEA_CMD_REVIEW_CURRENT_LINE,
    CEA_CMD_REVIEW_CURRENT_WORD,
    CEA_CMD_REVIEW_CURRENT_CHAR,
    CEA_CMD_REVIEW_TOP,
    CEA_CMD_REVIEW_BOTTOM,
    CEA_CMD_REVIEW_ACTIVATE,

    /* Document / screen reading */
    CEA_CMD_SAY_ALL,
    CEA_CMD_READ_SCREEN,
    CEA_CMD_READ_TITLE,
    CEA_CMD_READ_STATUS,
    CEA_CMD_READ_TIME,
    CEA_CMD_READ_SELECTION,

    /* Speech control */
    CEA_CMD_STOP_SPEECH,
    CEA_CMD_TOGGLE_MUTE,
    CEA_CMD_RATE_UP,
    CEA_CMD_RATE_DOWN,
    CEA_CMD_VOLUME_UP,
    CEA_CMD_VOLUME_DOWN,
    CEA_CMD_PITCH_UP,
    CEA_CMD_PITCH_DOWN,
    CEA_CMD_REPEAT_LAST,
    CEA_CMD_SPELL_LAST,
    CEA_CMD_SPELL_PHONETIC,

    /* Modes & toggles */
    CEA_CMD_TOGGLE_STYLUS_MODE,
    CEA_CMD_TOGGLE_KEY_ECHO,
    CEA_CMD_TOGGLE_PUNCTUATION,
    CEA_CMD_MOD_CTRL,
    CEA_CMD_MOD_ALT,
    CEA_CMD_MOD_SHIFT,
    CEA_CMD_MOD_TAB,

    /* System */
    CEA_CMD_RELOAD_CONFIG,
    CEA_CMD_QUIT
};

enum CeaModFlags {
    CEA_MOD_NONE  = 0x00,
    CEA_MOD_CTRL  = 0x01,
    CEA_MOD_ALT   = 0x02,
    CEA_MOD_SHIFT = 0x04,
    CEA_MOD_WIN   = 0x08
};

enum CeaPressKind {
    CEA_PRESS_NONE  = 0,
    CEA_PRESS_SHORT = 1,
    CEA_PRESS_LONG  = 2
};

enum CeaTouchGesture {
    CEA_GESTURE_NONE = 0,
    CEA_GESTURE_TL_TAP,
    CEA_GESTURE_TL_DBL,
    CEA_GESTURE_TL_LONG,
    CEA_GESTURE_TR_TAP,
    CEA_GESTURE_TR_DBL,
    CEA_GESTURE_TR_LONG,
    CEA_GESTURE_BL_TAP,
    CEA_GESTURE_BL_DBL,
    CEA_GESTURE_BL_LONG,
    CEA_GESTURE_BR_TAP,
    CEA_GESTURE_BR_DBL,
    CEA_GESTURE_BR_LONG
};

struct CeaKeyBinding {
    std::string trigger;   /* e.g. "VK_F1", "A", "TL_TAP", "HW_1" */
    cea_u32 modifiers;     /* CeaModFlags */
    CeaCommandId command;
    bool keep_modifiers;   /* true for repeatable commands like RATE_UP */
    cea_u32 release_ms;    /* sticky timeout when keep_modifiers is true */
};

class HardwareKeyTracker {
public:
    explicit HardwareKeyTracker(cea_u32 long_press_ms = 500U);

    void SetLongPressMs(cea_u32 ms);
    void OnKeyDown(cea_u32 key_code, cea_u32 tick_ms);
    CeaPressKind OnKeyUp(cea_u32 key_code, cea_u32 tick_ms);
    void Reset();

private:
    struct ActiveKey {
        cea_u32 key_code;
        cea_u32 down_tick;
    };
    cea_u32 long_press_ms_;
    std::vector<ActiveKey> active_;
};

class TouchZoneRecognizer {
public:
    TouchZoneRecognizer(cea_i32 screen_w = 240,
                        cea_i32 screen_h = 320,
                        cea_u32 dbl_tap_ms = 350U,
                        cea_u32 long_press_ms = 500U);

    void SetScreenSize(cea_i32 w, cea_i32 h);
    void SetZoneMarginPercent(cea_i32 pct);

    /* Returns corner index 0=TL, 1=TR, 2=BL, 3=BR, or -1 if outside zones */
    int HitTestCorner(cea_i32 x, cea_i32 y) const;

    void OnTouchDown(cea_i32 x, cea_i32 y, cea_u32 tick_ms);
    CeaTouchGesture OnTouchUp(cea_i32 x, cea_i32 y, cea_u32 tick_ms);
    CeaTouchGesture PollPendingTap(cea_u32 tick_ms);

private:
    static CeaTouchGesture MakeGesture(int corner, int kind);

    cea_i32 screen_w_;
    cea_i32 screen_h_;
    cea_i32 margin_pct_;
    cea_u32 dbl_tap_ms_;
    cea_u32 long_press_ms_;

    bool is_down_;
    int down_corner_;
    cea_u32 down_tick_;

    bool has_pending_tap_;
    int pending_corner_;
    cea_u32 pending_tick_;
};

class InputRouter {
public:
    InputRouter();

    void ClearBindings();
    void LoadDefaults();
    bool LoadKeymapIniText(const char* text);
    bool LoadKeymapIniFile(const char* path);
    void AddBinding(const CeaKeyBinding& binding);

    CeaCommandId ResolveKey(const std::string& trigger,
                            cea_u32 explicit_mods,
                            cea_u32 tick_ms);
    CeaCommandId ResolveGesture(CeaTouchGesture gesture, cea_u32 tick_ms);

    void ToggleStickyModifier(cea_u32 mod_flag, cea_u32 tick_ms);
    cea_u32 GetActiveModifiers(cea_u32 tick_ms);
    void ClearModifiers();

    static CeaCommandId CommandFromName(const char* name);
    static const char* CommandToName(CeaCommandId cmd);
    static const char* GestureToName(CeaTouchGesture gesture);

private:
    void ApplyModifierPolicy(const CeaKeyBinding& b, cea_u32 tick_ms);
    void ExpireModifiersIfNeeded(cea_u32 tick_ms);

    std::vector<CeaKeyBinding> bindings_;
    cea_u32 sticky_mods_;
    cea_u32 sticky_expire_tick_;
    bool has_sticky_expire_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_INPUT_H */
