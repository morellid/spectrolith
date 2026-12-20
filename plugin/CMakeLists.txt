# Plugin strumento: VST3 e app Standalone ovunque, AU solo su macOS.
set(FORMATI VST3 Standalone)
if(APPLE)
  list(APPEND FORMATI AU)
endif()

option(RISINTESI_COPIA_PLUGIN "Copia il plugin nella cartella di sistema dopo la compilazione" OFF)

juce_add_plugin(Risintesi
  PRODUCT_NAME "Risintesi"
  COMPANY_NAME "Controtempo"
  BUNDLE_ID "it.controtempo.risintesi"
  PLUGIN_MANUFACTURER_CODE Ctmp
  PLUGIN_CODE Rsnt
  FORMATS ${FORMATI}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Synth
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD ${RISINTESI_COPIA_PLUGIN})

set(SORGENTI_PLUGIN Processore.cpp Editor.cpp Tutorial.cpp)
set(DEFINIZIONI_JUCE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
set(MODULI_JUCE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics)

target_sources(Risintesi PRIVATE ${SORGENTI_PLUGIN})
target_compile_definitions(Risintesi PUBLIC ${DEFINIZIONI_JUCE})
target_link_libraries(Risintesi
  PRIVATE risintesi_motore ${MODULI_JUCE}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Host di prova senza Live: lo stesso processore compilato in un eseguibile.
if(RISINTESI_TEST)
  juce_add_console_app(risintesi_plugin_test PRODUCT_NAME "risintesi_plugin_test")
  target_sources(risintesi_plugin_test PRIVATE test_plugin.cpp ${SORGENTI_PLUGIN})
  target_compile_definitions(risintesi_plugin_test PRIVATE ${DEFINIZIONI_JUCE}
    CARTELLA_ACCORDATURE="${CMAKE_CURRENT_SOURCE_DIR}/../../tunings")
  target_link_libraries(risintesi_plugin_test PRIVATE risintesi_motore doctest::doctest ${MODULI_JUCE}
    juce::juce_recommended_config_flags)
  add_test(NAME plugin COMMAND risintesi_plugin_test)
endif()
