# Outil de dev : tests du moteur commun d'ETAU et LARYNX (compression, bandes, volume égal, Différence), sans interface.
add_executable(EngineTest Main.cpp)
target_include_directories(EngineTest PRIVATE ${CMAKE_SOURCE_DIR}/shared/include)
target_link_libraries(EngineTest PRIVATE ravie_build_flags)
# Même emplacement que les outils JUCE, pour que tools/audio-regression/check.py le trouve
set_target_properties(EngineTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/EngineTest_artefacts/$<CONFIG>)
