#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 David (Corey) Herrera
#
# red_proof_touch.sh — touch recognizer, pan-to-scroll, keyboard stage 1 and SDL3
# backend wiring mutations (NativePlatformPlan Phase F). Unit-suite lines go
# through red_proof.sh (binaries deleted, rebuilt, run, file restored); SDL3 lines
# mutate, run `build.sh sdl3-test` (it compiles from source each run) and restore.
# Every line must go red.
#
# Usage: tests/probe/red_proof_touch.sh
# Exit status: 0 when every mutation went red.

set -uo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
P="${ROOT_DIR}/tests/probe/red_proof.sh"
fails=0
run() {
    echo "== $1"
    "${P}" "$2" "$3" "$4" || fails=$((fails + 1))
}
run_sdl3() {
    echo "== $1"
    local file="${ROOT_DIR}/$2" backup="${ROOT_DIR}/tests/build/red_proof_sdl3.bak"
    mkdir -p "${ROOT_DIR}/tests/build"
    cp "${file}" "${backup}"
    perl -0pi -e "$3" "${file}"
    if cmp -s "${backup}" "${file}"; then
        echo "red_proof: mutation did not change $2"; fails=$((fails + 1))
    else
        local out
        out="$("${ROOT_DIR}/build.sh" sdl3-test 2>&1)"
        echo "${out}" | grep -E "\[FAIL\]|error:"
        echo "${out}" | grep -q "ALL GREEN" && { echo "red_proof: still GREEN"; fails=$((fails + 1)); }
    fi
    cp "${backup}" "${file}"
}

T=include/eli/input/eli_input_touch.h
run "left goes down at once (no deferred tap)" "${T}" \
    's/(        eli_touch__out_pos\(out, n, p\);\n        return;\n    \}\n    if \(t->mode != ELI_TOUCH_MODE_MULTI\))/        eli_touch__out_button(out, n, ELI_MOUSE_BUTTON_LEFT, true);\n$1/' touch
run "long-press never fires" "${T}" \
    's/if \(held < io->touch_long_press_time\) \{/if (1) {/' touch
run "every 1-finger move is a drag (no pan)" "${T}" \
    's/if \(t->press_draggable \|\| !io->touch_pan_scroll\)/if (1)/' touch
run "draggable item not latched (slider pans)" "${T}" \
    's/t->press_draggable = ctx->touch_draggable_hovered_prev;/t->press_draggable = false;/' touch
run "move before the hover frame decided at once" "${T}" \
    's/return false;                 \/\* drag or pan\? not known yet \*\//(void)0;/' touch
run "2-finger wheel sign flipped" "${T}" \
    's/\(c\.y - t->centroid\.y\) \* io->touch_scroll_scale/(t->centroid.y - c.y) * io->touch_scroll_scale/' touch
run "pinch ratio not reported" "${T}" \
    's/e->data\.pinch\.scale = d \/ t->distance;/e->data.pinch.scale = 1.0f;/' touch
run "second finger keeps the pending tap" "${T}" \
    's/        t->mode = ELI_TOUCH_MODE_MULTI;\n    \}/    }/' touch
run "cancel clicks like a lift" "${T}" \
    's/eli_touch__up\(io, fi, p, raw\.data\.touch\.phase == ELI_TOUCH_CANCEL, out, &n\)/eli_touch__up(io, fi, p, false, out, \&n)/' touch
run "mouse source pushed every time" "${T}" \
    's/if \(!io \|\| io->mouse_source_queued == \(int\)src\)/if (!io)/' touch
run "touch button lands with its move" include/eli/input/eli_input_backend.h \
    's/ \|\|\n                        \(button && moved && io->mouse_source == ELI_MOUSE_SOURCE_TOUCH\)//' touch
run "pan delta not applied as scroll" include/eli/window/eli_window.h \
    's/    eli_window_update_touch_pan\(ctx\);\n//' touch
run "pan scrolls the wrong way" include/eli/window/eli_window_interaction.h \
    's/win->scroll\.y -= d\.y;/win->scroll.y += d.y;/' touch
run "slider does not mark itself draggable" include/eli/widgets/eli_slider.h \
    's/    eli_touch_mark_draggable_hovered\(\);   \/\* a finger moving on it drags the value \*\/\n//' touch

R=include/eli/interaction/eli_input_routing.h
run "input_text sets no keyboard flags" include/eli/widgets/eli_input_text_widget.h \
    's/eli_set_text_input_flags\(eli_input_text__text_input_flags\(flags, multiline\)\);/(void)0;/' text_input
run "input_text reports no caret" include/eli/widgets/eli_input_text_widget.h \
    's/        eli_set_text_input_rect\(eli_input_text__caret_rect\(st, frame_bb, buf, flags\)\);/        (void)0;/' text_input
run "NO_AUTOCORRECT not mapped" include/eli/widgets/eli_input_text_widget.h \
    's/f \|= ELI_TEXT_INPUT_NO_AUTOCORRECT \| ELI_TEXT_INPUT_NO_AUTOCAPS;/(void)0;/' text_input
run "driver called every frame" "${R}" \
    's/    if \(same \|\| !io->platform_set_text_input_fn\)/    if ((same \&\& 0) || !io->platform_set_text_input_fn)/' text_input
run "driver never called" "${R}" \
    's/    eli_input__update_platform_text_input\(io\);\n//' text_input
run "NEVER still shows the keyboard" "${R}" \
    's/d\.want && io->config_screen_keyboard == ELI_SCREEN_KEYBOARD_AUTO/d.want/' text_input
run "keyboard-visible report builds no frame" "${R}" \
    's/    io->screen_keyboard_visible = visible;\n    eli_request_redraw\(\);/    io->screen_keyboard_visible = visible;/' text_input

S=backends/sdl3/eli_sdl3_touch.h
run_sdl3 "touch-made mouse events kept" "${S}" \
    's/    if \(which == SDL_TOUCH_MOUSEID\)\n        return false;\n//'
run_sdl3 "pen reported as mouse" "${S}" \
    's/which == SDL_PEN_MOUSEID \? ELI_MOUSE_SOURCE_PEN : ELI_MOUSE_SOURCE_MOUSE/ELI_MOUSE_SOURCE_MOUSE/'
run_sdl3 "indirect touches fed to the recognizer" "${S}" \
    's/return SDL_GetTouchDeviceType\(touch\) == SDL_TOUCH_DEVICE_DIRECT;/return true;/'
run_sdl3 "desktop installs the driver (text input off at init)" backends/sdl3/eli_sdl3_platform.h \
    's/if \(SDL_HasScreenKeyboardSupport\(\) && /if (/'
run_sdl3 "driver never stops text input" backends/sdl3/eli_sdl3_text_input.h \
    's/if \(st->started && !SDL_StopTextInput\(window\)\)/if (0)/'
run_sdl3 "caret area not set" backends/sdl3/eli_sdl3_text_input.h \
    's/    SDL_SetTextInputArea\(window, &r, 0\);\n//'

echo "== ${fails} mutation(s) stayed green"
[[ ${fails} -eq 0 ]]
