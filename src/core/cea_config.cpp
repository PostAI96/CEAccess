#include "cea/cea_config.h"
#include "cea/cea_string.h"
#include <stdio.h>
#include <stdlib.h>

namespace cea {

static std::string TrimConfigStr(const std::string& s) {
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

static bool ParseIntRange(const std::string& val, cea_i32 min_v, cea_i32 max_v, cea_i32* out) {
    char* endp = 0;
    long v = strtol(val.c_str(), &endp, 10);
    if (endp == val.c_str()) {
        return false;
    }
    if (v < min_v) v = min_v;
    if (v > max_v) v = max_v;
    *out = (cea_i32)v;
    return true;
}

CeaConfig::CeaConfig() {
    ResetDefaults();
}

void CeaConfig::ResetDefaults() {
    safe_mode_only = false;
    key_echo = CEA_ECHO_WORDS;
    punctuation_level = CEA_PUNCT_SOME;
    long_press_ms = 500U;
    double_tap_ms = 350U;
    zone_margin_pct = 25;
    tts_backend = "espeak-ng";
    tts_rate = 50;
    tts_volume = 80;
    tts_pitch = 50;
    max_failed_boots = 2U;
}

bool CeaConfig::LoadFromIniText(const char* text) {
    if (text == 0) {
        return false;
    }
    std::string data(text);
    std::string section;
    size_t pos = 0;

    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) {
            nl = data.size();
        }
        std::string line = TrimConfigStr(data.substr(pos, nl - pos));
        pos = nl + 1;

        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        if (line[0] == '[') {
            size_t close = line.find(']');
            if (close != std::string::npos) {
                section = TrimConfigStr(line.substr(1, close - 1));
            }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = TrimConfigStr(line.substr(0, eq));
        std::string val = TrimConfigStr(line.substr(eq + 1));

        if (cea_stricmp(section.c_str(), "general") == 0) {
            if (cea_stricmp(key.c_str(), "safe_mode") == 0) {
                safe_mode_only = (cea_stricmp(val.c_str(), "on") == 0 ||
                                  cea_stricmp(val.c_str(), "true") == 0 ||
                                  cea_stricmp(val.c_str(), "1") == 0);
            } else if (cea_stricmp(key.c_str(), "key_echo") == 0) {
                if (cea_stricmp(val.c_str(), "off") == 0) key_echo = CEA_ECHO_OFF;
                else if (cea_stricmp(val.c_str(), "chars") == 0) key_echo = CEA_ECHO_CHARS;
                else if (cea_stricmp(val.c_str(), "words") == 0) key_echo = CEA_ECHO_WORDS;
                else if (cea_stricmp(val.c_str(), "both") == 0) key_echo = CEA_ECHO_BOTH;
            } else if (cea_stricmp(key.c_str(), "punctuation") == 0) {
                if (cea_stricmp(val.c_str(), "none") == 0) punctuation_level = CEA_PUNCT_NONE;
                else if (cea_stricmp(val.c_str(), "some") == 0) punctuation_level = CEA_PUNCT_SOME;
                else if (cea_stricmp(val.c_str(), "most") == 0) punctuation_level = CEA_PUNCT_MOST;
                else if (cea_stricmp(val.c_str(), "all") == 0) punctuation_level = CEA_PUNCT_ALL;
            } else if (cea_stricmp(key.c_str(), "long_press_ms") == 0) {
                cea_i32 tmp = 500;
                if (ParseIntRange(val, 150, 3000, &tmp)) long_press_ms = (cea_u32)tmp;
            } else if (cea_stricmp(key.c_str(), "double_tap_ms") == 0) {
                cea_i32 tmp = 350;
                if (ParseIntRange(val, 100, 1500, &tmp)) double_tap_ms = (cea_u32)tmp;
            } else if (cea_stricmp(key.c_str(), "zone_margin_pct") == 0) {
                cea_i32 tmp = 25;
                if (ParseIntRange(val, 10, 45, &tmp)) zone_margin_pct = tmp;
            }
        } else if (cea_stricmp(section.c_str(), "tts") == 0) {
            if (cea_stricmp(key.c_str(), "backend") == 0) {
                if (!val.empty()) tts_backend = val;
            } else if (cea_stricmp(key.c_str(), "rate") == 0) {
                ParseIntRange(val, 0, 100, &tts_rate);
            } else if (cea_stricmp(key.c_str(), "volume") == 0) {
                ParseIntRange(val, 0, 100, &tts_volume);
            } else if (cea_stricmp(key.c_str(), "pitch") == 0) {
                ParseIntRange(val, 0, 100, &tts_pitch);
            }
        } else if (cea_stricmp(section.c_str(), "watchdog") == 0) {
            if (cea_stricmp(key.c_str(), "max_failed_boots") == 0) {
                cea_i32 tmp = 2;
                if (ParseIntRange(val, 1, 10, &tmp)) max_failed_boots = (cea_u32)tmp;
            }
        }
    }
    return true;
}

bool CeaConfig::LoadFromIniFile(const char* path) {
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
    return LoadFromIniText(buf.c_str());
}

} /* namespace cea */
