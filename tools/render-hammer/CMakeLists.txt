# Outil de dev : rend les presets de HAMMER, une boucle 4/4, une capture de l'interface
# ou un test de stabilité.
set(HAMMER_SRC ${CMAKE_SOURCE_DIR}/plugins/Hammer/Source)

juce_add_console_app(HammerRender PRODUCT_NAME "HammerRender")

target_sources(HammerRender PRIVATE
    Main.cpp
    ${HAMMER_SRC}/PluginProcessor.cpp
    ${HAMMER_SRC}/PluginEditor.cpp
    ${HAMMER_SRC}/KickDisplay.cpp)

target_include_directories(HammerRender PRIVATE ${HAMMER_SRC})

target_compile_definitions(HammerRender PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    "JucePlugin_VersionString=\"${PROJECT_VERSION}\"")

target_link_libraries(HammerRender PRIVATE
    ravie_shared
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
