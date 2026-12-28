/*
 * zm_ui_theme.h - GTK theme integration (embedded CSS + app icon helper).
 */
#ifndef ZM_UI_THEME_H
#define ZM_UI_THEME_H

#include <gtk/gtk.h>

/* Load the embedded CSS into the default screen. Safe to call once after
 * gtk_init(); errors are logged and non-fatal. */
void zm_ui_theme_apply(void);

/* Return a GtkImage showing the application SVG icon at `size` pixels, or a
 * styled "ZM" fallback label if the asset cannot be found. */
GtkWidget *zm_ui_icon_new(int size);

/* Add a CSS class to a widget if not already present (helper used by pages). */
void zm_ui_add_class(GtkWidget *widget, const char *css_class);

/* Create a wrapped label with one or more CSS classes; returns GtkWidget*. */
GtkWidget *zm_ui_label_new(const char *text, const char *css_class);

/* Convenience box constructors (orientation + spacing + optional class). */
GtkWidget *zm_ui_box_new(GtkOrientation orientation, int spacing, const char *css_class);

#endif /* ZM_UI_THEME_H */
