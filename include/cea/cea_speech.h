#ifndef CEA_SPEECH_H
#define CEA_SPEECH_H

/*
 * Speech text normalization, user dictionary, punctuation expansion,
 * phonetic spelling, priority queue, and utterance history.
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"
#include <vector>

#define CEA_SPEECH_HISTORY_CAPACITY 16U

#ifdef __cplusplus

namespace cea {

enum CeaPunctuationLevel {
    CEA_PUNCT_NONE = 0,
    CEA_PUNCT_SOME = 1,
    CEA_PUNCT_MOST = 2,
    CEA_PUNCT_ALL  = 3
};

enum CeaSpeechPriority {
    CEA_PRIO_LOW    = 0,
    CEA_PRIO_NORMAL = 1,
    CEA_PRIO_HIGH   = 2
};

struct CeaUserDictEntry {
    WString key;
    WString value;
};

class CeaUserDict {
public:
    void Clear();
    bool LoadFromUtf8Text(const char* text);
    bool LoadFromFile(const char* path);
    void AddEntry(const WString& key, const WString& value);
    WString Apply(const WString& input) const;
    size_t Size() const;

private:
    std::vector<CeaUserDictEntry> entries_;
};

class TextNormalizer {
public:
    TextNormalizer();

    void SetPunctuationLevel(CeaPunctuationLevel level);
    CeaPunctuationLevel GetPunctuationLevel() const;
    CeaUserDict& UserDict();
    const CeaUserDict& UserDict() const;

    WString Normalize(const WString& input) const;
    WString SpellChars(const WString& input) const;
    WString SpellPhonetic(const WString& input) const;

    static const char* PhoneticWordForAscii(char ch);
    static const char* PunctuationName(cea_wch ch, CeaPunctuationLevel level);

private:
    CeaPunctuationLevel punct_level_;
    CeaUserDict dict_;
};

struct CeaQueuedUtterance {
    WString text;
    CeaSpeechPriority priority;
    cea_u32 flags;
    cea_u32 mark_id;
};

class CeaSpeechSink {
public:
    virtual ~CeaSpeechSink() {}
    virtual bool SendSpeak(const WString& text, cea_u32 flags, cea_u32 mark_id) = 0;
    virtual void SendStop() = 0;
    virtual void SendSetRate(cea_i32 rate) = 0;
    virtual void SendSetVolume(cea_i32 volume) = 0;
    virtual void SendSetPitch(cea_i32 pitch) = 0;
};

class SpeechQueue {
public:
    SpeechQueue(CeaSpeechSink* sink, TextNormalizer* normalizer);

    cea_u32 Speak(const WString& text,
                  bool interrupt = true,
                  CeaSpeechPriority priority = CEA_PRIO_NORMAL,
                  cea_u32 flags = 0);
    void Stop();
    void FlushNext();
    void OnUtteranceFinished(cea_u32 mark_id);

    cea_u32 RepeatLast();
    cea_u32 SpellLast();
    cea_u32 SpellLastPhonetic();

    WString GetLastSpoken() const;
    WString GetHistoryItem(size_t index_from_latest) const;
    size_t GetHistoryCount() const;
    size_t GetPendingCount() const;

    void SetMute(bool mute);
    bool IsMuted() const;

    void SetRate(cea_i32 rate);
    cea_i32 GetRate() const;
    void AdjustRate(cea_i32 delta);

    void SetVolume(cea_i32 vol);
    cea_i32 GetVolume() const;
    void AdjustVolume(cea_i32 delta);

    void SetPitch(cea_i32 pitch);
    cea_i32 GetPitch() const;
    void AdjustPitch(cea_i32 delta);

private:
    void RecordHistory(const WString& raw_text);

    CeaSpeechSink* sink_;
    TextNormalizer* normalizer_;
    std::vector<CeaQueuedUtterance> pending_;
    std::vector<WString> history_;
    cea_u32 next_mark_id_;
    bool is_speaking_;
    bool muted_;
    cea_i32 rate_;
    cea_i32 volume_;
    cea_i32 pitch_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_SPEECH_H */
