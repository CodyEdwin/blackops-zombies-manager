/*
 * zm_ui.h - Public entry points for the GTK 3 Zombies Manager window.
 */
#ifndef ZM_UI_H
#define ZM_UI_H

#include "zm_config.h"

/* Opaque handle defined in zm_ui_private.h. */
typedef struct ZmUi ZmUi;

/* Build the window and pages. Takes ownership of config; config_path is copied
 * (may be NULL to use zm_paths_config_file()). */
ZmUi *zm_ui_create(ZmConfig *config, const char *config_path);

/* Present the window. */
void zm_ui_show(ZmUi *ui);

/* Free all UI state after gtk_main() returns. */
void zm_ui_free(ZmUi *ui);

#endif /* ZM_UI_H */
