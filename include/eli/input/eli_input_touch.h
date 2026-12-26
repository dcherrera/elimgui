/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_input_touch.h
 * @brief Touch recognizer (spec §10, D9): a backend pushes raw fingers with
 *        eli_io_add_touch_event; at begin-frame each one is turned, in queue
 *        order, into mouse events (source TOUCH), pan deltas, wheel and pinch.
 *
 *   1 finger down          mouse moves there (hover while down); left is NOT pressed yet
 *   lifted before moving   tap: left down + up (a click on release), then no hover
 *   held still long enough right down + up (context menus); the left click is dropped
 *   moved >= threshold     on a draggable item: left down at the press, then a drag;
 *                          else a pan: the window under the press scrolls with the
 *                          finger (io.touch_pan_delta) and left never goes down
 *   2+ fingers             centroid -> wheel, distance ratio -> io.pinch_scale; a
 *                          pending press is dropped; no click until every finger lifts
 *   cancel                 everything is released without a click
 *
 * "Draggable" is the item under the press in the frame built with the mouse there
 * (widgets that a drag acts on call eli_touch_mark_draggable_hovered); a move that
 * crosses the threshold before such a frame exists waits in the queue for it.
 *
 * @status In use (NativePlatformPlan F1/F2).
 * @issues No inertial scrolling (spec §22 open question).
 * @todo None
 */
#ifndef ELI_INPUT_ELI_INPUT_TOUCH_H
#define ELI_INPUT_ELI_INPUT_TOUCH_H

#include "eli_input_mouse.h"
#include "eli_input_queue.h"
#include "../core/eli_redraw.h"

/* Most events one raw touch event becomes. */
#define ELI_TOUCH__MAX_OUT 6

/* ---------------------------------------------------------------------------
 * Event adders (called by the host backend)
 * ------------------------------------------------------------------------- */

/**
 * Queue a change of what drives the mouse (mouse, pen). Pushed only when it
 * differs from the last queued source, so mouse moves still coalesce.
 *
 * @param src  The source of the mouse events that follow.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_io_add_mouse_source_event(eli_mouse_source src)
{
    eli_io *io = eli_get_io();
    if (!io || io->mouse_source_queued == (int)src)
        return;
    eli_input_event *e = eli_input_push_event(io, ELI_INPUT_EVENT_TYPE_MOUSE_SOURCE);
    if (e) {
        e->data.mouse_source.source = (int)src;
        io->mouse_source_queued = (int)src;
    }
}

/**
 * Queue one raw finger event (points, window coordinates).
 *
 * @param finger_id  Stable id of the finger for the length of its press.
 * @param phase      DOWN, MOVE, UP or CANCEL.
 * @param x          Finger X.
 * @param y          Finger Y.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_io_add_touch_event(uint64_t finger_id, eli_touch_phase phase, float x, float y)
{
    eli_io *io = eli_get_io();
    if (!io || phase < ELI_TOUCH_DOWN || phase > ELI_TOUCH_CANCEL)
        return;
    eli_input_event *e = eli_input_push_event(io, ELI_INPUT_EVENT_TYPE_TOUCH);
    if (e) {
        e->data.touch.finger_id = finger_id;
        e->data.touch.phase = (int)phase;
        e->data.touch.x = x;
        e->data.touch.y = y;
    }
}

/**
 * Queue a pinch step from a trackpad (or any source that recognizes pinch
 * itself). Reported in io.pinch_scale; elimgui acts on nothing.
 *
 * @param scale  Factor since the last step (> 1 = zoom in, < 1 = out).
 * @param cx     Pinch centre X (points; the mouse position for a trackpad).
 * @param cy     Pinch centre Y.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_io_add_pinch_event(float scale, float cx, float cy)
{
    eli_io *io = eli_get_io();
    if (!io || !(scale > 0.0f))
        return;
    eli_input_event *e = eli_input_push_event(io, ELI_INPUT_EVENT_TYPE_PINCH);
    if (e) {
        e->data.pinch.scale = scale;
        e->data.pinch.cx = cx;
        e->data.pinch.cy = cy;
    }
}

/**
 * Mark the thing under the mouse this frame as draggable, so a finger moving on
 * it drags it instead of panning the window. The library's drag behaviors call
 * this; call it from a custom widget that drags (eli_set_item_touch_draggable).
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_touch_mark_draggable_hovered(void)
{
    eli_context *ctx = eli_get_current_context();
    if (ctx)
        ctx->touch_draggable_hovered = true;
}

/**
 * Mark the last item as draggable when it is hovered (custom drag widgets: an
 * invisible button read with eli_is_mouse_dragging, a canvas, a selection).
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_set_item_touch_draggable(void)
{
    eli_context *ctx = eli_get_current_context();
    if (ctx && ctx->last_item_id != 0u && ctx->hot_id == ctx->last_item_id)
        ctx->touch_draggable_hovered = true;
}

/* ---------------------------------------------------------------------------
 * Recognizer (internal; driven by eli_input_process_events)
 * ------------------------------------------------------------------------- */

/** Fill one output event. */
static inline eli_input_event *eli_touch__out(eli_input_event *out, int *n, eli_input_event_type type)
{
    eli_input_event *e = &out[(*n)++];
    memset(e, 0, sizeof(*e));
    e->type = type;
    return e;
}

static inline void eli_touch__out_pos(eli_input_event *out, int *n, eli_vec2 p)
{
    eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_MOUSE_POS);
    e->data.mouse_pos.x = p.x;
    e->data.mouse_pos.y = p.y;
}

static inline void eli_touch__out_pos_invalid(eli_input_event *out, int *n)
{
    eli_touch__out_pos(out, n, eli_make_vec2(-FLT_MAX, -FLT_MAX));
}

static inline void eli_touch__out_button(eli_input_event *out, int *n, int button, bool down)
{
    eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_MOUSE_BUTTON);
    e->data.mouse_button.button = button;
    e->data.mouse_button.down = down;
}

/** Index of a tracked finger, or -1. */
static inline int eli_touch__find(const eli_touch_state *t, uint64_t id)
{
    for (int i = 0; i < t->count; i++)
        if (t->fingers[i].id == id)
            return i;
    return -1;
}

/** Centroid and distance of the first two fingers (distance 0 with one). */
static inline void eli_touch__pair(const eli_touch_state *t, eli_vec2 *c, float *d)
{
    eli_vec2 a = t->fingers[0].pos;
    eli_vec2 b = t->count > 1 ? t->fingers[1].pos : a;
    *c = eli_make_vec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    float dx = b.x - a.x, dy = b.y - a.y;
    *d = sqrtf(dx * dx + dy * dy);
}

/** A finger went down. */
static inline void eli_touch__down(eli_io *io, eli_context *ctx, uint64_t id, eli_vec2 p,
                                   eli_input_event *out, int *n)
{
    eli_touch_state *t = &io->touch;
    if (eli_touch__find(t, id) >= 0 || t->count >= ELI_TOUCH_MAX_FINGERS)
        return;
    t->fingers[t->count].id = id;
    t->fingers[t->count].pos = p;
    t->count++;
    if (t->count == 1) {
        t->mode = ELI_TOUCH_MODE_PENDING;
        t->press_pos = p;
        t->press_time = io->input_time;
        t->press_frame = ctx->frame_count;
        t->hover_known = false;
        t->press_draggable = false;
        eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_MOUSE_SOURCE);
        e->data.mouse_source.source = ELI_MOUSE_SOURCE_TOUCH;
        io->mouse_source_queued = ELI_MOUSE_SOURCE_TOUCH;
        eli_touch__out_pos(out, n, p);
        return;
    }
    if (t->mode != ELI_TOUCH_MODE_MULTI) {
        if (t->mode == ELI_TOUCH_MODE_DRAG) {   /* drop the drag where nothing is hovered */
            eli_touch__out_pos_invalid(out, n);
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, false);
        }
        t->mode = ELI_TOUCH_MODE_MULTI;
    }
    eli_touch__pair(t, &t->centroid, &t->distance);
    eli_touch__out_pos(out, n, t->centroid);
}

/** A tracked finger moved. @return false to wait for a frame with the press hovered. */
static inline bool eli_touch__move(eli_io *io, eli_context *ctx, int fi, eli_vec2 p,
                                   eli_input_event *out, int *n)
{
    eli_touch_state *t = &io->touch;
    if (t->mode == ELI_TOUCH_MODE_PENDING && !t->hover_known) {
        float dx = p.x - t->press_pos.x, dy = p.y - t->press_pos.y;
        float thr = io->touch_pan_threshold;
        if (dx * dx + dy * dy >= thr * thr)
            return false;                 /* drag or pan? not known yet */
    }
    t->fingers[fi].pos = p;
    switch (t->mode) {
    case ELI_TOUCH_MODE_PENDING: {
        float dx = p.x - t->press_pos.x, dy = p.y - t->press_pos.y;
        float thr = io->touch_pan_threshold;
        if (dx * dx + dy * dy < thr * thr)
            return true;
        t->last_pos = p;
        if (t->press_draggable || !io->touch_pan_scroll) {
            t->mode = ELI_TOUCH_MODE_DRAG;
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, true);
            eli_touch__out_pos(out, n, p);
        } else {
            t->mode = ELI_TOUCH_MODE_PAN;
            ctx->touch_pan_window = ctx->hovered_window;   /* the window built under the press */
            eli_touch__out_pos_invalid(out, n);            /* no hover while scrolling */
            eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_TOUCH_PAN);
            e->data.pan.dx = dx;
            e->data.pan.dy = dy;
        }
        return true;
    }
    case ELI_TOUCH_MODE_DRAG:
        eli_touch__out_pos(out, n, p);
        return true;
    case ELI_TOUCH_MODE_PAN: {
        eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_TOUCH_PAN);
        e->data.pan.dx = p.x - t->last_pos.x;
        e->data.pan.dy = p.y - t->last_pos.y;
        t->last_pos = p;
        return true;
    }
    case ELI_TOUCH_MODE_MULTI: {
        if (fi > 1)
            return true;                  /* only the first two fingers steer */
        eli_vec2 c;
        float d;
        eli_touch__pair(t, &c, &d);
        eli_touch__out_pos(out, n, c);
        if (t->count > 1 && (c.x != t->centroid.x || c.y != t->centroid.y)) {
            eli_input_event *w = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_MOUSE_WHEEL);
            w->data.mouse_wheel.x = (c.x - t->centroid.x) * io->touch_scroll_scale;
            w->data.mouse_wheel.y = (c.y - t->centroid.y) * io->touch_scroll_scale;
        }
        if (t->count > 1 && t->distance > 0.0f && d > 0.0f && d != t->distance) {
            eli_input_event *e = eli_touch__out(out, n, ELI_INPUT_EVENT_TYPE_PINCH);
            e->data.pinch.scale = d / t->distance;
            e->data.pinch.cx = c.x;
            e->data.pinch.cy = c.y;
        }
        t->centroid = c;
        t->distance = d;
        return true;
    }
    case ELI_TOUCH_MODE_IDLE:
    case ELI_TOUCH_MODE_LONG_PRESSED:
    default:
        return true;
    }
}

/** A tracked finger lifted (cancel = true: the system took it, no click). */
static inline void eli_touch__up(eli_io *io, int fi, eli_vec2 p, bool cancel,
                                 eli_input_event *out, int *n)
{
    eli_touch_state *t = &io->touch;
    t->count--;
    for (int i = fi; i < t->count; i++)
        t->fingers[i] = t->fingers[i + 1];
    switch (t->mode) {
    case ELI_TOUCH_MODE_PENDING:
        if (!cancel) {                    /* a tap: the click lands where it was pressed */
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, true);
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, false);
        }
        eli_touch__out_pos_invalid(out, n);
        break;
    case ELI_TOUCH_MODE_DRAG:
        if (cancel) {
            eli_touch__out_pos_invalid(out, n);
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, false);
        } else {
            eli_touch__out_pos(out, n, p);
            eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, false);
            eli_touch__out_pos_invalid(out, n);
        }
        break;
    case ELI_TOUCH_MODE_MULTI:
        if (t->count > 0) {
            eli_touch__pair(t, &t->centroid, &t->distance);   /* rebaseline: no jump */
            return;
        }
        eli_touch__out_pos_invalid(out, n);
        break;
    case ELI_TOUCH_MODE_PAN:
    case ELI_TOUCH_MODE_LONG_PRESSED:
        eli_touch__out_pos_invalid(out, n);
        break;
    case ELI_TOUCH_MODE_IDLE:
    default:
        break;
    }
    if (t->count == 0)
        t->mode = ELI_TOUCH_MODE_IDLE;
}

/**
 * Replace the queued event at `at` with `n` events (n may be 0).
 * @return false if the queue could not grow (the raw event is then dropped).
 */
static inline bool eli_touch__splice(eli_io *io, int at, const eli_input_event *ev, int n)
{
    if (!eli_input__queue_reserve_to(io, io->input_events_count + n - 1))
        return false;
    int tail = io->input_events_count - at - 1;
    memmove(io->input_events + at + n, io->input_events + at + 1, (size_t)tail * sizeof(*ev));
    if (n > 0)
        memcpy(io->input_events + at, ev, (size_t)n * sizeof(*ev));
    io->input_events_count += n - 1;
    return true;
}

/**
 * Turn the raw touch event at queue index `at` into the events it stands for, in
 * place. Called by eli_input_process_events when its drain reaches a TOUCH event
 * (everything before it has been applied).
 *
 * @return the number of events now at `at` (0 = consumed), or -1 when the event
 *         must wait for the next frame (left in the queue unchanged).
 */
static inline int eli_touch_translate(eli_io *io, int at)
{
    eli_context *ctx = eli_get_current_context();
    eli_touch_state *t = &io->touch;
    const eli_input_event raw = io->input_events[at];
    eli_vec2 p = eli_make_vec2(raw.data.touch.x, raw.data.touch.y);
    eli_input_event out[ELI_TOUCH__MAX_OUT];
    int n = 0;
    int fi = eli_touch__find(t, raw.data.touch.finger_id);
    switch ((eli_touch_phase)raw.data.touch.phase) {
    case ELI_TOUCH_DOWN:
        eli_touch__down(io, ctx, raw.data.touch.finger_id, p, out, &n);
        break;
    case ELI_TOUCH_MOVE:
        if (fi >= 0 && !eli_touch__move(io, ctx, fi, p, out, &n))
            return -1;                    /* re-run on this event next frame */
        break;
    case ELI_TOUCH_UP:
    case ELI_TOUCH_CANCEL:
        if (fi >= 0)
            eli_touch__up(io, fi, p, raw.data.touch.phase == ELI_TOUCH_CANCEL, out, &n);
        break;
    default:
        break;
    }
    if (eli_touch__splice(io, at, out, n))
        return n;
    eli_touch__splice(io, at, out, 0);    /* out of memory: drop the raw event */
    return 0;
}

/**
 * Begin-frame step, before the drain: once a frame has been built with the mouse
 * at a pending press, latch whether the item there was draggable. A real mouse
 * moving meanwhile cannot stall the press: after 3 frames the last frame counts.
 */
static inline void eli_touch_begin_frame(eli_io *io)
{
    eli_context *ctx = eli_get_current_context();
    eli_touch_state *t = &io->touch;
    if (t->mode != ELI_TOUCH_MODE_PENDING || t->hover_known || ctx->frame_count <= t->press_frame)
        return;
    bool at_press = io->mouse_pos.x == t->press_pos.x && io->mouse_pos.y == t->press_pos.y;
    if (at_press || ctx->frame_count > t->press_frame + 3) {
        t->hover_known = true;
        t->press_draggable = ctx->touch_draggable_hovered_prev;
    }
}

/**
 * After the drain: a pending press held still for io.touch_long_press_time is a
 * right click (queued for the next frames); until then the loop is woken for it.
 * Only when the queue is empty, so a lift already queued wins over the timer.
 */
static inline void eli_touch_end_drain(eli_io *io)
{
    eli_touch_state *t = &io->touch;
    io->touch_active_count = t->count;
    io->touch_panning = t->mode == ELI_TOUCH_MODE_PAN;
    if (t->mode != ELI_TOUCH_MODE_PENDING || io->input_events_count > 0)
        return;
    float held = (float)(io->input_time - t->press_time);
    if (held < io->touch_long_press_time) {
        eli_request_redraw_after(io->touch_long_press_time - held);
        return;
    }
    t->mode = ELI_TOUCH_MODE_LONG_PRESSED;
    eli_input_event *e = eli_input_push_event(io, ELI_INPUT_EVENT_TYPE_MOUSE_BUTTON);
    if (e) {
        e->data.mouse_button.button = ELI_MOUSE_BUTTON_RIGHT;
        e->data.mouse_button.down = true;
    }
    e = eli_input_push_event(io, ELI_INPUT_EVENT_TYPE_MOUSE_BUTTON);
    if (e) {
        e->data.mouse_button.button = ELI_MOUSE_BUTTON_RIGHT;
        e->data.mouse_button.down = false;
    }
    eli_request_redraw();
}

#endif /* ELI_INPUT_ELI_INPUT_TOUCH_H */
