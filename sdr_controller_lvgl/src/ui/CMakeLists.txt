SET(SOURCES ui_ScrAttesa.c
    ui_ScrVfo.c
    ui_ScrModo.c
    ui_ScrFiltro.c
    ui_ScrAudio.c
    ui_ScrHf.c
    ui_ScrVhf.c
    ui_ScrImpost.c
    ui.c
    ui_comp_hook.c
    ui_helpers.c)

add_library(ui ${SOURCES})
