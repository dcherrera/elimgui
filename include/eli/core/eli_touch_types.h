/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_touch_types.h
 * @brief Types shared by eli_io and the touch recognizer (input/eli_input_touch.h)
 *        and the text-input / on-screen-keyboard outputs (spec §10, §11):
 *        mouse source, touch phases, the recognizer's per-io state, text-input
 *        flags and the data handed to a platform text-input driver.
 *
 * @status In use (NativePlatformPlan Phase F).
 * @issues None
 * @todo None
 */
#ifndef ELI_CORE_ELI_TOUCH_TYPES_H
#define ELI_CORE_ELI_TOUCH_TYPES_H

#include "eli_types.h"

/** What drives the mouse: a mouse/trackpad, a finger (recognizer) or a pen. */
typedef enum eli_mouse_source {
    ELI_MOUSE_SOURCE_MOUSE = 0,
    ELI_MOUSE_SOURCE_TOUCH,
    ELI_MOUSE_SOURCE_PEN
} eli_mouse_source;

/** Phase of one finger's raw touch event. */
typedef enum eli_touch_phase {
    ELI_TOUCH_DOWN = 0,
    ELI_TOUCH_MOVE,
    ELI_TOUCH_UP,
    ELI_TOUCH_CANCEL
} eli_touch_phase;

/** Fingers tracked at once; more are ignored until one lifts. */
#ifndef ELI_TOUCH_MAX_FINGERS
#define ELI_TOUCH_MAX_FINGERS 10
#endif

/** What the recognizer decided the current press is. */
typedef enum eli_touch_mode {
    ELI_TOUCH_MODE_IDLE = 0,     /* no finger down */
    ELI_TOUCH_MODE_PENDING,      /* 1 finger, not yet a tap, drag, pan or long-press */
    ELI_TOUCH_MODE_DRAG,         /* 1 finger on a draggable item: left button held */
    ELI_TOUCH_MODE_PAN,          /* 1 finger scrolling content; left never goes down */
    ELI_TOUCH_MODE_LONG_PRESSED, /* right click sent; the rest of the press is ignored */
    ELI_TOUCH_MODE_MULTI         /* 2+ fingers: wheel + pinch until every finger lifts */
} eli_touch_mode;

/** One tracked finger. */
typedef struct eli_touch_finger {
    uint64_t id;
    eli_vec2 pos;
} eli_touch_finger;

/** Recognizer state (inside eli_io; written only by input/eli_input_touch.h). */
typedef struct eli_touch_state {
    eli_touch_finger fingers[ELI_TOUCH_MAX_FINGERS];
    int count;
    eli_touch_mode mode;
    eli_vec2 press_pos;        /* where the single-finger press went down */
    double press_time;         /* io.input_time of that press */
    int press_frame;           /* ctx->frame_count when it was recognized */
    bool hover_known;          /* a frame was built with the mouse at press_pos */
    bool press_draggable;      /* that frame's hovered item was draggable */
    eli_vec2 last_pos;         /* drag/pan: last finger position */
    eli_vec2 centroid;         /* multi: last centroid of the first two fingers */
    float distance;            /* multi: last distance between them (0 = none) */
} eli_touch_state;

/** Keyboard type in the low bits of io.text_input_flags. */
#define ELI_TEXT_INPUT_TYPE_MASK     0x0f
#define ELI_TEXT_INPUT_TYPE_TEXT     0
#define ELI_TEXT_INPUT_TYPE_NUMBER   1
#define ELI_TEXT_INPUT_TYPE_PASSWORD 2

/** Text-input flags: a type above OR'd with these bits. */
enum eli_text_input_flags_ {
    ELI_TEXT_INPUT_NO_AUTOCORRECT = 1 << 4,   /* code, terminal, commands */
    ELI_TEXT_INPUT_NO_AUTOCAPS    = 1 << 5,
    ELI_TEXT_INPUT_MULTILINE      = 1 << 6    /* Return inserts a newline */
};

/** io.config_screen_keyboard: AUTO shows it while text input is wanted. */
typedef enum eli_screen_keyboard {
    ELI_SCREEN_KEYBOARD_AUTO = 0,
    ELI_SCREEN_KEYBOARD_NEVER
} eli_screen_keyboard;

/**
 * What a platform text-input driver is told when it changes (end of frame):
 * whether text input is wanted, where the caret is (points) and the field's
 * flags; show_screen_keyboard = want and io.config_screen_keyboard is AUTO.
 */
typedef struct eli_text_input_data {
    bool want;
    bool show_screen_keyboard;
    eli_rect rect;
    int flags;
} eli_text_input_data;

#endif /* ELI_CORE_ELI_TOUCH_TYPES_H */
