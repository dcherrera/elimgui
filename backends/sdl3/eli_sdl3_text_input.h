/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_sdl3_text_input.h
 * @brief The SDL3 text-input driver (spec §11, D10/D11; NativePlatformPlan F4):
 *        io.platform_set_text_input_fn -> SDL_StartTextInputWithProperties /
 *        SDL_StopTextInput / SDL_SetTextInputArea. Included by eli_sdl3_platform.h.
 *
 * When text input is wanted the caret becomes SDL's text input area (the IME
 * window and an on-screen keyboard keep clear of it) and SDL text input starts
 * with the field's keyboard: type (text, number, password), auto-caps and
 * autocorrect (off for ELI_TEXT_INPUT_NO_AUTOCORRECT / _NO_AUTOCAPS) and
 * multiline. When it is no longer wanted text input stops, hiding the keyboard.
 *
 * Where it runs: eli_sdl3_platform_init installs it only where SDL has an
 * on-screen keyboard (iOS, Android) and io.config_screen_keyboard is AUTO. On a
 * desktop (and on Ubuntu Touch, where SDL reports no screen keyboard) text input
 * stays started for the hardware keyboard, as before, and nothing here runs; an
 * app may install eli_sdl3_platform_text_input (IME at the caret) or its own
 * keyboard driver (Ubuntu Touch: Maliit over D-Bus) in io.platform_set_text_input_fn.
 *
 * @status In use where installed. iOS/Android keyboard behaviour unverified on a
 *         device.
 * @issues None
 * @todo None
 */
#ifndef ELI_SDL3_TEXT_INPUT_H
#define ELI_SDL3_TEXT_INPUT_H

#include <SDL3/SDL.h>

#include <eli/elimgui.h>

/** What this driver last started SDL text input with. */
typedef struct eli_sdl3_text_input_state {
    bool started;
    int flags;
    bool show_keyboard;
} eli_sdl3_text_input_state;

/** SDL keyboard type for ELI_TEXT_INPUT_TYPE_*. */
static inline SDL_TextInputType eli_sdl3__text_input_type(int flags)
{
    switch (flags & ELI_TEXT_INPUT_TYPE_MASK) {
    case ELI_TEXT_INPUT_TYPE_NUMBER:   return SDL_TEXTINPUT_TYPE_NUMBER;
    case ELI_TEXT_INPUT_TYPE_PASSWORD: return SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN;
    default:                           return SDL_TEXTINPUT_TYPE_TEXT;
    }
}

/** Start (or restart with new properties) SDL text input for `flags`. */
static inline void eli_sdl3__start_text_input(SDL_Window *window, int flags, bool show_keyboard)
{
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, show_keyboard ? "auto" : "0");
    SDL_PropertiesID props = SDL_CreateProperties();
    bool ok;
    if (props) {
        SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER, eli_sdl3__text_input_type(flags));
        SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER,
                              (flags & ELI_TEXT_INPUT_NO_AUTOCAPS) ? SDL_CAPITALIZE_NONE
                                                                   : SDL_CAPITALIZE_SENTENCES);
        SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN,
                               (flags & ELI_TEXT_INPUT_NO_AUTOCORRECT) == 0);
        SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN,
                               (flags & ELI_TEXT_INPUT_MULTILINE) != 0);
        ok = SDL_StartTextInputWithProperties(window, props);
        SDL_DestroyProperties(props);
    } else {
        ok = SDL_StartTextInput(window);
    }
    if (!ok)
        SDL_Log("eli_sdl3: SDL_StartTextInputWithProperties failed: %s", SDL_GetError());
}

/**
 * Apply one change of the library's text-input state to SDL for `window`.
 *
 * @param window  The SDL window text input belongs to.
 * @param st      This driver's state (what is started).
 * @param d       The new state (from io.platform_set_text_input_fn).
 *
 * Thread-safe: no (main thread only)  Reentrant: no
 */
static inline void eli_sdl3_text_input_apply(SDL_Window *window, eli_sdl3_text_input_state *st,
                                             const eli_text_input_data *d)
{
    if (!window || !st || !d)
        return;
    if (!d->want) {
        if (st->started && !SDL_StopTextInput(window))
            SDL_Log("eli_sdl3: SDL_StopTextInput failed: %s", SDL_GetError());
        st->started = false;
        return;
    }
    SDL_Rect r;
    r.x = (int)floorf(d->rect.x);
    r.y = (int)floorf(d->rect.y);
    r.w = d->rect.w >= 1.0f ? (int)ceilf(d->rect.w) : 1;
    r.h = d->rect.h >= 1.0f ? (int)ceilf(d->rect.h) : 1;
    SDL_SetTextInputArea(window, &r, 0);
    if (st->started && st->flags == d->flags && st->show_keyboard == d->show_screen_keyboard)
        return;
    eli_sdl3__start_text_input(window, d->flags, d->show_screen_keyboard);
    st->started = true;
    st->flags = d->flags;
    st->show_keyboard = d->show_screen_keyboard;
}

#endif /* ELI_SDL3_TEXT_INPUT_H */
