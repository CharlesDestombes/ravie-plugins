cmake_minimum_required(VERSION 3.22)

# Runtime C++ statique sous Windows : les potes n'ont pas besoin d'installer
# le "Visual C++ Redistributable" pour que les plugins se chargent.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version minimale de macOS")

project(RaviePlugins VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RAVIE_BUILD_TOOLS "Compiler les outils de dev (rendu audio hors-ligne)" OFF)

add_subdirectory(libs/JUCE)
add_subdirectory(shared)
include(cmake/RaviePlugin.cmake)

# --- Plugins -----------------------------------------------------------------
# Cible qui compile tous les VST3 d'un coup : cmake --build build --target ravie_vst3
add_custom_target(ravie_vst3)

add_subdirectory(plugins/Acid303)
add_subdirectory(plugins/AcidFilter)
add_subdirectory(plugins/Rift)
add_subdirectory(plugins/Hammer)
add_subdirectory(plugins/Shred)
add_subdirectory(plugins/Strobe)
add_subdirectory(plugins/Anthem)
add_subdirectory(plugins/Verdict)
add_subdirectory(plugins/Hoover)
add_subdirectory(plugins/Euclide)
add_subdirectory(plugins/Prism)
add_subdirectory(plugins/Grind)
add_subdirectory(plugins/Stab)
add_subdirectory(plugins/Orbit)
add_subdirectory(plugins/Surge)
add_subdirectory(plugins/Pump)
add_subdirectory(plugins/SurgeFx)
add_subdirectory(plugins/Etau)
add_subdirectory(plugins/Larynx)

# --- Outils ------------------------------------------------------------------
if(RAVIE_BUILD_TOOLS)
    add_subdirectory(tools/render)
    add_subdirectory(tools/render-acidfilter)
    add_subdirectory(tools/render-rift)
    add_subdirectory(tools/render-hammer)
    add_subdirectory(tools/render-shred)
    add_subdirectory(tools/render-strobe)
    add_subdirectory(tools/render-anthem)
    add_subdirectory(tools/render-verdict)
    add_subdirectory(tools/render-hoover)
    add_subdirectory(tools/render-euclide)
    add_subdirectory(tools/render-prism)
    add_subdirectory(tools/render-grind)
    add_subdirectory(tools/render-stab)
    add_subdirectory(tools/render-orbit)
    add_subdirectory(tools/render-surge)
    add_subdirectory(tools/render-pump)
    add_subdirectory(tools/engine-test)
    add_subdirectory(tools/render-etau)
    add_subdirectory(tools/render-larynx)
    add_subdirectory(tools/plugin-fuzz)

    # Tous les outils d'un coup (utilisé par la CI de non-régression audio) :
    # cmake --build build --target ravie_tools
    add_custom_target(ravie_tools)
    add_dependencies(ravie_tools
        Acid303Render AcidFilterRender RiftRender HammerRender ShredRender StrobeRender
        AnthemRender VerdictRender HooverRender EuclideRender PrismRender
        GrindRender StabRender OrbitRender SurgeRender PumpRender
        EngineTest EtauRender LarynxRender)
endif()
