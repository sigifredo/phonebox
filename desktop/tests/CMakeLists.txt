# Lo que no necesita red ni teléfono: JSON tolerante y ajustes.
phonebox_add_test(tst_phonebox_config
    SOURCES
        tst_phonebox_config.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_push
    SOURCES
        tst_phonebox_push.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_metrics
    SOURCES
        tst_phonebox_metrics.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_access
    SOURCES
        tst_phonebox_access.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_http
    SOURCES
        tst_phonebox_http.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_adb
    SOURCES
        tst_phonebox_adb.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_shortcuts
    SOURCES
        tst_phonebox_shortcuts.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_commandline
    SOURCES
        tst_phonebox_commandline.cpp
    LIBS
        phonebox-app
)

# Arranca el ejecutable de verdad con ajustes aislados (requiere Python 3).
find_package(Python3 COMPONENTS Interpreter)

if(Python3_FOUND)
    add_test(NAME smoke_agent
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/smoke_agent.py $<TARGET_FILE:phonebox-server> --version ${PROJECT_VERSION})
endif()

phonebox_add_test(tst_phonebox_webhooks
    SOURCES
        tst_phonebox_webhooks.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_proxy
    SOURCES
        tst_phonebox_proxy.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_wake
    SOURCES
        tst_phonebox_wake.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_qr
    SOURCES
        tst_phonebox_qr.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_pairing
    SOURCES
        tst_phonebox_pairing.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_values
    SOURCES
        tst_phonebox_values.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_keys
    SOURCES
        tst_phonebox_keys.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_settings
    SOURCES
        tst_phonebox_settings.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_shortcutspage
    SOURCES
        tst_phonebox_shortcutspage.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_catalog
    SOURCES
        tst_phonebox_catalog.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_options
    SOURCES
        tst_phonebox_options.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_pages
    SOURCES
        tst_phonebox_pages.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_display
    SOURCES
        tst_phonebox_display.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_pc
    SOURCES
        tst_phonebox_pc.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_bridge
    SOURCES
        tst_phonebox_bridge.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_rules
    SOURCES
        tst_phonebox_rules.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_approvals
    SOURCES
        tst_phonebox_approvals.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_sessions
    SOURCES
        tst_phonebox_sessions.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_quotas
    SOURCES
        tst_phonebox_quotas.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_transcript
    SOURCES
        tst_phonebox_transcript.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_llamaswap
    SOURCES
        tst_phonebox_llamaswap.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_controldeck
    SOURCES
        tst_phonebox_controldeck.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_trackpad
    SOURCES
        tst_phonebox_trackpad.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_dictation
    SOURCES
        tst_phonebox_dictation.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_spectrum
    SOURCES
        tst_phonebox_spectrum.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_photos
    SOURCES
        tst_phonebox_photos.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_cameras
    SOURCES
        tst_phonebox_cameras.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_equalizer
    SOURCES
        tst_phonebox_equalizer.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_radiologos
    SOURCES
        tst_phonebox_radiologos.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_wifiadb
    SOURCES
        tst_phonebox_wifiadb.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_levelmeters
    SOURCES
        tst_phonebox_levelmeters.cpp
    LIBS
        phonebox-app
)

phonebox_add_test(tst_phonebox_gpu
    SOURCES
        tst_phonebox_gpu.cpp
    LIBS
        phonebox-app
)
