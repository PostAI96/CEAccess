#ifndef CEA_CONFIG_H
#define CEA_CONFIG_H

/*
 * Portable INI configuration loader for config/ceaccess.ini.
 */

#include "cea/cea_types.h"
#include "cea/cea_speech.h"
#include <string>

#ifdef __cplusplus

namespace cea {

enum CeaKeyEchoMode {
    CEA_ECHO_OFF   = 0,
    CEA_ECHO_CHARS = 1,
    CEA_ECHO_WORDS = 2,
    CEA_ECHO_BOTH  = 3
};

struct CeaConfig {
    bool safe_mode_only;
    CeaKeyEchoMode key_echo;
    CeaPunctuationLevel punctuation_level;
    cea_u32 long_press_ms;
    cea_u32 double_tap_ms;
    cea_i32 zone_margin_pct;

    std::string tts_backend;
    cea_i32 tts_rate;
    cea_i32 tts_volume;
    cea_i32 tts_pitch;

    cea_u32 max_failed_boots;

    CeaConfig();

    void ResetDefaults();
    bool LoadFromIniText(const char* text);
    bool LoadFromIniFile(const char* path);
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_CONFIG_H */
