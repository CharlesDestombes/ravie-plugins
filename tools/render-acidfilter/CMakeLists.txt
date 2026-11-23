# Outil de dev : fait passer une boucle de test (batterie + accord de dents de scie)
# dans AcidFilter et écrit le résultat en WAV, ou capture l'interface.
set(ACIDFILTER_SRC ${CMAKE_SOURCE_DIR}/plugins/AcidFilter/Source)

juce_add_console_app(AcidFilterRender PRODUCT_NAME "AcidFilterRender")

target_sources(AcidFilterRender PRIVATE
    Main.cpp
    ${ACIDFILTER_SRC}/PluginProcessor.cpp
    ${ACIDFILTER_SRC}/PluginEditor.cpp
    ${ACIDFILTER_SRC}/ResponseDisplay.cpp
    ${ACIDFILTER_SRC}/TriggerRow.cpp)

target_include_directories(AcidFilterRender PRIVATE ${ACIDFILTER_SRC})

target_compile_definitions(AcidFilterRender PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    "JucePlugin_VersionString=\"${PROJECT_VERSION}\"")

target_link_libraries(AcidFilterRender PRIVATE
    ravie_shared
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
