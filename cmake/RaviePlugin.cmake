# Fonctions communes pour déclarer un plugin RΛVIE et son outil de test.
#
# ravie_add_plugin(<Cible> CODE <4 car.> PRODUCT "<nom>" [NAME "<nom affiché>"] CATEGORIES <...>
#                  [SYNTH] [MIDI_IN] [MIDI_OUT] SOURCES <fichiers .cpp>
#                  [JUCE_OPTIONS <options supplémentaires de juce_add_plugin>])
#
# PRODUCT donne le nom du fichier .vst3 (à ne pas changer : l'installeur et les
# dossiers de presets en dépendent). NAME est le nom affiché dans le navigateur
# d'Ableton, par ex. "HAMMER - Kick Crafter" ; il peut changer sans casser les
# projets existants, qui retrouvent le plugin par son identifiant VST3
# (codes fabricant + plugin), indépendant du nom.
function(ravie_add_plugin target)
    cmake_parse_arguments(ARG "SYNTH;MIDI_IN;MIDI_OUT" "CODE;PRODUCT;NAME" "CATEGORIES;SOURCES;JUCE_OPTIONS" ${ARGN})
    string(TOLOWER "${target}" lower)
    if(NOT ARG_NAME)
        set(ARG_NAME "${ARG_PRODUCT}")
    endif()
    set(is_synth FALSE)
    set(midi_in FALSE)
    set(midi_out FALSE)
    if(ARG_SYNTH)
        set(is_synth TRUE)
    endif()
    if(ARG_MIDI_IN)
        set(midi_in TRUE)
    endif()
    if(ARG_MIDI_OUT)
        set(midi_out TRUE)
    endif()

    juce_add_plugin(${target}
        COMPANY_NAME "RAVIE"
        BUNDLE_ID "com.ravie.${lower}"
        PLUGIN_MANUFACTURER_CODE Ravi
        PLUGIN_CODE ${ARG_CODE}
        FORMATS VST3 Standalone
        PRODUCT_NAME "${ARG_PRODUCT}"
        PLUGIN_NAME "${ARG_NAME}"
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT ${midi_in}
        NEEDS_MIDI_OUTPUT ${midi_out}
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES ${ARG_CATEGORIES}
        VERSION ${PROJECT_VERSION}
        ${ARG_JUCE_OPTIONS})

    target_sources(${target} PRIVATE ${ARG_SOURCES})
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(${target}
        PRIVATE ravie_shared juce::juce_audio_utils juce::juce_dsp
        PUBLIC ravie_build_flags juce::juce_recommended_warning_flags)
    add_dependencies(ravie_vst3 ${target}_VST3)
endfunction()

# ravie_add_render_tool(<Cible> PLUGIN_DIR <dossier Source du plugin> SOURCES <fichiers>)
function(ravie_add_render_tool target)
    cmake_parse_arguments(ARG "" "PLUGIN_DIR" "SOURCES" ${ARGN})
    juce_add_console_app(${target} PRODUCT_NAME "${target}")
    target_sources(${target} PRIVATE ${ARG_SOURCES})
    target_include_directories(${target} PRIVATE ${ARG_PLUGIN_DIR})
    target_compile_definitions(${target} PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        "JucePlugin_VersionString=\"${PROJECT_VERSION}\"")
    target_link_libraries(${target} PRIVATE ravie_shared juce::juce_audio_utils juce::juce_dsp ravie_build_flags)
endfunction()
