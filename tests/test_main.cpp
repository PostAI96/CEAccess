#include "cea/cea_types.h"
#include "cea/cea_string.h"
#include "cea/cea_ipc.h"
#include "cea/cea_watchdog.h"
#include "cea/cea_speech.h"
#include "cea/cea_input.h"
#include "cea/cea_osm.h"
#include "cea/cea_text_nav.h"
#include "cea/cea_ui.h"
#include "cea/cea_tts_proto.h"
#include "cea/cea_pal.h"
#include "cea/cea_config.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int g_passed = 0;
static int g_failed = 0;

#define EXPECT_TRUE(expr) do { \
    if (expr) { \
        ++g_passed; \
    } else { \
        ++g_failed; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

#define EXPECT_EQ_I(a, b) do { \
    long _a = (long)(a); \
    long _b = (long)(b); \
    if (_a == _b) { \
        ++g_passed; \
    } else { \
        ++g_failed; \
        fprintf(stderr, "FAIL [%s:%d]: %s (%ld) != %s (%ld)\n", __FILE__, __LINE__, #a, _a, #b, _b); \
    } \
} while (0)

#define EXPECT_EQ_S(a, b) do { \
    std::string _sa = (a); \
    std::string _sb = (b); \
    if (_sa == _sb) { \
        ++g_passed; \
    } else { \
        ++g_failed; \
        fprintf(stderr, "FAIL [%s:%d]: \"%s\" != \"%s\"\n", __FILE__, __LINE__, _sa.c_str(), _sb.c_str()); \
    } \
} while (0)

/* ---- Test 1: cea_string ---- */
static void test_strings() {
    cea::WString a = cea::wfrom_ascii("Hello World");
    EXPECT_EQ_I(a.size(), 11);
    EXPECT_EQ_S(cea::wto_utf8(a), "Hello World");
    EXPECT_TRUE(cea::wequals_icase(a, cea::wfrom_ascii("hello world")));

    /* UTF-8 multi-byte round-trip (e-acute + CJK + emoji surrogate pair) */
    const char* utf8 = "caf\xC3\xA9 \xE4\xB8\xAD \xF0\x9F\x98\x80";
    cea::WString w = cea::wfrom_utf8(utf8);
    EXPECT_EQ_S(cea::wto_utf8(w), utf8);

    cea_wch buf[32];
    cea_wcpy(buf, 32, cea::wfrom_ascii("  abc  ").c_str());
    cea_wtrim(buf);
    EXPECT_EQ_S(cea::wto_utf8(buf), "abc");
    EXPECT_TRUE(cea_wstr(cea::wfrom_ascii("Windows Mobile").c_str(),
                         cea::wfrom_ascii("Mobile").c_str()) != 0);
    EXPECT_EQ_S(cea::wto_utf8(cea::wi32(-42)), "-42");
}

/* ---- Test 2: CeaRingBuffer ---- */
static void test_ring_buffer() {
    cea_u8 storage[512];
    CeaRingBuffer rb;
    CeaRingBuffer reader;
    EXPECT_TRUE(cea_ring_init(&rb, storage, sizeof(storage)));
    EXPECT_TRUE(cea_ring_attach(&reader, storage, sizeof(storage)));
    EXPECT_TRUE(cea_ring_is_empty(&reader));

    /* Write and wrap multiple variable-length records */
    for (int i = 0; i < 40; ++i) {
        cea::WString msg = cea::wfrom_ascii("Item ");
        msg.append(cea::wi32(i));
        CeaOsmEventHeader wh;
        memset(&wh, 0, sizeof(wh));
        wh.type = (cea_u16)CEA_OSM_EVT_TEXT_OUT;
        wh.payload_bytes = (cea_u32)(msg.size() * sizeof(cea_wch));
        wh.hwnd = (cea_u32)(100 + i);
        EXPECT_TRUE(cea_ring_write(&rb, &wh, msg.c_str()));

        CeaOsmEventHeader rh;
        cea_wch rbuf[64];
        size_t rbytes = 0;
        EXPECT_TRUE(cea_ring_read(&reader, &rh, rbuf, sizeof(rbuf), &rbytes));
        EXPECT_EQ_I(rh.hwnd, 100 + i);
        EXPECT_EQ_I(rbytes, wh.payload_bytes);
        cea::WString got(rbuf, rbytes / sizeof(cea_wch));
        EXPECT_EQ_S(cea::wto_utf8(got), cea::wto_utf8(msg));
    }
    EXPECT_TRUE(cea_ring_is_empty(&reader));
    EXPECT_EQ_I(cea_ring_dropped_count(&rb), 0);
}

/* ---- Test 3: BootWatchdog ---- */
static void test_watchdog() {
    cea::MemoryWatchdogStore store;
    cea::BootWatchdog wd(&store, 2);

    EXPECT_TRUE(wd.ShouldEnableHooks());
    EXPECT_TRUE(wd.OnDriverBootAttempt()); /* 1st unconfirmed boot */
    EXPECT_EQ_I(wd.GetFailedBoots(), 1);
    wd.OnShellBootConfirmed();
    EXPECT_EQ_I(wd.GetFailedBoots(), 0);
    EXPECT_TRUE(wd.ShouldEnableHooks());

    /* Simulate 2 consecutive crash boots */
    EXPECT_TRUE(wd.OnDriverBootAttempt());  /* fail count -> 1 */
    EXPECT_TRUE(!wd.OnDriverBootAttempt()); /* fail count -> 2, locks! */
    EXPECT_TRUE(wd.IsSafeLocked());
    EXPECT_TRUE(!wd.ShouldEnableHooks());
    EXPECT_TRUE(!wd.OnDriverBootAttempt()); /* stays locked */

    wd.ResetSafeLock();
    EXPECT_TRUE(!wd.IsSafeLocked());
    EXPECT_TRUE(wd.ShouldEnableHooks());
}

/* ---- Test 4: TextNormalizer & SpeechQueue ---- */
class RecordingSpeechSink : public cea::CeaSpeechSink {
public:
    RecordingSpeechSink() : stops(0), last_rate(-1), last_vol(-1), last_pitch(-1) {}

    virtual bool SendSpeak(const cea::WString& text, cea_u32 flags, cea_u32 mark_id) {
        spoken.push_back(cea::wto_utf8(text));
        marks.push_back(mark_id);
        flags_list.push_back(flags);
        return true;
    }
    virtual void SendStop() { ++stops; }
    virtual void SendSetRate(cea_i32 rate) { last_rate = rate; }
    virtual void SendSetVolume(cea_i32 volume) { last_vol = volume; }
    virtual void SendSetPitch(cea_i32 pitch) { last_pitch = pitch; }

    std::vector<std::string> spoken;
    std::vector<cea_u32> marks;
    std::vector<cea_u32> flags_list;
    int stops;
    cea_i32 last_rate;
    cea_i32 last_vol;
    cea_i32 last_pitch;
};

static void test_speech() {
    cea::TextNormalizer norm;
    EXPECT_TRUE(norm.UserDict().LoadFromUtf8Text("# comment\nWM=Windows Mobile\nTTS=T T S\n"));
    norm.SetPunctuationLevel(cea::CEA_PUNCT_SOME);
    EXPECT_EQ_S(cea::wto_utf8(norm.Normalize(cea::wfrom_ascii("WM user@host"))),
                "Windows Mobile user at host");
    EXPECT_EQ_S(cea::wto_utf8(norm.SpellChars(cea::wfrom_ascii("A B"))), "A space B");
    EXPECT_EQ_S(cea::wto_utf8(norm.SpellPhonetic(cea::wfrom_ascii("CE"))), "charlie echo");

    RecordingSpeechSink sink;
    cea::SpeechQueue q(&sink, &norm);
    cea_u32 m1 = q.Speak(cea::wfrom_ascii("first"), false, cea::CEA_PRIO_LOW);
    cea_u32 m2 = q.Speak(cea::wfrom_ascii("second"), false, cea::CEA_PRIO_NORMAL);
    cea_u32 m3 = q.Speak(cea::wfrom_ascii("urgent"), false, cea::CEA_PRIO_HIGH);
    EXPECT_EQ_I(sink.spoken.size(), 1); /* first started immediately */
    EXPECT_EQ_S(sink.spoken[0], "first");
    q.OnUtteranceFinished(m1);
    EXPECT_EQ_S(sink.spoken[1], "urgent"); /* high priority jumped queue */
    q.OnUtteranceFinished(m3);
    EXPECT_EQ_S(sink.spoken[2], "second");
    q.OnUtteranceFinished(m2);
    EXPECT_EQ_I(q.GetPendingCount(), 0);

    q.RepeatLast();
    EXPECT_EQ_S(sink.spoken.back(), "urgent");
    q.SpellLastPhonetic();
    EXPECT_TRUE(sink.spoken.back().find("uniform") != std::string::npos);

    q.AdjustRate(15);
    EXPECT_EQ_I(q.GetRate(), 65);
    EXPECT_EQ_I(sink.last_rate, 65);
    q.SetMute(true);
    size_t before = sink.spoken.size();
    q.Speak(cea::wfrom_ascii("silenced"));
    EXPECT_EQ_I(sink.spoken.size(), before);
}

/* ---- Test 5: InputRouter, HardwareKeyTracker, TouchZoneRecognizer ---- */
static void test_input() {
    cea::HardwareKeyTracker hk(500);
    hk.OnKeyDown(0x75, 1000);
    EXPECT_EQ_I(hk.OnKeyUp(0x75, 1200), cea::CEA_PRESS_SHORT);
    hk.OnKeyDown(0x75, 2000);
    EXPECT_EQ_I(hk.OnKeyUp(0x75, 2600), cea::CEA_PRESS_LONG);

    cea::TouchZoneRecognizer tz(240, 320, 300, 500);
    EXPECT_EQ_I(tz.HitTestCorner(10, 10), 0);   /* TL */
    EXPECT_EQ_I(tz.HitTestCorner(230, 10), 1);  /* TR */
    EXPECT_EQ_I(tz.HitTestCorner(10, 310), 2);  /* BL */
    EXPECT_EQ_I(tz.HitTestCorner(230, 310), 3); /* BR */
    EXPECT_EQ_I(tz.HitTestCorner(120, 160), -1);

    /* Single tap resolves after double-tap timeout */
    tz.OnTouchDown(10, 10, 100);
    EXPECT_EQ_I(tz.OnTouchUp(10, 10, 150), cea::CEA_GESTURE_NONE);
    EXPECT_EQ_I(tz.PollPendingTap(250), cea::CEA_GESTURE_NONE);
    EXPECT_EQ_I(tz.PollPendingTap(500), cea::CEA_GESTURE_TL_TAP);

    /* Double tap resolves immediately on second up */
    tz.OnTouchDown(230, 310, 1000);
    EXPECT_EQ_I(tz.OnTouchUp(230, 310, 1050), cea::CEA_GESTURE_NONE);
    tz.OnTouchDown(230, 310, 1150);
    EXPECT_EQ_I(tz.OnTouchUp(230, 310, 1200), cea::CEA_GESTURE_BR_DBL);

    /* Long press */
    tz.OnTouchDown(10, 310, 2000);
    EXPECT_EQ_I(tz.OnTouchUp(10, 310, 2600), cea::CEA_GESTURE_BL_LONG);

    /* InputRouter + sticky modifiers + INI parsing */
    cea::InputRouter router;
    EXPECT_TRUE(router.LoadKeymapIniText(
        "TL_TAP = READ_TIME\n"
        "SHIFT+TL_TAP = RATE_UP:keep:2000\n"
        "BR_TAP = STOP_SPEECH\n"));
    EXPECT_EQ_I(router.ResolveGesture(cea::CEA_GESTURE_TL_TAP, 100), cea::CEA_CMD_READ_TIME);
    router.ToggleStickyModifier(cea::CEA_MOD_SHIFT, 200);
    EXPECT_EQ_I(router.ResolveGesture(cea::CEA_GESTURE_TL_TAP, 300), cea::CEA_CMD_RATE_UP);
    /* Modifier stays active for keep window */
    EXPECT_EQ_I(router.GetActiveModifiers(1000), cea::CEA_MOD_SHIFT);
    /* Expires after timeout */
    EXPECT_EQ_I(router.GetActiveModifiers(2500), cea::CEA_MOD_NONE);
}

/* ---- Test 6: OsmModel & ReviewCursor ---- */
static void test_osm() {
    cea::OsmModel osm;
    osm.RegisterMemoryDC(50, true);

    CeaRect r1 = {10, 10, 60, 24};
    CeaRect r2 = {70, 12, 120, 26};
    CeaRect r3 = {10, 40, 90, 54};
    osm.OnTextOut(1, 50, r1, cea::wfrom_ascii("Hello"));
    osm.OnTextOut(1, 50, r2, cea::wfrom_ascii("World"));
    osm.OnTextOut(1, 50, r3, cea::wfrom_ascii("LineTwo"));
    EXPECT_EQ_I(osm.GetScreenRunCount(), 0); /* still in memory DC */

    /* BitBlt transfers memory DC runs onto screen surface offset by (+0, +100) */
    CeaRect dst = {0, 100, 200, 200};
    CeaPoint src_orig = {0, 0};
    osm.OnBitBlt(1, 0, dst, 50, src_orig);
    EXPECT_EQ_I(osm.GetScreenRunCount(), 3);

    /* Clear top line on screen */
    CeaRect clear_top = {0, 100, 200, 130};
    osm.OnClearRect(0, clear_top);
    EXPECT_EQ_I(osm.GetScreenRunCount(), 1);

    /* Add another line above for ReviewCursor ordering check */
    CeaRect top_new = {5, 10, 100, 24};
    osm.OnTextOut(1, 0, top_new, cea::wfrom_ascii("Alpha Beta"));

    CeaRect all = {0, 0, 240, 320};
    cea::ReviewCursor rc(&osm);
    rc.Refresh(all, 1);
    EXPECT_EQ_I(rc.GetLineCount(), 2);
    EXPECT_EQ_S(cea::wto_utf8(rc.GetCurrentLine()), "Alpha Beta");
    EXPECT_EQ_S(cea::wto_utf8(rc.GetCurrentWord()), "Alpha");
    EXPECT_TRUE(rc.MoveNextWord());
    EXPECT_EQ_S(cea::wto_utf8(rc.GetCurrentWord()), "Beta");
    EXPECT_TRUE(rc.MoveLineDown());
    EXPECT_EQ_S(cea::wto_utf8(rc.GetCurrentLine()), "LineTwo");
    EXPECT_TRUE(rc.MoveLineUp());
    EXPECT_EQ_S(cea::wto_utf8(rc.GetCurrentLine()), "Alpha Beta");
}

/* ---- Test 7: TextNavigator ---- */
static void test_text_nav() {
    cea::TextNavigator nav;
    nav.SetText(cea::wfrom_ascii("First sentence. Second sentence!\n\nNew paragraph."));
    EXPECT_EQ_S(cea::wto_utf8(nav.GetCurrentWord()), "First");
    nav.MoveNextWord();
    EXPECT_EQ_S(cea::wto_utf8(nav.GetCurrentWord()), "sentence");
    nav.MoveNextSentence();
    EXPECT_EQ_S(cea::wto_utf8(nav.GetCurrentSentence()), "Second sentence!");
    nav.MoveNextParagraph();
    EXPECT_EQ_S(cea::wto_utf8(nav.GetCurrentParagraph()), "New paragraph.");
    nav.MovePrevParagraph();
    EXPECT_TRUE(cea::wto_utf8(nav.GetCurrentParagraph()).find("First sentence.") == 0);
}

/* ---- Test 8: UiInspector 3-tier fallback ---- */
class FakeWin32Probe : public cea::CeaWin32Probe {
public:
    virtual bool QueryWindowTitle(cea_u32 hwnd, cea::WString* out_title) {
        CEA_UNUSED(hwnd);
        *out_title = cea::wfrom_ascii("Demo Window");
        return true;
    }
    virtual bool QueryControl(cea_u32 hwnd, cea::CeaControlInfo* out_info) {
        out_info->hwnd = hwnd;
        out_info->bounds.left = 10;
        out_info->bounds.top = 10 + (cea_i32)(hwnd * 40);
        out_info->bounds.right = 150;
        out_info->bounds.bottom = 30 + (cea_i32)(hwnd * 40);
        if (hwnd == 1) {
            out_info->type = cea::CEA_CTRL_CHECKBOX;
            out_info->name = cea::wfrom_ascii("Enable Speech");
            out_info->state = cea::CEA_STATE_CHECKED;
            return true;
        }
        out_info->type = cea::CEA_CTRL_BUTTON;
        return true; /* empty name -> triggers Tier 2 or Tier 3 */
    }
};

class FakeGdiProbe : public cea::CeaScopedGdiProbe {
public:
    virtual bool CaptureTextInRect(cea_u32 hwnd,
                                   const CeaRect& rect,
                                   std::vector<cea::WString>* out_texts) {
        CEA_UNUSED(rect);
        if (hwnd == 3) {
            out_texts->push_back(cea::wfrom_ascii("OwnerDrawn"));
            out_texts->push_back(cea::wfrom_ascii("CallLog"));
            return true;
        }
        return false;
    }
};

static void test_ui_inspector() {
    FakeWin32Probe w32;
    cea::OsmModel osm;
    FakeGdiProbe gdi;
    cea::UiInspector insp(&w32, &osm, &gdi);

    cea::CeaControlInfo info;
    EXPECT_TRUE(insp.InspectControl(1, &info));
    EXPECT_EQ_I(info.source_tier, 1);
    EXPECT_EQ_S(cea::wto_utf8(insp.FormatAnnouncement(info)),
                "Enable Speech check box checked");

    /* Tier 2 via OSM */
    CeaRect r = {15, 92, 100, 106};
    osm.OnTextOut(2, 0, r, cea::wfrom_ascii("OSM Label"));
    EXPECT_TRUE(insp.InspectControl(2, &info));
    EXPECT_EQ_I(info.source_tier, 2);
    EXPECT_EQ_S(cea::wto_utf8(info.name), "OSM Label");

    /* Tier 3 via Scoped GDI */
    EXPECT_TRUE(insp.InspectControl(3, &info));
    EXPECT_EQ_I(info.source_tier, 3);
    EXPECT_EQ_S(cea::wto_utf8(info.name), "OwnerDrawn CallLog");
}

/* ---- Test 9: TTS protocol & MockTtsBackend ---- */
class TestTtsCb : public cea::CeaTtsCallback {
public:
    TestTtsCb() : last_mark(0), finished(false) {}
    virtual void OnIndexMark(cea_u32 mark_id, bool fin) {
        last_mark = mark_id;
        finished = fin;
    }
    cea_u32 last_mark;
    bool finished;
};

static void test_tts_backend() {
    cea::CeaTtsBackend* be = cea::CreateMockTtsBackend();
    TestTtsCb cb;
    EXPECT_TRUE(be->Initialize(0));
    be->SetCallback(&cb);
    EXPECT_EQ_S(be->GetBackendName(), "mock");
    EXPECT_TRUE(be->SetRate(70));
    EXPECT_TRUE(!be->SetRate(150));

    cea_i16 pcm[256];
    cea_u32 sr = 0;
    size_t ns = be->SynthesizePcm(cea::wfrom_ascii("Hi").c_str(), 0, pcm, 256, &sr);
    EXPECT_TRUE(ns > 0);
    EXPECT_EQ_I(sr, 16000);

    EXPECT_TRUE(be->SpeakAsync(cea::wfrom_ascii("Ready").c_str(), CEA_TTS_FLAG_INTERRUPT, 77));
    EXPECT_EQ_I(cb.last_mark, 77);
    EXPECT_TRUE(cb.finished);

    be->Shutdown();
    delete be;

    /* Packet sizing sanity */
    EXPECT_TRUE(cea_tts_packet_size(5) > sizeof(CeaTtsSpeakPacket));

    /* PAL sanity */
    CeaOsInfo os;
    cea_pal_get_os_info(&os);
    EXPECT_EQ_I(os.platform, CEA_PLATFORM_HOST_TEST);
}

/* ---- Test 10: CeaConfig & DC_CREATE/DC_DELETE ---- */
static void test_config_and_dc_events() {
    cea::CeaConfig cfg;
    EXPECT_TRUE(cfg.LoadFromIniText(
        "[general]\n"
        "safe_mode=on\n"
        "key_echo=chars\n"
        "punctuation=all\n"
        "long_press_ms=700\n"
        "double_tap_ms=250\n"
        "zone_margin_pct=30\n"
        "[tts]\n"
        "backend=mock\n"
        "rate=75\n"
        "volume=90\n"
        "pitch=40\n"
        "[watchdog]\n"
        "max_failed_boots=4\n"));
    EXPECT_TRUE(cfg.safe_mode_only);
    EXPECT_EQ_I(cfg.key_echo, cea::CEA_ECHO_CHARS);
    EXPECT_EQ_I(cfg.punctuation_level, cea::CEA_PUNCT_ALL);
    EXPECT_EQ_I(cfg.long_press_ms, 700);
    EXPECT_EQ_I(cfg.double_tap_ms, 250);
    EXPECT_EQ_I(cfg.zone_margin_pct, 30);
    EXPECT_EQ_S(cfg.tts_backend, "mock");
    EXPECT_EQ_I(cfg.tts_rate, 75);
    EXPECT_EQ_I(cfg.tts_volume, 90);
    EXPECT_EQ_I(cfg.tts_pitch, 40);
    EXPECT_EQ_I(cfg.max_failed_boots, 4);

    /* DC_CREATE / DC_DELETE via OsmModel::ApplyEvent */
    cea::OsmModel osm;
    CeaOsmEventHeader ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = (cea_u16)CEA_OSM_EVT_DC_CREATE;
    ev.flags = 1;
    ev.hdc = 999;
    osm.ApplyEvent(ev, 0);
    EXPECT_EQ_I(osm.GetSurfaceCount(), 2);

    ev.type = (cea_u16)CEA_OSM_EVT_DC_DELETE;
    ev.flags = 0;
    osm.ApplyEvent(ev, 0);
    EXPECT_EQ_I(osm.GetSurfaceCount(), 1);
}

int main() {
    test_strings();
    test_ring_buffer();
    test_watchdog();
    test_speech();
    test_input();
    test_osm();
    test_text_nav();
    test_ui_inspector();
    test_tts_backend();
    test_config_and_dc_events();

    printf("CEAccess tests: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
