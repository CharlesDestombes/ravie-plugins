# Outil de dev : fait passer une boucle de test dans RIFT et écrit le résultat en WAV
# (+ capture de l'interface pendant que les grains vivent).
set(RIFT_SRC ${CMAKE_SOURCE_DIR}/plugins/Rift/Source)

juce_add_console_app(RiftRender PRODUCT_NAME "RiftRender")

target_sources(RiftRender PRIVATE
    Main.cpp
    ${RIFT_SRC}/PluginProcessor.cpp
    ${RIFT_SRC}/PluginEditor.cpp
    ${RIFT_SRC}/CloudDisplay.cpp)

target_include_directories(RiftRender PRIVATE ${RIFT_SRC})

target_compile_definitions(RiftRender PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    "JucePlugin_VersionString=\"${PROJECT_VERSION}\"")

target_link_libraries(RiftRender PRIVATE
    ravie_shared
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
