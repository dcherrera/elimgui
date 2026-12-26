/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_sdl3_touch.h
 * @brief SDL3 touch, pen and pinch events -> elimgui (spec §10, NativePlatformPlan
 *        F3). Included by eli_sdl3_platform.h.
 *
 * - Fingers on a direct touch screen go to the library's recognizer
 *   (eli_io_add_touch_event, window points). Indirect devices (a trackpad seen as
 *   touches) are ignored: a trackpad already drives the mouse and wheel. So are
 *   the touches SDL synthesizes from a pen or a mouse (they arrive as mouse
 *   events already).
 * - The app sets SDL_HINT_TOUCH_MOUSE_EVENTS to "0" before SDL_Init (spec §17), so
 *   SDL does not also turn fingers into mouse events; mouse events that still say
 *   SDL_TOUCH_MOUSEID are dropped either way.
 * - A pen drives the mouse (SDL_PEN_MOUSEID) with io.mouse_source = PEN.
 * - A trackpad pinch (SDL >= 3.4) becomes eli_io_add_pinch_event at the mouse;
 *   ignored while a finger is down (the recognizer measures that pinch itself).
 *
 * @status In use (desktop: pen + trackpad pinch; touch screens: unverified on a
 *         device).
 * @issues None
 * @todo None
 */
#ifndef ELI_SDL3_TOUCH_H
#define ELI_SDL3_TOUCH_H

#include <SDL3/SDL.h>

#include <eli/elimgui.h>

/** Direct fingers down, so an SDL pinch made from them is not counted twice. */
ELI_GLOBAL(int, g_eli_sdl3_fingers_down, 0);

/**
 * Queue the mouse source for a mouse event and say whether to use it.
 * @return false for a mouse event SDL synthesized from a finger.
 */
static inline bool eli_sdl3__mouse_source(SDL_MouseID which)
{
    if (which == SDL_TOUCH_MOUSEID)
        return false;
    eli_io_add_mouse_source_event(which == SDL_PEN_MOUSEID ? ELI_MOUSE_SOURCE_PEN : ELI_MOUSE_SOURCE_MOUSE);
    return true;
}

/** @return true for a finger on a touch screen (not a trackpad, pen or mouse). */
static inline bool eli_sdl3__direct_finger(SDL_TouchID touch)
{
    if (touch == SDL_PEN_TOUCHID || touch == SDL_MOUSE_TOUCHID)
        return false;
    return SDL_GetTouchDeviceType(touch) == SDL_TOUCH_DEVICE_DIRECT;
}

/**
 * Handle a finger or pinch event for `window`.
 * @return true if it was queued.
 */
static inline bool eli_sdl3_process_touch_event(SDL_Window *window, const SDL_Event *e)
{
    switch (e->type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        if (!window || !eli_sdl3__direct_finger(e->tfinger.touchID))
            return false;
        int w = 0, h = 0;
        SDL_GetWindowSize(window, &w, &h);
        eli_touch_phase phase = ELI_TOUCH_MOVE;
        if (e->type == SDL_EVENT_FINGER_DOWN) {
            phase = ELI_TOUCH_DOWN;
            g_eli_sdl3_fingers_down++;
        } else if (e->type == SDL_EVENT_FINGER_UP || e->type == SDL_EVENT_FINGER_CANCELED) {
            phase = e->type == SDL_EVENT_FINGER_UP ? ELI_TOUCH_UP : ELI_TOUCH_CANCEL;
            if (g_eli_sdl3_fingers_down > 0)
                g_eli_sdl3_fingers_down--;
        }
        eli_io_add_touch_event((uint64_t)e->tfinger.fingerID, phase, e->tfinger.x * (float)w,
                               e->tfinger.y * (float)h);
        return true;
    }
#if SDL_VERSION_ATLEAST(3, 4, 0)
    case SDL_EVENT_PINCH_UPDATE: {
        eli_io *io = eli_get_io();
        if (!io || g_eli_sdl3_fingers_down > 0)
            return false;
        eli_io_add_pinch_event(e->pinch.scale, io->mouse_pos.x, io->mouse_pos.y);
        return true;
    }
#endif
    default:
        return false;
    }
}

#endif /* ELI_SDL3_TOUCH_H */
