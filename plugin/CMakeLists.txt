# Plugin strumento: VST3 e app Standalone ovunque, AU solo su macOS.
set(FORMATI VST3 Standalone)
if(APPLE)
  list(APPEND FORMATI AU)
endif()

option(SPECTROLITH_COPIA_PLUGIN "Copia il plugin nella cartella di sistema dopo la compilazione" OFF)

juce_add_plugin(Spectrolith
  PRODUCT_NAME "Spectrolith"
  COMPANY_NAME "Controtempo"
  BUNDLE_ID "it.controtempo.spectrolith"
  PLUGIN_MANUFACTURER_CODE Ctmp
  PLUGIN_CODE Spct
  FORMATS ${FORMATI}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Synth
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD ${SPECTROLITH_COPIA_PLUGIN})

set(SORGENTI_PLUGIN Processore.cpp Editor.cpp Tutorial.cpp)
set(DEFINIZIONI_JUCE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
set(MODULI_JUCE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics)

target_sources(Spectrolith PRIVATE ${SORGENTI_PLUGIN})
target_compile_definitions(Spectrolith PUBLIC ${DEFINIZIONI_JUCE})
# ASIO per l'app Standalone su Windows: JUCE >= 8.0.10 include l'SDK di Steinberg
# (GPLv3, compatibile con la AGPLv3 del progetto). Nessun download a parte.
if(WIN32)
  target_compile_definitions(Spectrolith PUBLIC JUCE_ASIO=1)
endif()
target_link_libraries(Spectrolith
  PRIVATE spectrolith_motore ${MODULI_JUCE}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Host di prova senza Live: lo stesso processore compilato in un eseguibile.
if(SPECTROLITH_TEST)
  juce_add_console_app(spectrolith_plugin_test PRODUCT_NAME "spectrolith_plugin_test")
  target_sources(spectrolith_plugin_test PRIVATE test_plugin.cpp ${SORGENTI_PLUGIN})
  target_compile_definitions(spectrolith_plugin_test PRIVATE ${DEFINIZIONI_JUCE}
    CARTELLA_ACCORDATURE="${CMAKE_CURRENT_SOURCE_DIR}/../test/accordature")
  target_link_libraries(spectrolith_plugin_test PRIVATE spectrolith_motore doctest::doctest ${MODULI_JUCE}
    juce::juce_recommended_config_flags)
  add_test(NAME plugin COMMAND spectrolith_plugin_test)
endif()
