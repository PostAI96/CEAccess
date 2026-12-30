#include "cea/cea_input.h"
#include "cea/cea_string.h"
#include <stdio.h>
#include <string.h>

namespace cea {

struct CmdMapEntry {
    const char* name;
    CeaCommandId cmd;
};

static const CmdMapEntry kCmdMap[] = {
    {"NONE",                CEA_CMD_NONE},
    {"READ_FOCUS",          CEA_CMD_READ_FOCUS},
    {"NEXT_CONTROL",        CEA_CMD_NEXT_CONTROL},
    {"PREV_CONTROL",        CEA_CMD_PREV_CONTROL},
    {"GOTO_MENU",           CEA_CMD_GOTO_MENU},
    {"GOTO_TASKBAR",        CEA_CMD_GOTO_TASKBAR},
    {"PRESS_SOFTKEY1",      CEA_CMD_PRESS_SOFTKEY1},
    {"PRESS_SOFTKEY2",      CEA_CMD_PRESS_SOFTKEY2},
    {"SPEAK_SOFTKEYS",      CEA_CMD_SPEAK_SOFTKEYS},
    {"REVIEW_TOGGLE",       CEA_CMD_REVIEW_TOGGLE},
    {"REVIEW_UP",           CEA_CMD_REVIEW_UP},
    {"REVIEW_DOWN",         CEA_CMD_REVIEW_DOWN},
    {"REVIEW_LEFT",         CEA_CMD_REVIEW_LEFT},
    {"REVIEW_RIGHT",        CEA_CMD_REVIEW_RIGHT},
    {"REVIEW_PREV_WORD",    CEA_CMD_REVIEW_PREV_WORD},
    {"REVIEW_NEXT_WORD",    CEA_CMD_REVIEW_NEXT_WORD},
    {"REVIEW_CURRENT_LINE", CEA_CMD_REVIEW_CURRENT_LINE},
    {"REVIEW_CURRENT_WORD", CEA_CMD_REVIEW_CURRENT_WORD},
    {"REVIEW_CURRENT_CHAR", CEA_CMD_REVIEW_CURRENT_CHAR},
    {"REVIEW_TOP",          CEA_CMD_REVIEW_TOP},
    {"REVIEW_BOTTOM",       CEA_CMD_REVIEW_BOTTOM},
    {"REVIEW_ACTIVATE",     CEA_CMD_REVIEW_ACTIVATE},
    {"SAY_ALL",             CEA_CMD_SAY_ALL},
    {"READ_SCREEN",         CEA_CMD_READ_SCREEN},
    {"READ_TITLE",          CEA_CMD_READ_TITLE},
    {"READ_STATUS",         CEA_CMD_READ_STATUS},
    {"READ_TIME",           CEA_CMD_READ_TIME},
    {"READ_SELECTION",      CEA_CMD_READ_SELECTION},
    {"STOP_SPEECH",         CEA_CMD_STOP_SPEECH},
    {"TOGGLE_MUTE",         CEA_CMD_TOGGLE_MUTE},
    {"RATE_UP",             CEA_CMD_RATE_UP},
    {"RATE_DOWN",           CEA_CMD_RATE_DOWN},
    {"VOLUME_UP",           CEA_CMD_VOLUME_UP},
    {"VOLUME_DOWN",         CEA_CMD_VOLUME_DOWN},
    {"PITCH_UP",            CEA_CMD_PITCH_UP},
    {"PITCH_DOWN",          CEA_CMD_PITCH_DOWN},
    {"REPEAT_LAST",         CEA_CMD_REPEAT_LAST},
    {"SPELL_LAST",          CEA_CMD_SPELL_LAST},
    {"SPELL_PHONETIC",      CEA_CMD_SPELL_PHONETIC},
    {"TOGGLE_STYLUS_MODE",  CEA_CMD_TOGGLE_STYLUS_MODE},
    {"TOGGLE_KEY_ECHO",     CEA_CMD_TOGGLE_KEY_ECHO},
    {"TOGGLE_PUNCTUATION",  CEA_CMD_TOGGLE_PUNCTUATION},
    {"MOD_CTRL",            CEA_CMD_MOD_CTRL},
    {"MOD_ALT",             CEA_CMD_MOD_ALT},
    {"MOD_SHIFT",           CEA_CMD_MOD_SHIFT},
    {"MOD_TAB",             CEA_CMD_MOD_TAB},
    {"RELOAD_CONFIG",       CEA_CMD_RELOAD_CONFIG},
    {"QUIT",                CEA_CMD_QUIT}
};

static std::string TrimAscii(const std::string& s) {
    size_t start = 0;
    size_t end = s.size();
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

/* ---- HardwareKeyTracker ---- */

HardwareKeyTracker::HardwareKeyTracker(cea_u32 long_press_ms)
    : long_press_ms_(long_press_ms == 0 ? 500U : long_press_ms) {}

void HardwareKeyTracker::SetLongPressMs(cea_u32 ms) {
    long_press_ms_ = (ms == 0) ? 500U : ms;
}

void HardwareKeyTracker::OnKeyDown(cea_u32 key_code, cea_u32 tick_ms) {
    for (size_t i = 0; i < active_.size(); ++i) {
        if (active_[i].key_code == key_code) {
            return; /* Ignore key repeat */
        }
    }
    ActiveKey ak;
    ak.key_code = key_code;
    ak.down_tick = tick_ms;
    active_.push_back(ak);
}

CeaPressKind HardwareKeyTracker::OnKeyUp(cea_u32 key_code, cea_u32 tick_ms) {
    for (size_t i = 0; i < active_.size(); ++i) {
        if (active_[i].key_code == key_code) {
            cea_u32 elapsed = tick_ms - active_[i].down_tick;
            active_.erase(active_.begin() + (ptrdiff_t)i);
            return (elapsed >= long_press_ms_) ? CEA_PRESS_LONG : CEA_PRESS_SHORT;
        }
    }
    return CEA_PRESS_NONE;
}

void HardwareKeyTracker::Reset() {
    active_.clear();
}

/* ---- TouchZoneRecognizer ---- */

TouchZoneRecognizer::TouchZoneRecognizer(cea_i32 screen_w,
                                         cea_i32 screen_h,
                                         cea_u32 dbl_tap_ms,
                                         cea_u32 long_press_ms)
    : screen_w_(screen_w > 0 ? screen_w : 240),
      screen_h_(screen_h > 0 ? screen_h : 320),
      margin_pct_(25),
      dbl_tap_ms_(dbl_tap_ms),
      long_press_ms_(long_press_ms),
      is_down_(false),
      down_corner_(-1),
      down_tick_(0),
      has_pending_tap_(false),
      pending_corner_(-1),
      pending_tick_(0) {}

void TouchZoneRecognizer::SetScreenSize(cea_i32 w, cea_i32 h) {
    if (w > 0) screen_w_ = w;
    if (h > 0) screen_h_ = h;
}

void TouchZoneRecognizer::SetZoneMarginPercent(cea_i32 pct) {
    if (pct >= 10 && pct <= 45) {
        margin_pct_ = pct;
    }
}

int TouchZoneRecognizer::HitTestCorner(cea_i32 x, cea_i32 y) const {
    cea_i32 mx = (screen_w_ * margin_pct_) / 100;
    cea_i32 my = (screen_h_ * margin_pct_) / 100;
    bool left = (x >= 0 && x < mx);
    bool right = (x >= screen_w_ - mx && x < screen_w_);
    bool top = (y >= 0 && y < my);
    bool bottom = (y >= screen_h_ - my && y < screen_h_);

    if (left && top) return 0;     /* TL */
    if (right && top) return 1;    /* TR */
    if (left && bottom) return 2;  /* BL */
    if (right && bottom) return 3; /* BR */
    return -1;
}

CeaTouchGesture TouchZoneRecognizer::MakeGesture(int corner, int kind) {
    /* kind: 0=tap, 1=dbl, 2=long */
    if (corner < 0 || corner > 3 || kind < 0 || kind > 2) {
        return CEA_GESTURE_NONE;
    }
    return (CeaTouchGesture)(CEA_GESTURE_TL_TAP + corner * 3 + kind);
}

void TouchZoneRecognizer::OnTouchDown(cea_i32 x, cea_i32 y, cea_u32 tick_ms) {
    is_down_ = true;
    down_corner_ = HitTestCorner(x, y);
    down_tick_ = tick_ms;
}

CeaTouchGesture TouchZoneRecognizer::OnTouchUp(cea_i32 x, cea_i32 y, cea_u32 tick_ms) {
    if (!is_down_) {
        return CEA_GESTURE_NONE;
    }
    is_down_ = false;
    int up_corner = HitTestCorner(x, y);
    if (down_corner_ < 0 || up_corner != down_corner_) {
        return CEA_GESTURE_NONE;
    }
    cea_u32 held = tick_ms - down_tick_;
    if (held >= long_press_ms_) {
        has_pending_tap_ = false;
        return MakeGesture(down_corner_, 2);
    }
    if (has_pending_tap_ &&
        pending_corner_ == down_corner_ &&
        (tick_ms - pending_tick_) <= dbl_tap_ms_) {
        has_pending_tap_ = false;
        return MakeGesture(down_corner_, 1);
    }
    has_pending_tap_ = true;
    pending_corner_ = down_corner_;
    pending_tick_ = tick_ms;
    return CEA_GESTURE_NONE;
}

CeaTouchGesture TouchZoneRecognizer::PollPendingTap(cea_u32 tick_ms) {
    if (has_pending_tap_ && (tick_ms - pending_tick_) > dbl_tap_ms_) {
        has_pending_tap_ = false;
        return MakeGesture(pending_corner_, 0);
    }
    return CEA_GESTURE_NONE;
}

/* ---- InputRouter ---- */

InputRouter::InputRouter()
    : sticky_mods_(CEA_MOD_NONE),
      sticky_expire_tick_(0),
      has_sticky_expire_(false) {}

void InputRouter::ClearBindings() {
    bindings_.clear();
}

void InputRouter::AddBinding(const CeaKeyBinding& binding) {
    bindings_.push_back(binding);
}

static CeaKeyBinding MakeBinding(const char* trigger,
                                 cea_u32 mods,
                                 CeaCommandId cmd,
                                 bool keep,
                                 cea_u32 rel_ms) {
    CeaKeyBinding b;
    b.trigger = trigger;
    b.modifiers = mods;
    b.command = cmd;
    b.keep_modifiers = keep;
    b.release_ms = rel_ms;
    return b;
}

void InputRouter::LoadDefaults() {
    ClearBindings();
    AddBinding(MakeBinding("VK_F1",    CEA_MOD_NONE,  CEA_CMD_READ_FOCUS,          false, 0));
    AddBinding(MakeBinding("VK_F2",    CEA_MOD_NONE,  CEA_CMD_READ_TITLE,          false, 0));
    AddBinding(MakeBinding("VK_F3",    CEA_MOD_NONE,  CEA_CMD_READ_SCREEN,         false, 0));
    AddBinding(MakeBinding("VK_F4",    CEA_MOD_NONE,  CEA_CMD_STOP_SPEECH,         false, 0));
    AddBinding(MakeBinding("TL_TAP",   CEA_MOD_NONE,  CEA_CMD_READ_TIME,           false, 0));
    AddBinding(MakeBinding("TR_TAP",   CEA_MOD_NONE,  CEA_CMD_READ_STATUS,         false, 0));
    AddBinding(MakeBinding("BL_TAP",   CEA_MOD_NONE,  CEA_CMD_REPEAT_LAST,         false, 0));
    AddBinding(MakeBinding("BR_TAP",   CEA_MOD_NONE,  CEA_CMD_STOP_SPEECH,         false, 0));
    AddBinding(MakeBinding("TL_DBL",   CEA_MOD_NONE,  CEA_CMD_GOTO_MENU,           false, 0));
    AddBinding(MakeBinding("TR_DBL",   CEA_MOD_NONE,  CEA_CMD_GOTO_TASKBAR,        false, 0));
    AddBinding(MakeBinding("BL_DBL",   CEA_MOD_NONE,  CEA_CMD_REVIEW_TOGGLE,       false, 0));
    AddBinding(MakeBinding("BR_DBL",   CEA_MOD_NONE,  CEA_CMD_TOGGLE_STYLUS_MODE,  false, 0));
    AddBinding(MakeBinding("TL_TAP",   CEA_MOD_SHIFT, CEA_CMD_RATE_UP,             true,  5000));
    AddBinding(MakeBinding("BR_TAP",   CEA_MOD_SHIFT, CEA_CMD_RATE_DOWN,           true,  5000));
    AddBinding(MakeBinding("TL_DBL",   CEA_MOD_SHIFT, CEA_CMD_VOLUME_UP,           true,  5000));
    AddBinding(MakeBinding("BR_DBL",   CEA_MOD_SHIFT, CEA_CMD_VOLUME_DOWN,         true,  5000));
    AddBinding(MakeBinding("BL_TAP",   CEA_MOD_CTRL,  CEA_CMD_SPELL_LAST,          false, 0));
    AddBinding(MakeBinding("BL_LONG",  CEA_MOD_CTRL,  CEA_CMD_SPELL_PHONETIC,      false, 0));
    AddBinding(MakeBinding("TR_TAP",   CEA_MOD_CTRL,  CEA_CMD_READ_SCREEN,         false, 0));
    AddBinding(MakeBinding("VK_UP",    CEA_MOD_CTRL,  CEA_CMD_REVIEW_UP,           true,  5000));
    AddBinding(MakeBinding("VK_DOWN",  CEA_MOD_CTRL,  CEA_CMD_REVIEW_DOWN,         true,  5000));
    AddBinding(MakeBinding("VK_LEFT",  CEA_MOD_CTRL,  CEA_CMD_REVIEW_PREV_WORD,    true,  5000));
    AddBinding(MakeBinding("VK_RIGHT", CEA_MOD_CTRL,  CEA_CMD_REVIEW_NEXT_WORD,    true,  5000));
}

bool InputRouter::LoadKeymapIniText(const char* text) {
    if (text == 0) {
        return false;
    }
    std::string data(text);
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) {
            nl = data.size();
        }
        std::string line = TrimAscii(data.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string lhs = TrimAscii(line.substr(0, eq));
        std::string rhs = TrimAscii(line.substr(eq + 1));

        /* Parse optional keep/timeout suffix on RHS: CMD[:keep[:ms]] */
        std::string cmd_name = rhs;
        bool keep = false;
        cea_u32 rel_ms = 0;
        size_t c1 = rhs.find(':');
        if (c1 != std::string::npos) {
            cmd_name = TrimAscii(rhs.substr(0, c1));
            std::string opt = rhs.substr(c1 + 1);
            size_t c2 = opt.find(':');
            std::string flag = TrimAscii(c2 == std::string::npos ? opt : opt.substr(0, c2));
            if (cea_stricmp(flag.c_str(), "keep") == 0) {
                keep = true;
                rel_ms = 5000U;
                if (c2 != std::string::npos) {
                    int parsed = 0;
                    sscanf(opt.substr(c2 + 1).c_str(), "%d", &parsed);
                    if (parsed > 0) {
                        rel_ms = (cea_u32)parsed;
                    }
                }
            }
        }

        CeaCommandId cmd = CommandFromName(cmd_name.c_str());
        if (cmd == CEA_CMD_NONE) {
            continue;
        }

        /* Parse modifiers on LHS: CTRL+SHIFT+TL_TAP */
        cea_u32 mods = CEA_MOD_NONE;
        std::string trigger;
        size_t p = 0;
        for (;;) {
            size_t plus = lhs.find('+', p);
            std::string tok = TrimAscii(plus == std::string::npos ? lhs.substr(p) : lhs.substr(p, plus - p));
            if (cea_stricmp(tok.c_str(), "CTRL") == 0) {
                mods |= CEA_MOD_CTRL;
            } else if (cea_stricmp(tok.c_str(), "ALT") == 0) {
                mods |= CEA_MOD_ALT;
            } else if (cea_stricmp(tok.c_str(), "SHIFT") == 0) {
                mods |= CEA_MOD_SHIFT;
            } else if (cea_stricmp(tok.c_str(), "WIN") == 0) {
                mods |= CEA_MOD_WIN;
            } else {
                trigger = tok;
            }
            if (plus == std::string::npos) {
                break;
            }
            p = plus + 1;
        }

        if (!trigger.empty()) {
            AddBinding(MakeBinding(trigger.c_str(), mods, cmd, keep, rel_ms));
        }
    }
    return true;
}

bool InputRouter::LoadKeymapIniFile(const char* path) {
    if (path == 0) {
        return false;
    }
    FILE* f = fopen(path, "rb");
    if (f == 0) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 256 * 1024) {
        fclose(f);
        return false;
    }
    std::string buf((size_t)sz, '\0');
    size_t got = fread(&buf[0], 1, (size_t)sz, f);
    fclose(f);
    buf.resize(got);
    return LoadKeymapIniText(buf.c_str());
}

void InputRouter::ExpireModifiersIfNeeded(cea_u32 tick_ms) {
    if (has_sticky_expire_ && (cea_i32)(tick_ms - sticky_expire_tick_) >= 0) {
        sticky_mods_ = CEA_MOD_NONE;
        has_sticky_expire_ = false;
    }
}

void InputRouter::ApplyModifierPolicy(const CeaKeyBinding& b, cea_u32 tick_ms) {
    if (b.command == CEA_CMD_MOD_CTRL) {
        ToggleStickyModifier(CEA_MOD_CTRL, tick_ms);
        return;
    }
    if (b.command == CEA_CMD_MOD_ALT) {
        ToggleStickyModifier(CEA_MOD_ALT, tick_ms);
        return;
    }
    if (b.command == CEA_CMD_MOD_SHIFT) {
        ToggleStickyModifier(CEA_MOD_SHIFT, tick_ms);
        return;
    }
    if (b.keep_modifiers && b.release_ms > 0) {
        if (sticky_mods_ != CEA_MOD_NONE) {
            sticky_expire_tick_ = tick_ms + b.release_ms;
            has_sticky_expire_ = true;
        }
    } else {
        sticky_mods_ = CEA_MOD_NONE;
        has_sticky_expire_ = false;
    }
}

CeaCommandId InputRouter::ResolveKey(const std::string& trigger,
                                     cea_u32 explicit_mods,
                                     cea_u32 tick_ms) {
    ExpireModifiersIfNeeded(tick_ms);
    cea_u32 mods = explicit_mods | sticky_mods_;

    for (size_t i = 0; i < bindings_.size(); ++i) {
        const CeaKeyBinding& b = bindings_[i];
        if (b.modifiers == mods && cea_stricmp(b.trigger.c_str(), trigger.c_str()) == 0) {
            ApplyModifierPolicy(b, tick_ms);
            return b.command;
        }
    }
    return CEA_CMD_NONE;
}

CeaCommandId InputRouter::ResolveGesture(CeaTouchGesture gesture, cea_u32 tick_ms) {
    if (gesture == CEA_GESTURE_NONE) {
        return CEA_CMD_NONE;
    }
    return ResolveKey(GestureToName(gesture), CEA_MOD_NONE, tick_ms);
}

void InputRouter::ToggleStickyModifier(cea_u32 mod_flag, cea_u32 tick_ms) {
    CEA_UNUSED(tick_ms);
    if ((sticky_mods_ & mod_flag) != 0) {
        sticky_mods_ &= ~mod_flag;
    } else {
        sticky_mods_ |= mod_flag;
    }
    has_sticky_expire_ = false;
}

cea_u32 InputRouter::GetActiveModifiers(cea_u32 tick_ms) {
    ExpireModifiersIfNeeded(tick_ms);
    return sticky_mods_;
}

void InputRouter::ClearModifiers() {
    sticky_mods_ = CEA_MOD_NONE;
    has_sticky_expire_ = false;
}

CeaCommandId InputRouter::CommandFromName(const char* name) {
    if (name == 0) {
        return CEA_CMD_NONE;
    }
    for (size_t i = 0; i < CEA_ARRAY_COUNT(kCmdMap); ++i) {
        if (cea_stricmp(kCmdMap[i].name, name) == 0) {
            return kCmdMap[i].cmd;
        }
    }
    return CEA_CMD_NONE;
}

const char* InputRouter::CommandToName(CeaCommandId cmd) {
    for (size_t i = 0; i < CEA_ARRAY_COUNT(kCmdMap); ++i) {
        if (kCmdMap[i].cmd == cmd) {
            return kCmdMap[i].name;
        }
    }
    return "NONE";
}

const char* InputRouter::GestureToName(CeaTouchGesture gesture) {
    switch (gesture) {
        case CEA_GESTURE_TL_TAP:  return "TL_TAP";
        case CEA_GESTURE_TL_DBL:  return "TL_DBL";
        case CEA_GESTURE_TL_LONG: return "TL_LONG";
        case CEA_GESTURE_TR_TAP:  return "TR_TAP";
        case CEA_GESTURE_TR_DBL:  return "TR_DBL";
        case CEA_GESTURE_TR_LONG: return "TR_LONG";
        case CEA_GESTURE_BL_TAP:  return "BL_TAP";
        case CEA_GESTURE_BL_DBL:  return "BL_DBL";
        case CEA_GESTURE_BL_LONG: return "BL_LONG";
        case CEA_GESTURE_BR_TAP:  return "BR_TAP";
        case CEA_GESTURE_BR_DBL:  return "BR_DBL";
        case CEA_GESTURE_BR_LONG: return "BR_LONG";
        default:                  return "NONE";
    }
}

} /* namespace cea */
