/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_io.h
 * @brief The eli_io structure: the input/output bridge between the host backend
 *        and elimgui (display metrics, timing, mouse/keyboard state, text queue,
 *        capture-intent outputs, and clipboard callbacks).
 *
 * @status Phase 1 structure definition in use. Input-state fields and the
 *         buffered event queue are populated by the input phase.
 * @issues None
 * @todo None
 */
#ifndef ELI_CORE_ELI_IO_H
#define ELI_CORE_ELI_IO_H

#include "eli_types.h"
#include "eli_enums.h"
#include "eli_touch_types.h"

/* Opaque font types are owned by the font phase; IO only stores pointers. */
typedef struct eli_font eli_font;
typedef struct eli_font_atlas eli_font_atlas;

/* Initial capacity of the buffered input-event queue (it grows on the heap via
 * eli_mem). Backends append events with the eli_io_add_*_event helpers; they are
 * drained at begin-frame. */
#ifndef ELI_INPUT_EVENT_QUEUE_SIZE
#define ELI_INPUT_EVENT_QUEUE_SIZE 256
#endif

/* Initial capacity of the per-frame text character queue (UTF-32 code points; it
 * grows on the heap, so a large paste or dictation arrives whole). */
#ifndef ELI_INPUT_QUEUE_CHAR_SIZE
#define ELI_INPUT_QUEUE_CHAR_SIZE 64
#endif

/* Encoding for the next-frame capture-intent overrides. Chosen so a zeroed IO
 * (calloc) naturally means "no override", independent of input initialization. */
#define ELI_CAPTURE_OVERRIDE_NONE  0
#define ELI_CAPTURE_OVERRIDE_FALSE 1
#define ELI_CAPTURE_OVERRIDE_TRUE  2

/** Discriminator for a buffered input event. */
typedef enum eli_input_event_type {
    ELI_INPUT_EVENT_TYPE_NONE = 0,
    ELI_INPUT_EVENT_TYPE_MOUSE_POS,
    ELI_INPUT_EVENT_TYPE_MOUSE_BUTTON,
    ELI_INPUT_EVENT_TYPE_MOUSE_WHEEL,
    ELI_INPUT_EVENT_TYPE_KEY,
    ELI_INPUT_EVENT_TYPE_TEXT,
    ELI_INPUT_EVENT_TYPE_MOUSE_SOURCE,  /* io.mouse_source changes */
    ELI_INPUT_EVENT_TYPE_TOUCH,         /* raw finger; the recognizer turns it into the rest */
    ELI_INPUT_EVENT_TYPE_TOUCH_PAN,     /* 1-finger pan delta (points) */
    ELI_INPUT_EVENT_TYPE_PINCH          /* pinch scale factor + centre */
} eli_input_event_type;

/**
 * A single buffered input event. Backends push these via the eli_io_add_*_event
 * helpers; eli_input_update_begin_frame applies them to the live IO state in the
 * order they were received (matching Dear ImGui's queued-input model).
 */
typedef struct eli_input_event {
    eli_input_event_type type;
    union {
        struct { float x, y; } mouse_pos;
        struct { int button; bool down; } mouse_button;
        struct { float x, y; } mouse_wheel;
        struct { int key; bool down; float analog_value; } key;
        struct { uint32_t c; } text;   /* one UTF-32 code point */
        struct { int source; } mouse_source;
        struct { uint64_t finger_id; int phase; float x, y; } touch;
        struct { float dx, dy; } pan;
        struct { float scale, cx, cy; } pinch;
    } data;
} eli_input_event;

/**
 * Input/output state shared with the host backend.
 *
 * The backend writes the configuration and input fields at the top (display
 * size, delta time, mouse/keyboard events); elimgui writes the output fields
 * (want_capture_*, framerate, metrics) during the frame. Per-frame derived
 * state (mouse deltas, click counts, key durations) is maintained by the input
 * phase and consumed by widgets.
 */
typedef struct eli_io {
    /* --- Configuration (set by the application/backend) --- */
    eli_vec2 display_size;
    eli_vec2 display_framebuffer_scale;
    float delta_time;
    float ini_saving_rate;
    const char *ini_filename;
    const char *log_filename;
    void *user_data;
    eli_font_atlas *fonts;
    float font_global_scale;
    bool font_allow_user_scaling;
    eli_font *font_default;

    /* Frames built after any input or eli_request_redraw before the redraw
     * timeout may go idle (immediate-mode convergence). Default 2. */
    int config_redraw_settle_frames;

    /* A window not begun for this many frames gives back its draw-list buffers
     * (they regrow on its next begin; its position, size and state stay).
     * Default 600; 0 never compacts. */
    int config_memory_compact_frames;

    /* macOS conventions: ELI_MOD_SHORTCUT = Cmd, Cmd/Alt text navigation. Default
     * true when built for __APPLE__; the SDL3 backend sets it per platform and the
     * web glue sets it from the browser's platform. */
    bool config_mac_os_behaviors;

    /* Touch recognizer tunables (spec §10; defaults set by eli_create_context):
     * a still finger held touch_long_press_time seconds is a right click; a move of
     * touch_pan_threshold points starts a drag or a pan; touch_scroll_scale turns
     * 2-finger movement (points) into wheel units; touch_pan_scroll off makes every
     * 1-finger move a mouse drag. */
    float touch_long_press_time;
    float touch_pan_threshold;
    float touch_scroll_scale;
    bool touch_pan_scroll;

    /* On-screen keyboard policy (spec §11): AUTO shows it while text input is wanted. */
    eli_screen_keyboard config_screen_keyboard;

    /* --- Capability / behavior flags --- */
    eli_config_flags config_flags;
    eli_backend_flags backend_flags;

    /* --- Mouse input (current frame, set by backend) --- */
    eli_vec2 mouse_pos;
    bool mouse_down[ELI_MOUSE_BUTTON_COUNT];
    float mouse_wheel;
    float mouse_wheel_h;
    eli_mouse_cursor mouse_draw_cursor;

    /* --- Keyboard input (current frame, set by backend) --- */
    bool key_ctrl;
    bool key_shift;
    bool key_alt;
    bool key_super;
    bool keys_down[ELI_KEY_COUNT];

    /* --- Text input queue: this frame's typed code points (UTF-32, heap via
     * eli_mem, grows as needed; filled from TEXT events at begin-frame) --- */
    uint32_t *input_queue_characters;
    int input_queue_characters_count;
    int input_queue_characters_capacity;
    uint16_t input_queue_surrogate;     /* pending UTF-16 high surrogate, or 0 */

    /* --- Output (written by elimgui each frame) --- */
    bool want_capture_mouse;
    bool want_capture_keyboard;
    bool want_text_input;
    bool want_set_mouse_pos;
    bool want_save_ini_settings;
    bool nav_active;
    bool nav_visible;
    float framerate;

    /* --- Touch outputs (written at begin-frame by the recognizer) --- */
    eli_mouse_source mouse_source;   /* what drives the mouse this frame */
    float pinch_scale;               /* this frame's pinch factor (1 = none) */
    eli_vec2 pinch_center;           /* centre of the last pinch event */
    int touch_active_count;          /* fingers down */
    eli_vec2 touch_pan_delta;        /* this frame's 1-finger pan (points), applied as scroll */
    bool touch_panning;              /* a 1-finger pan is in progress */

    /* --- Text input outputs (end of frame; spec §11) --- */
    eli_rect text_input_rect;        /* caret of the field wanting text (points) */
    int text_input_flags;            /* ELI_TEXT_INPUT_TYPE_* | ELI_TEXT_INPUT_* */
    bool screen_keyboard_visible;    /* set by the backend (eli_io_set_screen_keyboard_visible) */

    int metrics_render_vertices;
    int metrics_dropped_vertices; /* refused by the 16-bit index guard this frame */
    int metrics_render_indices;
    int metrics_render_windows;
    int metrics_active_windows;

    /* --- Derived mouse state (maintained by the input phase) --- */
    eli_vec2 mouse_pos_prev;
    eli_vec2 mouse_delta;
    bool mouse_clicked[ELI_MOUSE_BUTTON_COUNT];
    bool mouse_double_clicked[ELI_MOUSE_BUTTON_COUNT];
    uint16_t mouse_clicked_count[ELI_MOUSE_BUTTON_COUNT];
    bool mouse_released[ELI_MOUSE_BUTTON_COUNT];
    bool mouse_down_owned[ELI_MOUSE_BUTTON_COUNT];
    float mouse_down_duration[ELI_MOUSE_BUTTON_COUNT];
    float mouse_down_duration_prev[ELI_MOUSE_BUTTON_COUNT];
    float mouse_drag_max_distance_sqr[ELI_MOUSE_BUTTON_COUNT];

    /* --- Additional derived mouse-click tracking (input phase) --- */
    double mouse_clicked_time[ELI_MOUSE_BUTTON_COUNT];
    eli_vec2 mouse_clicked_pos[ELI_MOUSE_BUTTON_COUNT];
    uint16_t mouse_clicked_last_count[ELI_MOUSE_BUTTON_COUNT];
    double mouse_released_time[ELI_MOUSE_BUTTON_COUNT];

    /* --- Derived keyboard state (maintained by the input phase) --- */
    float key_down_duration[ELI_KEY_COUNT];
    float key_down_duration_prev[ELI_KEY_COUNT];
    float keys_analog[ELI_KEY_COUNT];
    /* True when a queued event for this key carried down=true at any point
     * during THIS frame's drain, even if a later queued event in the same
     * frame released it again before eli_input_update_keyboard() ever
     * observed keys_down[k] as true. Without this, a full press-release
     * cycle that completes between two frames (a fast tap, or any tap on a
     * backend whose frame rate outpaces its own key-event delivery) nets
     * keys_down[k] straight back to false and key_down_duration[k] never
     * passes through 0.0f -- the "just pressed" edge silently never fires.
     * Reset to false and repopulated once per frame, at the same point
     * input_events_count is drained (eli_input_process_events()). */
    bool key_pressed_this_frame[ELI_KEY_COUNT];

    /* --- Requested mouse-cursor shape for the current frame --- */
    eli_mouse_cursor mouse_cursor;

    /* --- Next-frame capture overrides (ELI_CAPTURE_OVERRIDE_*) --- */
    int want_capture_mouse_next_frame;
    int want_capture_keyboard_next_frame;

    /* --- Input timing / tunables (defaults applied by the input phase) --- */
    bool input_config_initialized;
    double input_time;
    float mouse_double_click_time;
    float mouse_double_click_max_dist;
    float mouse_drag_threshold;
    float key_repeat_delay;
    float key_repeat_rate;

    /* Default false (= trickle on): see eli_input_process_events. Set true to
     * apply every queued event in one frame regardless of key/text order. */
    bool config_input_trickle_disabled;

    /* --- Buffered input-event queue (heap via eli_mem, grows; drained at
     * begin-frame, except events deferred by the key/text trickle rule) --- */
    eli_input_event *input_events;
    int input_events_count;
    int input_events_capacity;

    /* --- Clipboard platform callbacks --- */
    const char *(*get_clipboard_text_fn)(void *user_data);
    void (*set_clipboard_text_fn)(void *user_data, const char *text);
    void *clipboard_user_data;

    /* --- Platform services (set by the backend; NULL = default/no-op) --- */
    /* Open a URL in the OS browser. Return true if handled. Under ELI_JSIO a NULL
     * callback falls back to the host page's window.open. */
    bool (*platform_open_url_fn)(void *user_data, const char *url);
    void *platform_user_data;
    /* Text-input driver: called at the end of a frame when eli_text_input_data
     * changed (want, keyboard shown, caret rect, flags). A backend installs its
     * default; an app may supply its own keyboard (e.g. Maliit over D-Bus). */
    void (*platform_set_text_input_fn)(void *user_data, const eli_text_input_data *data);

    /* --- Internal state (input phase) --- */
    eli_touch_state touch;                    /* the touch recognizer */
    int mouse_source_queued;                  /* last eli_mouse_source pushed to the queue */
    eli_text_input_data text_input_sent;      /* last data handed to the driver */
    bool text_input_sent_valid;
} eli_io;

#endif /* ELI_CORE_ELI_IO_H */
