# Outil de dev : tests du moteur commun d'ETAU et LARYNX (compression, bandes, volume égal, Différence), sans interface.
add_executable(EngineTest Main.cpp)
target_include_directories(EngineTest PRIVATE ${CMAKE_SOURCE_DIR}/shared/include)
target_link_libraries(EngineTest PRIVATE ravie_build_flags)
