cmake_minimum_required(VERSION 3.10)
project(ceaccess C CXX)

set(CMAKE_CXX_STANDARD 98)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

set(CEA_CORE_SRCS
    src/core/cea_string.cpp
    src/core/cea_ipc.cpp
    src/core/cea_watchdog.cpp
    src/core/cea_speech.cpp
    src/core/cea_input.cpp
    src/core/cea_osm.cpp
    src/core/cea_text_nav.cpp
    src/core/cea_ui.cpp
    src/core/cea_config.cpp
)

add_library(ceaccess_core STATIC ${CEA_CORE_SRCS})

if(WINCE)
    add_definitions(-DUNICODE -D_UNICODE)
    add_executable(ceaccess WIN32
        src/pal/cea_pal_ce.cpp
        src/hooks/polling_monitor_ce.cpp
        src/hooks/ui_inspector_ce.cpp
        src/app/ceaccess_main.cpp
    )
    target_link_libraries(ceaccess ceaccess_core coredll commctrl)

    add_executable(ceaccess_tts WIN32
        src/core/cea_string.cpp
        src/tts/wave_player_ce.cpp
        src/tts/backend_mock.cpp
        src/tts/backend_espeak.cpp
        src/tts/backend_sapi.cpp
        src/tts/tts_server.cpp
    )
    target_link_libraries(ceaccess_tts coredll)

    add_executable(ceaccess_ctl WIN32
        src/core/cea_string.cpp
        src/core/cea_watchdog.cpp
        src/pal/cea_pal_ce.cpp
        src/app/ceaccess_ctl.cpp
    )
    target_link_libraries(ceaccess_ctl coredll)

    add_executable(autorun WIN32
        src/app/ceaccess_autorun.cpp
    )
    target_link_libraries(autorun coredll)

    add_library(ceaccess_hook SHARED
        src/core/cea_ipc.cpp
        src/core/cea_string.cpp
        src/core/cea_watchdog.cpp
        src/pal/cea_pal_ce.cpp
        src/hooks/wince_psl_ce.cpp
        src/hooks/hook_stream_drv.cpp
    )
    target_compile_definitions(ceaccess_hook PRIVATE CEA_BUILD_DLL)
    target_link_libraries(ceaccess_hook coredll)

    add_library(ceaccess_touch SHARED
        src/core/cea_string.cpp
        src/core/cea_watchdog.cpp
        src/pal/cea_pal_ce.cpp
        src/hooks/touch_proxy_ce.cpp
    )
    target_compile_definitions(ceaccess_touch PRIVATE CEA_BUILD_DLL)
    target_link_libraries(ceaccess_touch coredll)

    add_library(ceaccess_keybd SHARED
        src/core/cea_string.cpp
        src/core/cea_watchdog.cpp
        src/pal/cea_pal_ce.cpp
        src/hooks/keybd_proxy_ce.cpp
    )
    target_compile_definitions(ceaccess_keybd PRIVATE CEA_BUILD_DLL)
    target_link_libraries(ceaccess_keybd coredll)
else()
    enable_testing()
    add_executable(test_ceaccess
        src/pal/cea_pal_host.cpp
        src/tts/backend_mock.cpp
        src/tts/backend_espeak.cpp
        src/tts/backend_sapi.cpp
        tests/test_main.cpp
    )
    target_link_libraries(test_ceaccess ceaccess_core)
    target_compile_options(ceaccess_core PRIVATE -Wall -Wextra -Werror)
    target_compile_options(test_ceaccess PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ceaccess_unit_tests COMMAND test_ceaccess)
endif()
