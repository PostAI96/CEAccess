# CEAccess Makefile
# Host unit tests:     make test
# Host eSpeak NG test: make test-espeak
# WinCE cross-build:   make wince CROSS=arm-mingw32ce-

HOST_CXX ?= clang++
HOST_CXXFLAGS = -std=c++98 -Wall -Wextra -Werror -O2 -Iinclude

CORE_SRCS = \
	src/core/cea_string.cpp \
	src/core/cea_ipc.cpp \
	src/core/cea_watchdog.cpp \
	src/core/cea_speech.cpp \
	src/core/cea_input.cpp \
	src/core/cea_osm.cpp \
	src/core/cea_text_nav.cpp \
	src/core/cea_ui.cpp \
	src/core/cea_config.cpp

HOST_SRCS = \
	$(CORE_SRCS) \
	src/pal/cea_pal_host.cpp \
	src/tts/backend_mock.cpp \
	src/tts/backend_espeak.cpp \
	src/tts/backend_sapi.cpp \
	tests/test_main.cpp

HEADERS = $(wildcard include/cea/*.h)

# WinCE / cegcc cross-compilation settings
CROSS ?= arm-mingw32ce-
CE_CXX = $(CROSS)g++
CE_CXXFLAGS = -std=gnu++98 -Wall -Wextra -O2 -Iinclude -D_WIN32_WCE=0x0500 -DUNICODE -D_UNICODE
CE_LIBS = -lcoredll
CE_OUT = build-wince

.PHONY: all test test-espeak syntax-check wince clean

all: test

test: tests/test_ceaccess
	./tests/test_ceaccess

tests/test_ceaccess: $(HOST_SRCS) $(HEADERS)
	$(HOST_CXX) $(HOST_CXXFLAGS) $(HOST_SRCS) -o $@

test-espeak: tests/test_espeak_host
	./tests/test_espeak_host

tests/test_espeak_host: $(CORE_SRCS) src/pal/cea_pal_host.cpp src/tts/backend_espeak.cpp tests/test_espeak_host.cpp $(HEADERS)
	$(HOST_CXX) $(HOST_CXXFLAGS) -DCEA_HOST_DLOPEN_ESPEAK $(CORE_SRCS) src/pal/cea_pal_host.cpp src/tts/backend_espeak.cpp tests/test_espeak_host.cpp -ldl -o $@

syntax-check:
	@for h in $(HEADERS); do \
		echo "Checking $$h"; \
		$(HOST_CXX) -std=c++98 -Wall -Wextra -Werror -fsyntax-only -x c++ -Iinclude "$$h" || exit 1; \
	done

wince: $(CE_OUT) $(CE_OUT)/ceaccess.exe $(CE_OUT)/ceaccess_tts.exe $(CE_OUT)/ceaccess_ctl.exe \
       $(CE_OUT)/autorun.exe $(CE_OUT)/ceaccess_hook.dll $(CE_OUT)/ceaccess_touch.dll \
       $(CE_OUT)/ceaccess_keybd.dll

$(CE_OUT):
	mkdir -p $(CE_OUT)

$(CE_OUT)/ceaccess.exe: $(CORE_SRCS) src/pal/cea_pal_ce.cpp src/hooks/polling_monitor_ce.cpp \
                        src/hooks/ui_inspector_ce.cpp src/app/ceaccess_main.cpp
	$(CE_CXX) $(CE_CXXFLAGS) $^ -o $@ $(CE_LIBS) -lcommctrl

$(CE_OUT)/ceaccess_tts.exe: src/core/cea_string.cpp src/tts/wave_player_ce.cpp \
                            src/tts/backend_mock.cpp src/tts/backend_espeak.cpp \
                            src/tts/backend_sapi.cpp src/tts/tts_server.cpp
	$(CE_CXX) $(CE_CXXFLAGS) $^ -o $@ $(CE_LIBS)

$(CE_OUT)/ceaccess_ctl.exe: src/core/cea_string.cpp src/core/cea_watchdog.cpp \
                            src/pal/cea_pal_ce.cpp src/app/ceaccess_ctl.cpp
	$(CE_CXX) $(CE_CXXFLAGS) $^ -o $@ $(CE_LIBS)

$(CE_OUT)/autorun.exe: src/app/ceaccess_autorun.cpp
	$(CE_CXX) $(CE_CXXFLAGS) $^ -o $@ $(CE_LIBS)

$(CE_OUT)/ceaccess_hook.dll: src/core/cea_ipc.cpp src/core/cea_string.cpp src/core/cea_watchdog.cpp \
                             src/pal/cea_pal_ce.cpp src/hooks/wince_psl_ce.cpp src/hooks/hook_stream_drv.cpp
	$(CE_CXX) $(CE_CXXFLAGS) -DCEA_BUILD_DLL -shared $^ -o $@ $(CE_LIBS)

$(CE_OUT)/ceaccess_touch.dll: src/core/cea_ipc.cpp src/core/cea_string.cpp src/core/cea_watchdog.cpp \
                              src/pal/cea_pal_ce.cpp src/hooks/touch_proxy_ce.cpp
	$(CE_CXX) $(CE_CXXFLAGS) -DCEA_BUILD_DLL -shared $^ -o $@ $(CE_LIBS)

$(CE_OUT)/ceaccess_keybd.dll: src/core/cea_ipc.cpp src/core/cea_string.cpp src/core/cea_watchdog.cpp \
                              src/pal/cea_pal_ce.cpp src/hooks/keybd_proxy_ce.cpp
	$(CE_CXX) $(CE_CXXFLAGS) -DCEA_BUILD_DLL -shared $^ -o $@ $(CE_LIBS)

clean:
	rm -rf tests/test_ceaccess tests/test_espeak_host $(CE_OUT) build-host build-cmake dist
