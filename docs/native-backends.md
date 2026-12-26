# Native Backends (Phase 35)

How to use elimgui outside the browser: build modes, consumer setup, and (as later
phases land) the SDL3 backend, the desktop example, idle redraw and platform notes.

---

## Build modes

### libc seam (`core/eli_platform.h`)

| Macro | Libc | Default for | Notes |
|---|---|---|---|
| `ELI_LIBC_SYSTEM` | host libc (`stdint` ... `float`, `stdio`) | every non-wasm32 target | Native apps and unit tests. `ELI_TEST_HOSTED` is an alias. |
| `ELI_LIBC_JACLIBC` | JAClibc (`vendor/jaclibc`) | wasm32 | On wasm32 it also turns on `ELI_JSIO` (JS interop) and the double-only `pow/log/exp` overrides. Natively it is opt-in and JS interop stays off. |

Defining both is a compile error. `ELI_ASSERT(x)` checks library invariants only when
`ELI_DEBUG` is defined (system libc); otherwise it compiles to nothing.

### Shared state across translation units (`core/eli_state.h`)

All library state that lives at file scope (current context, widget pools, clipboard
fallback, allocator hooks, popup stacks, ...) is declared with `ELI_GLOBAL` /
`ELI_GLOBAL_ARRAY` / `ELI_GLOBAL_ARRAY_INIT`.

- **Default:** `static` in every TU. One TU per program (the WASM model). Two TUs
  still link, but each gets its own context, clipboard and allocator.
- **`ELI_SHARED_STATE`:** `extern` in every TU and defined once, in the TU that
  defines `ELI_IMPLEMENTATION` before including elimgui. That TU also compiles the
  stb_truetype / stb_rect_pack bodies (external linkage); other TUs see declarations.

New file-scope state must use these macros (the check is
`grep -rn '^static [^(]*;' include/eli | grep -v 'static inline'`, which must print nothing).

### Host services (`util/eli_host_io.h`)

| Service | WASM | Native (`ELI_LIBC_SYSTEM`) |
|---|---|---|
| Settings file (`eli_load/save_ini_settings_*_disk`) | JS host import | `fopen`/`fread`/`fwrite` |
| Log to TTY / file | JS host import | `stdout` / append to the file |
| Open URL (`eli_platform_open_url`, `eli_text_link_open_url`) | `window.open` | `io.platform_open_url_fn(io.platform_user_data, url)`; NULL = no-op |
| Clipboard | fallback buffer + JS bridge | `io` clipboard callbacks set by the backend |

`io.ini_filename` defaults to NULL, so nothing is written unless the app asks. On iOS
the cwd is the read-only bundle: pass an absolute path (e.g. from `SDL_GetPrefPath`).

---

## Consumer setup

- Include paths: `elimgui/include`, `elimgui/vendor` (stb), `elimgui/backends` (SDL3 backend).
- Build flags in every TU: `-DELI_SHARED_STATE -DELI_DRAW_IDX_32` (recommended natively).
- Exactly one TU:

  ```c
  #define ELI_IMPLEMENTATION
  #include <eli/elimgui.h>
  ```

  Other TUs include `<eli/elimgui.h>` only.
- If the app also compiles stb_truetype or stb_rect_pack itself, those symbols clash
  with the copies in the `ELI_IMPLEMENTATION` TU under `ELI_SHARED_STATE`.

---

## SDL3 backend (`backends/sdl3/`)

Header-only, `static inline`, requires SDL >= 3.2 (developed on 3.4.10). The core never
includes SDL; the backend includes the core. Platform and renderer are separate headers
so either can be replaced alone.

| Header | Role |
|---|---|
| `sdl3/eli_sdl3_platform.h` | SDL events -> `eli_io`; cursor, clipboard, open URL, mouse warp; display size / density / delta time; `eli_sdl3_wait_timeout_ms` |
| `sdl3/eli_sdl3_renderer.h` | `eli_draw_data` -> `SDL_RenderGeometryRaw`; RGBA and single-channel texture helpers; font-atlas pages; present surface (vsync, drawable count, release while hidden) |
| `sdl3/eli_sdl3_metal.h` | CAMetalLayer drawable count / size from C via the ObjC runtime (used by the renderer; Apple links libobjc) |
| `sdl3/eli_sdl3_live.h` | Live widgets as Core Animation layers on the CAMetalLayer (macOS; [live-widgets.md](live-widgets.md)); no-op elsewhere |
| `sdl3/eli_sdl3_keymap.h` | SDL keycode/scancode -> `eli_key` (used by the platform header) |
| `sdl3/eli_sdl3_touch.h` | Direct-touch fingers, pen source, trackpad pinch -> the touch recognizer (used by the platform header) |
| `sdl3/eli_sdl3_text_input.h` | The text-input driver: start/stop SDL text input with the field, caret area, keyboard type (used by the platform header) |
| `sdl3/eli_sdl3_quit_signals.h` | Optional: SIGINT/SIGTERM wake an idle loop with `SDL_EVENT_QUIT` (POSIX) |

### Platform API

```c
bool eli_sdl3_platform_init(SDL_Window *window);   /* clipboard + open-URL callbacks, text input */
void eli_sdl3_platform_text_input(void *user_data, const eli_text_input_data *data); /* default driver */
void eli_sdl3_platform_shutdown(void);
bool eli_sdl3_platform_process_event(const SDL_Event *e); /* true = consumed (build a frame) */
void eli_sdl3_platform_new_frame(void);   /* display size (points), fb scale (density), dt */
void eli_sdl3_platform_end_frame(void);   /* cursor shape, mouse warp */
int  eli_sdl3_wait_timeout_ms(void);      /* -1 wait, 0 poll, else ms (idle loop) */
bool eli_sdl3_platform_window_unseen(void);              /* hidden, minimised or occluded */
void eli_sdl3_platform_set_run_timers_while_hidden(bool); /* default false; call after init */
```

- Mouse buttons SDL 1/3/2/X1/X2 -> eli 0/1/2/3/4; wheel `(-x, y)` like the web glue.
- Keys: keypad and punctuation by scancode, named keys/letters/digits by keycode.
- Text: `SDL_EVENT_TEXT_INPUT` -> `eli_io_add_input_characters_utf8`.
- Text input (`sdl3/eli_sdl3_text_input.h`): where `SDL_HasScreenKeyboardSupport()`
  (iOS, Android) and `config_screen_keyboard` is AUTO, init installs
  `eli_sdl3_platform_text_input` as `io.platform_set_text_input_fn`: SDL text input
  starts with the focused field (`SDL_StartTextInputWithProperties`: type, caps,
  autocorrect, multiline), its caret is `SDL_SetTextInputArea`, and it stops when the
  field lets go. Elsewhere (desktop, Ubuntu Touch) or when the app set its own driver,
  text input starts once at init and stays on for the hardware keyboard, as before.
  `SDL_EVENT_SCREEN_KEYBOARD_SHOWN/HIDDEN` -> `io.screen_keyboard_visible` (SDL >= 3.4).
- Touch (`sdl3/eli_sdl3_touch.h`; set `SDL_HINT_TOUCH_MOUSE_EVENTS` to `"0"` before
  `SDL_Init`): fingers on direct touch screens -> `eli_io_add_touch_event` (normalized
  × window size). Indirect devices (a trackpad seen as touches) and SDL's pen/mouse-made
  touches are ignored; mouse events from `SDL_TOUCH_MOUSEID` are dropped. A pen drives
  the mouse with `io.mouse_source = PEN`. `SDL_EVENT_PINCH_UPDATE` (trackpad, SDL >= 3.4)
  -> `eli_io_add_pinch_event` at the mouse, ignored while a finger is down.
- Focus lost releases every held key and mouse button; mouse leaving the window sends
  an invalid mouse position.
- Clipboard: `SDL_GetClipboardText` result is cached and `SDL_free`d on the next get
  or at shutdown; no size cap in the backend.

### Renderer API

```c
bool           eli_sdl3_renderer_init(SDL_Renderer *r);
void           eli_sdl3_renderer_shutdown(void);
bool           eli_sdl3_renderer_create_fonts_texture(eli_font_atlas *atlas); /* hooks + tex id */
void           eli_sdl3_renderer_destroy_fonts_texture(void);
eli_texture_id eli_sdl3_texture_create_rgba(int w, int h, const void *pixels);
bool           eli_sdl3_texture_update_rgba(eli_texture_id id, const SDL_Rect *rect,
                                            const void *pixels, int pitch);
eli_texture_id eli_sdl3_texture_create_alpha8_on(SDL_Renderer *r, int w, int h,
                                                 const unsigned char *alpha8);
bool           eli_sdl3_texture_update_alpha8(eli_texture_id id, const SDL_Rect *rect,
                                              const unsigned char *alpha8, int pitch);
void           eli_sdl3_texture_destroy(eli_texture_id id);
void           eli_sdl3_renderer_render_draw_data(const eli_draw_data *dd);

/* present surface */
bool eli_sdl3_renderer_init_ex(SDL_Renderer *r, const eli_sdl3_renderer_config *cfg);
void eli_sdl3_renderer_process_event(const SDL_Event *e);  /* feed every event */
bool eli_sdl3_renderer_surface_released(void);
int  eli_sdl3_renderer_drawable_count(void);               /* 0 = not Metal */
```

`render_draw_data` sets `SDL_SetRenderScale(framebuffer_scale)` itself (draw data and
clip rects stay in points), expands each list's RGBA8 colors to `SDL_FColor` once per
list (SDL3 has no 8-bit color geometry path), honors `cmd->vtx_offset` and user
callbacks, and restores viewport, clip and scale. Textures are `SDL_PIXELFORMAT_RGBA32`,
static, blended, linear. The app clears and presents.

Font pages are single-channel: `SDL_PIXELFORMAT_INDEX8` (an R8 texture on the GPU, 1
byte per texel) with a 256-entry palette mapping coverage i to white with alpha i, so
vertex color tints text exactly as the old white-RGBA32 atlas did at a quarter of the
memory (a 1024x2048 atlas: 8.4 MB -> 2.1 MB). SDL draws palette textures with a
manual bilinear lookup; a renderer without INDEX8 gets RGBA32. `create_fonts_texture`
installs the atlas's backend hooks (the atlas owns its page textures: rebuilding or
destroying it frees them) and `render_draw_data` calls `eli_font_atlas_update` on the
current context's atlas before drawing, so on-demand pages upload new glyphs and free
idle pages (font-system.md). `shutdown` releases the page textures and detaches the
hooks, so destroy the atlas after it.

### Present surface

```c
eli_sdl3_renderer_config cfg = {
    .drawable_count = 0,                 /* Metal: 2 or 3; 0 keeps SDL's 3 */
    .vsync = ELI_SDL3_VSYNC_ON,          /* KEEP (0), OFF, ON, ADAPTIVE */
    .release_when_hidden = true,         /* hidden or minimised */
    .release_when_occluded = true,       /* fully covered */
    .release_when_idle_ms = 2000,        /* visible, no frame for 2 s; 0 = never */
};
eli_sdl3_renderer_init_ex(renderer, &cfg);   /* refused options are logged, not fatal */
```

Each Metal drawable is one window-sized BGRA8 IOSurface (2560x1600 px = 15.6 MiB,
3420x1944 px = 25.4 MiB). Release shrinks the layer's drawables to 1x1 px while the
window cannot be seen; Core Animation frees the pool but keeps the surface on screen,
so on show the last frame is displayed until the next present (no blank flash). A
pixel-size change while released (SDL regrows the layer) is shrunk again.
`render_draw_data` draws nothing while released. Non-Metal renderers: release and
drawable count are no-ops; vsync applies everywhere.

**Idle release.** With `release_when_idle_ms` set, a visible window that has drawn no
frame for that long releases its swapchain the same way (the last frame stays on
screen); the next `render_draw_data` gives the drawables the window's pixel size back
before drawing. The loop folds it into its wait and steps it after:

```c
int wait = eli_sdl3_renderer_idle_wait_ms(eli_sdl3_wait_timeout_ms());  /* wakes once to release */
... SDL_WaitEvent / SDL_WaitEventTimeout(wait) ...
eli_sdl3_renderer_idle_step();          /* releases when the delay has passed */
```

An idle release also drops a 3-drawable swapchain to 2; it gets 3 back once
`ELI_SDL3_QUICK_FRAMES` (8) frames come less than `ELI_SDL3_QUICK_FRAME_MS` (50 ms) apart,
so a sparse redraw regrows 2 window-sized surfaces, not a full pool, and scrolling or
typing still renders with 3. `eli_sdl3_renderer_set_release_when_idle_ms` changes the delay
after init; `eli_sdl3_renderer_set_drawable_count` the continuous-rendering count. The
full-size drawable pool also holds about 53 MiB of GPU memory owned by the process
(footprint's "Owned physical footprint (unmapped) (graphics)") whenever frames keep
coming, even one every 8 s; releasing the pool returns it as well. Measured with the
example (2560x1600 px, 15 s, footprint MiB):

| Run | IOSurface | Graphics owned |
|---|---|---|
| `--redraw-every 3` | 62.5 | 53.1 |
| `--redraw-every 3 --release-idle 1000` | 15.6 | 2.0 |
| `--focus-input` (caret blink every 0.5 s, never idle 1 s) | 62.5 | 53.1 |
| no timed redraw, `--release-idle 1000` | 15.6 | 1.1 |

The first frame after an idle release allocates its drawables again.

Timed redraws (caret blink, tooltip delay, key repeat, `eli_request_redraw_after`)
pause while the window is unseen: `eli_sdl3_wait_timeout_ms` returns -1 instead of a
deadline. Input and `eli_request_redraw()` still build frames; showing, restoring or
exposing the window builds one and the timers resume. A hidden window that stands in
for a visible one (tests) calls `eli_sdl3_platform_set_run_timers_while_hidden(true)`.

Measured (macOS M4, SDL 3.4.10 Metal, 2560x1600 px, the example;
`tests/probe/sdl3_swapchain_probe.sh`, footprint `IOSurface`, MiB):

| Run | Visible | Hidden |
|---|---|---|
| default (3 drawables), vsync | 46.9-62.5 (3-4 surfaces) | same |
| `--no-vsync` (pool fills) | 62.5 | 62.5 |
| `--no-vsync --drawables 2` | 46.9 | 46.9 |
| `--release-hidden` | 46.9-62.5 | 15.6 |
| `--release-hidden --drawables 2 --no-vsync` | 46.9 | 15.6 |

The surfaces are the drawables in the pool plus the one on screen. 2 drawables cap the
pool at 2 but cost frame rate when rendering continuously: 600 vsync'd frames of the
example took 5.0 s with 3 drawables (120 fps) and 6.8 s with 2 (88 fps). Keep 3 unless
memory matters more than smooth continuous animation.

`--swapchain-selftest` checks the drawable count and vsync, release when idle and the
regrow on the next frame, release/restore on hide/show
and minimise/restore, nothing drawn while released, and timers paused while hidden.
`tests/probe/red_proof_sdl3.sh` mutates a source line and confirms the selftest fails.

### DPI and fonts

- Create the window with `SDL_WINDOW_HIGH_PIXEL_DENSITY`.
- `io.display_size` = `SDL_GetWindowSize` (points); `io.display_framebuffer_scale` =
  `SDL_GetWindowPixelDensity`.
- Bake fonts with `rasterizer_density` = pixel density (see font-system.md); rebake and
  re-upload on `SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED`.
- User content scale (e.g. Linux 125%): `SDL_GetWindowDisplayScale / density`; multiply
  font sizes by it and call `eli_style_scale_all_sizes(&style, s)` once.

### Consumer build (static SDL3)

```c
/* every TU: -DELI_SHARED_STATE -DELI_DRAW_IDX_32
   -I elimgui/include -I elimgui/vendor -I elimgui/backends */
#define ELI_IMPLEMENTATION          /* exactly one TU */
#include <eli/elimgui.h>
#include <sdl3/eli_sdl3_platform.h>
#include <sdl3/eli_sdl3_renderer.h>
```

Link flags for a static SDL3 3.4.10 (`pkg-config --static --libs sdl3`):

- **macOS:** `libSDL3.a -framework CoreMedia -framework CoreVideo -framework Cocoa
  -weak_framework UniformTypeIdentifiers -framework IOKit -framework ForceFeedback
  -framework Carbon -framework CoreAudio -framework AudioToolbox -framework AVFoundation
  -framework Foundation -framework GameController -framework Metal -framework QuartzCore
  -weak_framework CoreHaptics -lpthread -lm`, plus `-lobjc -framework CoreGraphics` for
  `eli_sdl3_metal.h` / `eli_sdl3_live.h` (a dynamic SDL3 build adds
  `-lobjc -framework QuartzCore -framework CoreGraphics`).
- **Linux:** `libSDL3.a -lm -pthread`. SDL3 loads X11/Wayland/ALSA/etc. with `dlopen` by
  default, so they are not link-time dependencies (they must be present at runtime).

`./build.sh sdl3-deps` builds SDL3 from the release tarball as a static library into
`examples/sdl3/build/deps/prefix` (never system-wide); `ELI_SDL3_STATIC=1` makes the
example link it. Extra CMake flags go in `SDL3_CMAKE_ARGS`.

---

## Desktop example (`examples/sdl3/`)

Four translation units built with `ELI_SHARED_STATE` + `ELI_DRAW_IDX_32`: `main.c` (the
`ELI_IMPLEMENTATION` TU: SDL, fonts, event-driven loop), `shell.c` (viewport dockspace
split into Files | Editor / Perf fixture, a table, single- and multi-line input),
`perf_fixture.c` (120 x 48 monospace text block, ~18K vertices visible, plus a frame
counter overlay with build and submit times) and `tasks.c` (worker-thread job that wakes
the loop with a custom SDL event, a spinner toggle, and a live widgets toggle: pulsing
dot, spinner, the job's progress and a 1 s clock, all updated without frames), plus the
selftests. The loop builds a frame only when elimgui asks (an event consumed, a
`eli_request_redraw`, a timed deadline); other events build none.

```
./build.sh sdl3-example            # -O2, dynamic SDL3 from pkg-config
./build.sh sdl3-example-debug      # -O0 -g, ASan + UBSan, ELI_DEBUG
ELI_SDL3_STATIC=1 ./build.sh sdl3-example
examples/sdl3/build/elimgui_sdl3 [--frames N] [--screenshot out.bmp] [--font f.ttf]
                                 [--font-size PX] [--driver NAME] [--idle-report S]
                                 [--focus-input] [--skip-unchanged] [--hidden]
                                 [--input-selftest] [--swapchain-selftest]
                                 [--drawables 2|3] [--no-vsync] [--release-hidden]
                                 [--hide-after S] [--warm-frames N]
                                 [--on-demand] [--atlas-selftest]
                                 [--live-dot] [--live-fallback]
                                 [--live-fallback-interval S] [--live-selftest]
```

`--frames N` renders N frames and exits 0 (used for the sanitizer runs); `--screenshot`
saves the last frame as BMP. `--on-demand` uses an on-demand atlas; the exit log
prints the font pages' GPU bytes. `--atlas-selftest` checks the pages are INDEX8 and
that a frame drawn with them is byte-identical to the same draw data drawn with RGBA32
copies (offscreen readback); it exits with the number of failures. `--live-dot` shows a pulsing live dot at the top of the Editor pane;
`--live-fallback` skips the Core Animation backend (live widgets redraw the main surface
every `--live-fallback-interval` seconds); `--live-selftest` checks the layers (see
[live-widgets.md](live-widgets.md#tests)). On macOS the debug build uses Homebrew LLVM: Apple clang
17's ASan runtime hangs at startup on macOS 26 (even for an empty `main`).

### Results (Phase B)

| Check | macOS 26 arm64 (M4) | Linux x86-64 (Ubuntu 26.04, gcc 15) |
|---|---|---|
| Unit suites (`./build.sh test`, both passes) | 142/142 | 142/142 |
| Example renderer | `metal`, density 2 | `software` under `SDL_VIDEODRIVER=offscreen` (no display or X11/Wayland dev files on the test box) |
| `--frames 120` under ASan + UBSan | clean | clean |
| Binary, dynamic SDL3 (-O2) | 200 KB + libSDL3.dylib | — |
| Binary, static SDL3 (-O2) | 3.06 MB (2.65 MB stripped) | 3.94 MB |
| Size probe: 1 TU vs 5 TU text (-O2) | 112 KB vs 192 KB (+71%) | 136 KB vs 362 KB (+166%) |

The size probe (`tests/probe/tu_size_probe.sh`) builds the same five files as one TU
and as five: each TU that uses a widget family carries its own copy of the
`static inline` code. Acceptable on desktop; D4(c) (one compiled implementation) stays
the fallback if it matters on iOS.

---

## Idle / event-driven redraw (`core/eli_redraw.h`)

```c
void  eli_request_redraw(void);                 /* visible state changed: frame now */
void  eli_request_redraw_after(float seconds);  /* timed change; earliest per frame wins */
float eli_get_redraw_timeout(void);             /* after eli_frame_end: -1, 0 or seconds */
void  eli_redraw_end_frame(void);               /* called by eli_frame_end */
/* io.config_redraw_settle_frames (default 2) */
```

At frame end: input processed this frame (or a request since the last frame end) owes
`config_redraw_settle_frames` more frames at timeout 0 (immediate-mode convergence:
auto-fit sizes come from the previous frame). Then the timeout is the earliest
`eli_request_redraw_after` of the frame, or -1. Library deadline sources: caret blink
(active input_text), tooltip hover delay and stationary wait, key repeat of a held
non-modifier key, appearing windows. Between frames, `eli_request_redraw()` zeroes the
pending timeout and `eli_request_redraw_after()` only shortens it.

Loop (the SDL3 example's shape):

```c
for (;;) {
    int t = eli_sdl3_wait_timeout_ms();                 /* -1, 0 or ms */
    SDL_Event e;
    bool got = (t < 0) ? SDL_WaitEvent(&e) : SDL_WaitEventTimeout(&e, t);
    while (got) {                                       /* drain */
        if (e.type == g_wake_event) { apply_worker_results(); eli_request_redraw(); }
        eli_sdl3_platform_process_event(&e);            /* consumed => eli_request_redraw */
        got = SDL_PollEvent(&e);
    }
    eli_sdl3_platform_new_frame(); eli_frame_begin(); /* UI */ eli_frame_end();
    eli_sdl3_platform_end_frame(); /* render, present */
}
```

- **Worker threads** never call `eli_*`: they publish results and `SDL_PushEvent` a
  user event from `SDL_RegisterEvents`; the loop applies them and requests a redraw.
- **Animations** call `eli_request_redraw_after(1/30.0f)` each frame while running.
- **Signals:** an idle SDL3 app sleeping in `SDL_WaitEvent` ignored SIGINT/SIGTERM
  (macOS 26, SDL 3.4.10: SDL only marks the quit pending). Call
  `eli_sdl3_quit_signals_install()` (`sdl3/eli_sdl3_quit_signals.h`) before `SDL_Init`;
  it sigwait()s in a thread and pushes `SDL_EVENT_QUIT`. On glibc with `-std=c11`, define
  `_POSIX_C_SOURCE 200809L` before any include in that TU.
- **Present skip (optional, off):** `eli_sdl3_draw_data_hash(dd)` (FNV-1a over geometry
  and commands); skip render + present when it matches the previous frame.

### Results (Phase C, spec §20.3)

`examples/sdl3/build/elimgui_sdl3 --idle-report 32 [--hidden] [--focus-input]` runs 32 s
and reports frames built and process CPU (getrusage) over the last 30 s.

| Run | Frames in 30 s | CPU (one core) |
|---|---|---|
| macOS M4, Metal, static UI (`--hidden`) | 0 | 0.006% |
| macOS M4, Metal, static UI, window visible | 0 | 0.010% |
| macOS M4, Metal, Name field focused, window visible | 49 (caret blink, ~1.6/s) | 0.66% |
| macOS M4, Metal, Name field focused, `--hidden` (timers paused) | 0 (was 49 before the pause) | 0.013% (was 0.79%) |
| Linux x86-64, `offscreen` + software, static UI | 0 | 2.6% (*) |
| Linux x86-64, `offscreen` + software, field focused | 49 | 21.6% (*) |

(*) The test box has no display. SDL's `offscreen` driver has no blocking
`WaitEventTimeout`, so `SDL_WaitEvent` falls back to polling every 1 ms
(`EVENT_POLL_INTERVAL_NS`, `SDL_events.c`): the 2.6% is SDL's poll loop, not elimgui
(0 frames were built). X11 and Wayland implement a blocking wait; the X11/Wayland idle
number is still unmeasured. The focused row's CPU is the software rasterizer redrawing
1280x800 at each blink edge (~115 ms per frame on that CPU).

A visible window on a machine in use measures the person at the desk: one visible macOS
run logged 211 mouse-motion and 67 wheel events in the window and built 429 frames.
`--hidden` removes stray pointer input; the idle report prints event types seen.

---

## Input checklist (Phase E)

`examples/sdl3/build/elimgui_sdl3 --input-selftest` drives the real backend with
synthetic SDL events and the system clipboard (restored afterwards) and exits with the
number of failures:

| Check | macOS (Cmd) | Linux (Ctrl, offscreen) |
|---|---|---|
| Emoji via `SDL_EVENT_TEXT_INPUT` stored as 4-byte UTF-8 | PASS | PASS |
| Shortcut+A/C copies to the SDL clipboard | PASS | PASS |
| App's GLOBAL Shortcut+C does not fire while the field is active, fires after | PASS | PASS |
| 2 KB paste from the SDL clipboard into the field | PASS | PASS |
| 64 KB elimgui -> SDL and SDL -> elimgui | PASS | PASS |

Also clean under ASan + UBSan (`elimgui_sdl3_debug --input-selftest`) on both. Linux ran
on SDL's `offscreen` driver, whose clipboard is SDL-internal: X11/Wayland selections and
real CJK IMEs are unverified.

`./build.sh sdl3-test` (headless: SDL's `dummy` video driver, hidden window) checks the
touch/pen/text-input wiring: desktop keeps text input on with no driver, touch-made
mouse events and indirect touches are dropped, a pen is PEN, the driver starts text
input with the caret area and stops it, keyboard shown/hidden and trackpad pinch reach
io. A direct touch screen cannot be faked through SDL's public API; the recognizer is
covered by `tests/unit/test_touch.c`. `tests/probe/red_proof_touch.sh` proves each test
can fail.

## Ubuntu Touch (Argus mobile)

- SDL3 runs as a Wayland client under Lomiri/Mir. SDL reports no on-screen keyboard
  there, so the backend keeps SDL text input on (hardware keyboards) and installs no
  driver. The app supplies its own `io.platform_set_text_input_fn` that asks Maliit (the
  system keyboard) over its D-Bus protocol to show with the field's type and caret rect;
  committed text comes back as `eli_io_add_input_characters_utf8`, and Maliit's keyboard
  rect drives `eli_io_set_screen_keyboard_visible`.
- Touch: `SDL_HINT_TOUCH_MOUSE_EVENTS = "0"`; Mir's touch screen is a direct device, so
  fingers reach the recognizer. Unverified on billie2 until the Argus mobile device gate.

---

## JAClibc on native targets (probe)

`tests/probe/jaclibc_native_probe.sh` builds every unit suite with `-DELI_LIBC_JACLIBC`
against `vendor/jaclibc` and the system compiler. A target may use JAClibc natively only
if every suite builds and passes with `-Werror`. Results are recorded, not fixed here
(JAClibc is a separate project).

| Target | Date | Result | First errors |
|---|---|---|---|
| macOS arm64 (Apple clang 17) | 2026-10-27 | 0/70 build | JAClibc's `sys/time.h:286` calls undeclared `clock_settime`; `threads.h:370` calls undeclared `pthread_cond_timedwait` (both in every TU) |
| Linux x86-64 (gcc 15) | 2026-10-27 | 0/71 build | `fatal error: x/ config_has.h: No such file or directory` (malformed include in JAClibc) |

Verdict: native builds use the system libc.
