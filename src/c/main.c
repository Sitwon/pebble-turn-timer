#include <pebble.h>
#include <time.h>

#define STALE_SECS (24 * 3600)  // running session unattended longer than this is discarded

// Players: 0 = top half, 1 = bottom half
enum { TOP = 0, BOTTOM = 1 };

// Persist keys
enum {
  PK_TOP_SECS = 1,
  PK_BOTTOM_SECS,
  PK_ACTIVE,
  PK_RUNNING,
  PK_TURN_START,
  PK_UP_TOP,
};

static Window *s_window;
static Layer *s_root;
static GFont s_font_time, s_font_seam;
static int s_font_time_h;  // approximate line height, for vertical centering

static int32_t s_totals[2];
static int8_t s_active = -1;  // -1 = none (idle), 0/1 = whose turn
static bool s_running;
static bool s_reset_confirm;  // ephemeral overlay, never persisted
static time_t s_turn_start;
static bool s_up_top = true;  // button mapping; default reversed: UP -> top

static bool is_idle(void) { return s_active < 0; }

static void mark_dirty(void) {
  if (s_root) layer_mark_dirty(s_root);
}

// --- persistence ---

static void save_session(void) {
  if (is_idle()) return;
  persist_write_int(PK_TOP_SECS, s_totals[TOP]);
  persist_write_int(PK_BOTTOM_SECS, s_totals[BOTTOM]);
  persist_write_int(PK_ACTIVE, s_active);
  persist_write_bool(PK_RUNNING, s_running);
  if (s_running) persist_write_int(PK_TURN_START, (int32_t)s_turn_start);
}

static void wipe_session(void) {
  persist_delete(PK_TOP_SECS);
  persist_delete(PK_BOTTOM_SECS);
  persist_delete(PK_ACTIVE);
  persist_delete(PK_RUNNING);
  persist_delete(PK_TURN_START);
}

static void load_session(void) {
  s_up_top = persist_exists(PK_UP_TOP) ? persist_read_bool(PK_UP_TOP) : true;
  if (!persist_exists(PK_ACTIVE)) return;
  int32_t a = persist_read_int(PK_ACTIVE);
  if (a != TOP && a != BOTTOM) return;

  s_totals[TOP] = persist_read_int(PK_TOP_SECS);
  s_totals[BOTTOM] = persist_read_int(PK_BOTTOM_SECS);
  s_active = (int8_t)a;
  s_running = persist_exists(PK_RUNNING) && persist_read_bool(PK_RUNNING);

  if (s_running) {
    time_t now = time(NULL);
    time_t ts = persist_exists(PK_TURN_START) ? (time_t)persist_read_int(PK_TURN_START) : now;
    int32_t delta = (int32_t)(now - ts);
    if (delta < 0) delta = 0;
    if (delta > STALE_SECS) {
      // Stale: discard entirely and start fresh (req 14)
      wipe_session();
      s_active = -1;
      s_totals[TOP] = s_totals[BOTTOM] = 0;
      s_running = false;
    } else {
      s_totals[s_active] += delta;
      s_turn_start = now;
    }
  }
}

// --- actions ---

static void press_button(int target) {
  // Pressing a button hands the turn to its assigned player; pressing the
  // button of the player already running is a no-op (req 11).
  if (s_reset_confirm) return;
  if (is_idle()) {
    s_active = (int8_t)target;
    s_running = true;
    s_turn_start = time(NULL);
    vibes_short_pulse();
    save_session();
    mark_dirty();
  } else if (!s_running || s_active == target) {
    return;  // paused: no-op; own button: no-op
  } else {
    s_totals[s_active] += (int32_t)(time(NULL) - s_turn_start);
    s_active = (int8_t)target;
    s_turn_start = time(NULL);
    vibes_short_pulse();
    save_session();
    mark_dirty();
  }
}

static void select_tap(void) {
  if (s_reset_confirm) {
    s_reset_confirm = false;  // cancel, exact prior state untouched
  } else if (s_running) {
    s_totals[s_active] += (int32_t)(time(NULL) - s_turn_start);
    s_running = false;
    save_session();
  } else if (!is_idle()) {
    s_running = true;
    s_turn_start = time(NULL);
    save_session();
  }
  // idle: no-op
  mark_dirty();
}

static void select_hold(void) {
  if (!is_idle()) return;  // mapping flips only on idle
  s_up_top = !s_up_top;
  persist_write_bool(PK_UP_TOP, s_up_top);
  vibes_short_pulse();
  mark_dirty();
}

static void back_tap(void) {
  if (is_idle()) {
    exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY);
    window_stack_pop_all(true);
  } else if (s_reset_confirm) {
    s_reset_confirm = false;
    s_totals[TOP] = s_totals[BOTTOM] = 0;
    s_active = -1;
    s_running = false;
    wipe_session();
    vibes_short_pulse();
    mark_dirty();
  } else {
    s_reset_confirm = true;  // pure overlay: no folding, no freezing
    mark_dirty();
  }
}

// --- clicks ---

static void up_click(ClickRecognizerRef ref, void *ctx) {
  press_button(s_up_top ? TOP : BOTTOM);
}
static void down_click(ClickRecognizerRef ref, void *ctx) {
  press_button(s_up_top ? BOTTOM : TOP);
}
static void select_click(ClickRecognizerRef ref, void *ctx) { select_tap(); }
static void back_click(ClickRecognizerRef ref, void *ctx) { back_tap(); }
static void select_long(ClickRecognizerRef ref, void *ctx) { select_hold(); }

static void click_config_provider(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_single_click_subscribe(BUTTON_ID_BACK, back_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, select_long, NULL);
}

// --- drawing ---

static void fmt_time(char *buf, size_t n, int32_t secs) {
  if (secs < 0) secs = 0;
  int32_t hh = secs / 3600, mm = (secs / 60) % 60, ss = secs % 60;
  snprintf(buf, n, "%ld:%02ld:%02ld", (long)hh, (long)mm, (long)ss);
}

static void draw_clock(GContext *ctx, const char *time_str, GRect area, bool active) {
  graphics_context_set_text_color(ctx, active ? GColorWhite : GColorBlack);
  GRect box = GRect(area.origin.x,
                    (int16_t)(area.origin.y + (area.size.h - s_font_time_h) / 2),
                    area.size.w, (int16_t)s_font_time_h);
  graphics_draw_text(ctx, time_str, s_font_time, box,
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

static void draw_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  int16_t w = bounds.size.w, h = bounds.size.h;
  int16_t half = (int16_t)(h / 2);

  // Clear everything first: nothing is drawn outside these fills, so stale
  // pixels (e.g. old seam text) would otherwise persist in the framebuffer.
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  if (s_active >= 0) {
    GRect half_rect = GRect(0, (s_active == TOP) ? 0 : half, w, half);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, half_rect, 0, GCornerNone);
#ifndef PBL_ROUND
    // Frame the active half; on round screens the bezel clips it, so skip there
    graphics_context_set_stroke_color(ctx, GColorWhite);
    GRect border = grect_inset(half_rect, GEdgeInsets(4));
    graphics_draw_rect(ctx, border);
#endif
  }

  int32_t live[2] = { s_totals[TOP], s_totals[BOTTOM] };
  if (s_running && s_active >= 0) live[s_active] += (int32_t)(time(NULL) - s_turn_start);

  char top_buf[16], bot_buf[16];
  fmt_time(top_buf, sizeof(top_buf), live[TOP]);
  fmt_time(bot_buf, sizeof(bot_buf), live[BOTTOM]);
  draw_clock(ctx, top_buf, GRect(0, 0, w, half), s_active == TOP);
  draw_clock(ctx, bot_buf, GRect(0, half, w, (int16_t)(h - half)), s_active == BOTTOM);

  const char *seam = NULL;
  char seam_buf[80];
  if (s_reset_confirm) {
    seam = "BACK: reset\nSELECT: cancel";
  } else if (is_idle()) {
    // Show the effective button assignment; lines swap with the mapping flag
    snprintf(seam_buf, sizeof(seam_buf), "UP: %s clock\nDOWN: %s clock\nhold SELECT: flip",
             s_up_top ? "top" : "bottom", s_up_top ? "bottom" : "top");
    seam = seam_buf;
  } else if (!s_running) {
    seam = "PAUSED";
  }
  if (seam) {
    // Size the band to the measured text so multi-line prompts aren't clipped
    GRect probe = GRect(0, (int16_t)(half - 16), w, 32);
    GSize content = graphics_text_layout_get_content_size(
        seam, s_font_seam, probe, GTextOverflowModeWordWrap, GTextAlignmentCenter);
    int16_t band_h = (int16_t)(content.h + 4);
    GRect band = GRect(0, (int16_t)(half - band_h / 2), w, band_h);
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, band, 0, GCornerNone);
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, seam, s_font_seam, band,
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  }
}

// --- second tick: only the running clock updates ---

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  if (s_running) mark_dirty();
}

// --- window lifecycle ---

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  bool big = bounds.size.w >= 190;
  if (big) {
    s_font_time = fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD);
    s_font_time_h = 48;
    s_font_seam = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  } else {
    s_font_time = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
    s_font_time_h = 32;
    s_font_seam = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  }

  layer_set_update_proc(root, draw_proc);
  s_root = root;

  tick_timer_service_subscribe(SECOND_UNIT, tick_handler);
}

static void window_unload(Window *window) {
  tick_timer_service_unsubscribe();
  s_root = NULL;
}

static void init(void) {
  load_session();

  s_window = window_create();
  window_set_background_color(s_window, GColorWhite);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_set_click_config_provider(s_window, click_config_provider);
  window_stack_push(s_window, true);
}

static void deinit(void) {
  save_session();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
