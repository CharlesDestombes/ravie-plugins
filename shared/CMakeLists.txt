# Code commun à tous les plugins RΛVIE (DSP + look & feel), en headers uniquement.
add_library(ravie_shared INTERFACE)
target_include_directories(ravie_shared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
# KEY LINK : mémoire partagée entre plugins (compilé dans chaque plugin, garde <windows.h> hors des en-têtes)
target_sources(ravie_shared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/KeyLink.cpp)

# ------------------------------------------------------------------------------
# Options de compilation communes (remplacent juce_recommended_config_flags et
# juce_recommended_lto_flags) :
#  - sans /MP, incompatible avec le cache de compilation (sccache) sous Windows ;
#  - LTO activable : plus lent à compiler et impossible à mettre en cache,
#    on la réserve donc aux versions publiées (voir .github/workflows/build.yml).
option(RAVIE_LTO "Optimisation à l'édition de liens (LTO) en Release" ON)

add_library(ravie_build_flags INTERFACE)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    # /utf-8 : les fichiers sont en UTF-8 ; sans lui, MSVC lit les accents des textes avec la page de code de Windows
    target_compile_options(ravie_build_flags INTERFACE $<IF:$<CONFIG:Debug>,/Od,/Ox> /EHsc /utf-8)
    if(RAVIE_LTO)
        target_compile_options(ravie_build_flags INTERFACE $<$<CONFIG:Release>:/GL>)
        target_link_options(ravie_build_flags INTERFACE $<$<CONFIG:Release>:/LTCG>)
    endif()
else()
    target_compile_options(ravie_build_flags INTERFACE $<$<CONFIG:Debug>:-g -O0> $<$<CONFIG:Release>:-O3>)
    if(RAVIE_LTO)
        target_compile_options(ravie_build_flags INTERFACE $<$<CONFIG:Release>:-flto>)
        target_link_options(ravie_build_flags INTERFACE $<$<CONFIG:Release>:-flto>)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
            # Xcode 15 : contournement d'un bug de l'éditeur de liens avec LTO (repris de JUCE)
            target_link_options(ravie_build_flags INTERFACE $<$<CONFIG:Release>:-Wl,-weak_reference_mismatches,weak>)
        endif()
    endif()
endif()
