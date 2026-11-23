# Outil de dev : rend un WAV du plugin Acid303 hors-ligne (sans DAW),
# en simulant la tête de lecture d'Ableton. Sert à vérifier le son en CI / en local.
set(ACID303_SRC ${CMAKE_SOURCE_DIR}/plugins/Acid303/Source)

juce_add_console_app(Acid303Render PRODUCT_NAME "Acid303Render")

target_sources(Acid303Render PRIVATE
    Main.cpp
    ${ACID303_SRC}/PluginProcessor.cpp
    ${ACID303_SRC}/PluginEditor.cpp
    ${ACID303_SRC}/StepGrid.cpp)

target_include_directories(Acid303Render PRIVATE ${ACID303_SRC})

target_compile_definitions(Acid303Render PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    "JucePlugin_VersionString=\"${PROJECT_VERSION}\"")

target_link_libraries(Acid303Render PRIVATE
    ravie_shared
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
