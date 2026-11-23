# Code commun à tous les plugins RΛVIE (DSP + look & feel), en headers uniquement.
add_library(ravie_shared INTERFACE)
target_include_directories(ravie_shared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
