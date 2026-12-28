/*
 * overlay_fonts.hpp - fonts loaded by the in-game overlay for the mod menu.
 *
 * The classic lobby theme embeds Alegreya Sans (SIL OFL) into the DLL via
 * Win32 RCDATA resources, so the overlay looks identical on every machine and
 * never depends on host or prefix fonts. Other themes fall back to the host
 * JetBrains Mono Nerd Font chain in overlay.cpp.
 */
#ifndef ZM_OVERLAY_FONTS_HPP
#define ZM_OVERLAY_FONTS_HPP

struct ImFont;

namespace overlay {

struct FontSet {
    ImFont *title = nullptr; /* bold header/title face */
    ImFont *ui = nullptr;    /* regular lobby rows */
    ImFont *small = nullptr; /* compact form controls, tables, toasts */
};

/* Fonts are populated once during overlay initialization (ensure_initialized)
 * before the first frame. Always non-null after that point. */
const FontSet &fonts();

} /* namespace overlay */

#endif /* ZM_OVERLAY_FONTS_HPP */
