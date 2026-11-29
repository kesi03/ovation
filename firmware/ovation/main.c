// SPDX-License-Identifier: Apache-2.0 — OVATION, a VIBE FM CLAP host shell.
// See ../../../CLAP-HOST-API.md. With the default build (OVATION_CLAP_HOST_API=0)
// this is a playable 8-voice synth; with the host API enabled the same audio bus
// can be replaced by a CLAP instrument or fed through a CLAP effect.
#include "vibe.h"
#include "vibe_dsp.h"
#include "vibe_gfx.h"
#include "clap_bridge.h"

VIBE_PARALLEL_AUDIO

enum { P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE, P_VOLUME, P_COUNT };
static const vibe_param PARAMS[P_COUNT] = {
  { "cutoff",  "Cutoff",  40.0f, 12000.0f, 1800.0f, "Hz", 0, 0 },
  { "reso",    "Reso",    0.5f,  8.0f,     1.2f,    "",   0, 0 },
  { "attack",  "Attack",  0.001f, 2.0f,    0.005f,  "s",  0, 0 },
  { "release", "Release", 0.01f, 4.0f,     0.4f,    "s",  0, 0 },
  { "volume",  "Volume",  0.0f,  1.0f,     0.7f,    "",   0, 0 },
};
static const char *const GROUPS[P_COUNT] = {
  "FILTER", "FILTER", "ENVELOPE", "ENVELOPE", "OUTPUT"
};

#define VOICES 8
typedef struct { int note; float phase, dt, vel; vd_env env; vd_svf f; unsigned age; } voice;
static voice V[VOICES];
static float SR;
static unsigned age;
static vd_svf_c filt;
static volatile uint32_t filt_req = 1, env_req = 1;
static uint32_t filt_done, env_done;
#define QN 64
static struct { int note; float vel; } q[QN];
static volatile uint32_t qw, qr;

/* control-flow state */
static int page, help;
static float focus_value[P_COUNT];
static int plugin_count, selected, role = OV_ROLE_OFF;
static char status[128] = "host CLAP API unavailable";
static char selected_name[128] = "none";

/* handed to the audio flow: one writer (events), one reader (audio) */
static volatile int audio_slot = -1, audio_role = OV_ROLE_OFF;

/* custom Editor: media path / uploaded .clap, and one outgoing message at a time */
#define OV_UPLOAD_MAX 2097152                    /* 2 MiB: small CLAPs; chunks arrive as Editor messages */
static char media_path[512], last_drop[512];
static char media_sources[512], media_entries[2048];
static uint8_t out_msg[4096];
static int out_len;
static uint8_t upload_buf[OV_UPLOAD_MAX];        /* control-flow only, never touched by vibe_on_audio */
static int upload_size, upload_have;
static char upload_name[128];

static int clamp_param(int p, float v)
{
  float lo = PARAMS[p].min, hi = PARAMS[p].max;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  vibe_param_set(p, v);
  return 1;
}

static void env_update(void)
{
  for (int i = 0; i < VOICES; i++)
    vd_env_set(&V[i].env, vibe_param_get(P_ATTACK), 0.3f, 0.7f,
               vibe_param_get(P_RELEASE), SR);
}

static void note_on(int note, float vel)
{
  int pick = 0;
  for (int i = 0; i < VOICES; i++) {
    if (V[i].env.stage == 0) { pick = i; break; }
    if (V[i].age < V[pick].age) pick = i;
  }
  voice *v = &V[pick];
  v->note = note; v->vel = vel; v->age = ++age;
  v->dt = vd_mtof((float)note) / SR;
  vd_env_gate(&v->env, 1);
}

static void note_off(int note)
{
  for (int i = 0; i < VOICES; i++)
    if (V[i].note == note && V[i].env.stage && V[i].env.stage != 3) vd_env_gate(&V[i].env, 0);
}

static void queue_note(int note, float vel)
{
  uint32_t w = qw;
  if (w - qr >= QN) return;
  q[w % QN].note = note;
  q[w % QN].vel = vel;
  VIBE_RELEASE();
  qw = w + 1;
}

static void refresh_plugins(void)
{
  if (!ov_clap_supported()) {
    ov_clap_status(-1, status, (int)sizeof status);
    plugin_count = 0;
    selected = 0;
    return;
  }
  ov_clap_refresh();                      /* VIBE_EV_CLAP/LIST updates the count */
  plugin_count = ov_clap_count();
  if (selected >= plugin_count) selected = 0;
  if (plugin_count > 0) {
    ov_clap_plugin_info info;
    if (ov_clap_info(selected, &info) >= 0) {
      int i = 0;
      for (; i < 127 && info.name[i]; i++) selected_name[i] = info.name[i];
      selected_name[i] = 0;
    }
  }
  ov_clap_status(-1, status, (int)sizeof status);
}

static void set_role(int r)
{
  if (audio_slot >= 0) ov_clap_unload(audio_slot);
  VIBE_RELEASE(); audio_slot = -1; audio_role = r; VIBE_RELEASE();
  role = r;
  ov_clap_status(-1, status, (int)sizeof status);
  if (r == OV_ROLE_OFF) {
    int i = 0; const char *s = "built-in synth";
    for (; i < 127 && s[i]; i++) status[i] = s[i];
    status[i] = 0;
  }
}

static void select_next(void)
{
  if (plugin_count <= 0) { refresh_plugins(); return; }
  selected = (selected + 1) % plugin_count;
  ov_clap_plugin_info info;
  if (ov_clap_info(selected, &info) >= 0) {
    int i = 0;
    for (; i < 127 && info.name[i]; i++) selected_name[i] = info.name[i];
    selected_name[i] = 0;
  }
}

static void load_selected(void)
{
  int slot, i = 0;
  const char *s;
  if (role == OV_ROLE_OFF) {
    s = "press MODE: choose INSTRUMENT or EFFECT";
    for (; i < 127 && s[i]; i++) status[i] = s[i];
    status[i] = 0;
    return;
  }
  if (audio_slot >= 0) ov_clap_unload(audio_slot);
  slot = ov_clap_load(selected, role);
  VIBE_RELEASE(); audio_slot = slot; VIBE_RELEASE();
  if (slot >= 0) {
    s = "loaded";
    for (i = 0; i < 127 && s[i]; i++) status[i] = s[i];
    status[i] = 0;
  } else {
    ov_clap_status(-1, status, (int)sizeof status);
  }
}

static void unload_selected(void)
{
  if (audio_slot >= 0) ov_clap_unload(audio_slot);
  VIBE_RELEASE(); audio_slot = -1; VIBE_RELEASE();
  int i = 0; const char *s = "unloaded";
  for (; i < 127 && s[i]; i++) status[i] = s[i];
  status[i] = 0;
}

/* ---- custom Editor bridge: tiny text/binary protocol, see editor/index.html ------------------------- */
static int str_len(const char *s)
{
  int n = 0;
  while (s && s[n] && n < 4096) n++;
  return n;
}

static void str_set(char *dst, int max, const char *src)
{
  int i = 0;
  if (max <= 0) return;
  if (!src) { dst[0] = 0; return; }
  for (; i < max - 1 && src[i]; i++) dst[i] = src[i];
  dst[i] = 0;
}

static uint32_t get_u32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_u32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static float float_from_bits(uint32_t b)
{
  union { uint32_t u; float f; } x;
  x.u = b;
  return x.f;
}

static uint32_t bits_from_float(float f)
{
  union { float f; uint32_t u; } x;
  x.f = f;
  return x.u;
}

static int is_clap_path(const char *s)
{
  int n = str_len(s);
  if (n < 5) return 0;
  s += n - 5;
  return s[0] == '.' && (s[1] == 'c' || s[1] == 'C') &&
         (s[2] == 'l' || s[2] == 'L') && (s[3] == 'a' || s[3] == 'A') &&
         (s[4] == 'p' || s[4] == 'P');
}

static void post_start(uint8_t id)
{
  if (out_len) return;
  out_msg[0] = id;
  out_len = 1;
}

static void post_add(uint8_t b)
{
  if (out_len && out_len < (int)sizeof out_msg) out_msg[out_len++] = b;
}

static void post_add_u32(uint32_t v)
{
  uint8_t b[4];
  put_u32(b, v);
  for (int i = 0; i < 4; i++) post_add(b[i]);
}

static void post_add_str(const char *s)
{
  for (int i = 0; out_len && s && s[i] && out_len < (int)sizeof out_msg; i++) post_add((uint8_t)s[i]);
}

static void post_finish(void)
{
  if (!out_len) return;
  if (vibe_editor_post(out_msg, out_len) == 0) out_len = 0;  /* the host took it */
}

static void post_text(uint8_t id, const char *s)
{
  post_start(id);
  post_add_str(s);
  post_finish();
}

static void post_state(void)
{
  post_start(1);
  post_add((uint8_t)(ov_clap_supported() ? 1 : 0));
  post_add((uint8_t)role);
  post_add((uint8_t)(selected < 0 ? 0 : selected));
  post_add((uint8_t)(audio_slot < 0 ? 255 : audio_slot));
  post_add_str(status);
  post_finish();
}

static void post_plugins(void)
{
  char line[160];
  post_start(0x20);
  post_add((uint8_t)(plugin_count < 64 ? plugin_count : 64));
  for (int i = 0; i < plugin_count && i < 64; i++) {
    ov_clap_plugin_info info;
    int k = 0;
    str_set(line, (int)sizeof line, "");
    if (ov_clap_info(i, &info) >= 0) {
      for (; k < 110 && info.name[k]; k++) line[k] = info.name[k];
    } else {
      line[k++] = '?';
    }
    line[k++] = 0;
    /* lines are in descriptor order; the page derives the index */
    post_add_str(line);
    post_add('\n');
  }
  post_finish();
}

static void post_params(void)
{
  int slot = audio_slot;
  int count = slot >= 0 ? ov_clap_param_count(slot) : 0;
  if (count > 32) count = 32;
  post_start(0x21);
  post_add((uint8_t)count);
  for (int i = 0; i < count; i++) {
    ov_clap_param_desc info;
    double value = 0.0;
    if (ov_clap_param_info(slot, i, &info) < 0) continue;
    if (ov_clap_param_get(slot, info.id, &value) < 0) value = info.default_value;
    post_add_u32(info.id);
    post_add_u32(bits_from_float((float)info.min_value));
    post_add_u32(bits_from_float((float)info.max_value));
    post_add_u32(bits_from_float((float)info.default_value));
    post_add_u32(bits_from_float((float)value));
    post_add_u32(info.flags);
    for (int k = 0; k < 64; k++) post_add((uint8_t)(k < 127 && info.name[k] ? info.name[k] : 0));
  }
  post_finish();
}

static void save_persisted(void)
{
  int n = str_len(media_path);
  vibe_store_write("clap.path", media_path, n + 1);
  vibe_store_write("clap.role", &role, (int)sizeof role);
}

static void load_persisted(void)
{
  int n = vibe_store_read("clap.path", media_path, (int)sizeof media_path - 1);
  if (n > 0) media_path[n] = 0; else media_path[0] = 0;
  n = vibe_store_read("clap.role", &role, (int)sizeof role);
  if (n != (int)sizeof role || role < 0 || role > 2) role = OV_ROLE_OFF;
  audio_role = role;
}

static void editor_path_from(const uint8_t *b, int n, char *out, int max)
{
  int k = 0;
  for (; k < n && k < max - 1; k++) out[k] = (char)b[k];
  out[k] = 0;
}

static void sanitize_upload_name(const char *src)
{
  int i = 0, n = str_len(src);
  if (n > 110) n = 110;
  for (; i < n; i++) {
    char c = src[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_') upload_name[i] = c;
    else upload_name[i] = '_';
  }
  if (i < 5 || upload_name[i - 5] != '.' || upload_name[i - 4] != 'c' ||
      upload_name[i - 3] != 'l' || upload_name[i - 2] != 'a' || upload_name[i - 1] != 'p') {
    if (i < 123) { upload_name[i++] = '.'; upload_name[i++] = 'c'; upload_name[i++] = 'l'; upload_name[i++] = 'a'; upload_name[i++] = 'p'; }
  }
  upload_name[i] = 0;
}

static void editor_data(const vibe_event *e)
{
  const uint8_t *b = vibe_editor_data();
  int n = (int)e->value;
  char path[512];
  if (!b || n < 1) return;
  switch (b[0]) {
  case 1: post_state(); break;
  case 2: if (n >= 2 && b[1] <= 2) set_role(b[1]); post_state(); break;
  case 3:
    if (plugin_count > 0 && n >= 2) {
      selected = b[1] % plugin_count;
      ov_clap_plugin_info info;
      if (ov_clap_info(selected, &info) >= 0) str_set(selected_name, (int)sizeof selected_name, info.name);
    }
    post_state();
    break;
  case 4: load_selected(); post_state(); break;
  case 5: unload_selected(); post_state(); break;
  case 0x10:
    media_sources[0] = 0;
    vibe_media_sources(media_sources, (int)sizeof media_sources - 1);
    post_text(0x10, media_sources);
    break;
  case 0x11:
    editor_path_from(b + 1, n - 1, path, (int)sizeof path);
    media_entries[0] = 0;
    vibe_media_list(path, 0, media_entries, (int)sizeof media_entries - 1);
    post_text(0x11, media_entries);
    break;
  case 0x12:
    editor_path_from(b + 1, n - 1, path, (int)sizeof path);
    str_set(media_path, (int)sizeof media_path, path);
    save_persisted();
    post_text(2, is_clap_path(media_path) ? "CLAP path stored" : "path stored (not .clap)");
    break;
  case 0x20: refresh_plugins(); post_plugins(); break;
  case 0x40:                                   /* begin upload: [0x40, u32 total, name bytes] */
    if (n < 5) { post_text(2, "bad upload header"); break; }
    upload_size = (int)get_u32(b + 1);
    upload_have = 0;
    if (upload_size <= 0 || upload_size > OV_UPLOAD_MAX) {
      upload_size = 0;
      post_text(2, "CLAP too large for firmware upload (use media path)");
      break;
    }
    editor_path_from(b + 5, n - 5, path, (int)sizeof path);
    sanitize_upload_name(path);
    post_text(2, "upload ready");
    break;
  case 0x41:                                   /* chunk: [0x41, bytes...] */
    if (upload_size > 0) {
      int bytes = n - 1, room = OV_UPLOAD_MAX - upload_have;
      if (bytes > upload_size - upload_have) bytes = upload_size - upload_have;
      if (bytes > room) bytes = room;
      for (int i = 0; i < bytes; i++) upload_buf[upload_have + i] = b[1 + i];
      upload_have += bytes;
    }
    break;
  case 0x42:                                   /* finish: write the small CLAP into VIBE media */
    if (upload_size <= 0 || upload_have != upload_size) {
      post_text(2, "upload incomplete");
      break;
    }
    {
      int handle = vibe_media_create(upload_name, media_path, (int)sizeof media_path - 1);
      if (handle >= 0) {
        vibe_media_append(handle, upload_buf, upload_have);
        vibe_media_close(handle, 1);
        save_persisted();
        str_set(last_drop, (int)sizeof last_drop, media_path);
        post_text(2, "CLAP uploaded to VIBE media");
      } else {
        post_text(2, "media create failed");
      }
      upload_size = 0; upload_have = 0;
    }
    break;
  case 0x21: post_params(); break;
  case 0x22:
    if (n >= 9 && audio_slot >= 0) {
      uint32_t id = get_u32(b + 1);
      float value = float_from_bits(get_u32(b + 5));
      ov_clap_param_set(audio_slot, id, value, -1);
      post_text(2, "parameter set");
    } else {
      post_text(2, "no loaded CLAP plugin");
    }
    break;
  case 0x30:
    media_path[0] = 0; last_drop[0] = 0;
    vibe_store_delete("clap.path");
    post_text(2, "CLAP path cleared");
    break;
  default: break;
  }
}

void vibe_on_init(float sample_rate)
{
  SR = sample_rate;
  load_persisted();
  vibe_media_dropped(0, 0, 0, 0, 0);   /* opt in: a .clap dropped on the VIBE window comes as VIBE_EV_MEDIA */
  vibe_notes(VIBE_NOTES);
  vibe_params(PARAMS, P_COUNT);
  vibe_param_groups(GROUPS);
  vf_mode(VF_ON_HOLD);
  vf_clicks(1);                    /* optional: sliders/buttons also respond to plugin/emulator clicks */
  vibe_label(VB_K1, "MODE");
  vibe_label(VB_K2, "NEXT");
  vibe_label(VB_K3, "LOAD");
  vibe_label(VB_K4, "SCAN");
  vibe_label(VB_K5, "VIEW");
  vibe_label(VB_K6, "OFF");
  for (int i = 0; i < VOICES; i++) V[i].note = -1;
  env_update();
  if (media_path[0]) str_set(status, (int)sizeof status, "CLAP path restored from Editor");
  else str_set(status, (int)sizeof status, "built-in synth");
  refresh_plugins();
}

static const char *const HELP[] = {
  "PAGE 1 · SOUND", "KEYS / MIDI / DAW", "play 8 voices",
  "ENCODER 1-4", "cutoff / reso / attack / release", "ENCODER A", "volume",
  "DATA + ENTER", "edit the highlighted control", "K5", "switch page",
  "HOME", "this overview"
};
static const char *const HELP_CLAP[] = {
  "PAGE 2 · CLAP", "K1", "mode off / instrument / effect", "K2", "next plugin",
  "K3", "load selected plugin", "K4", "rescan CLAP_PATH", "K5", "switch page",
  "K6", "unload plugin", "HOME", "this overview"
};

void vibe_on_event(const vibe_event *e)
{
  if (e->type == VIBE_EV_EDITOR_DATA) { editor_data(e); return; }
  if (e->type == VIBE_EV_SAVE) { save_persisted(); return; }
  if (e->type == VIBE_EV_MEDIA && e->id == VIBE_MEDIA_EV_DROPPED) {
    char path[512];
    int pad = 0, x = 0, y = 0;
    if (vibe_media_dropped(path, (int)sizeof path - 1, &pad, &x, &y) >= 0 && is_clap_path(path)) {
      str_set(media_path, (int)sizeof media_path, path);
      str_set(last_drop, (int)sizeof last_drop, path);
      save_persisted();
      post_text(2, "dropped .clap path stored");
    } else {
      post_text(2, "drop ignored (not .clap)");
    }
    return;
  }
  int id, r = vf_event(e, &id);
  if (r == VF_CHANGED && id >= 100 && id < 100 + P_COUNT) {
    int p = id - 100;
    clamp_param(p, focus_value[p]);
    if (p == P_CUTOFF || p == P_RESO) filt_req++;
    if (p == P_ATTACK || p == P_RELEASE) env_req++;
    return;
  }
  if (r != VF_NO && r != VF_MOVED) return;

  if (e->type == VIBE_EV_BUTTON && e->down) {
    if (e->id == VB_HOME) { help = !help; return; }
    if (e->id == VB_RETURN) { help = 0; return; }
    if (e->id == VB_K5) { page = !page; return; }
    if (e->id == VB_K1) { set_role(role == OV_ROLE_OFF ? OV_ROLE_INSTRUMENT :
                                    role == OV_ROLE_INSTRUMENT ? OV_ROLE_EFFECT : OV_ROLE_OFF); return; }
    if (e->id == VB_K2) { select_next(); return; }
    if (e->id == VB_K3) { load_selected(); return; }
    if (e->id == VB_K4) { refresh_plugins(); return; }
    if (e->id == VB_K6) { unload_selected(); return; }
  }
#if OVATION_CLAP_HOST_API
  if (e->type == VIBE_EV_CLAP && e->id == VIBE_CLAP_EV_LIST) {
    plugin_count = ov_clap_count();
    if (selected >= plugin_count) selected = 0;
    if (plugin_count > 0) {
      ov_clap_plugin_info info;
      if (ov_clap_info(selected, &info) >= 0) {
        int i = 0;
        for (; i < 127 && info.name[i]; i++) selected_name[i] = info.name[i];
        selected_name[i] = 0;
      }
    }
    return;
  }
#endif
  switch (e->type) {
  case VIBE_EV_NOTE:
    queue_note(e->id, e->down ? (e->value > 0.0f ? e->value : 0.01f) : 0.0f);
    /* The host forwards incoming notes/MIDI to the CLAP instrument slot. */
    break;
  case VIBE_EV_PARAM:
    if (e->id == P_CUTOFF || e->id == P_RESO) filt_req++;
    if (e->id == P_ATTACK || e->id == P_RELEASE) env_req++;
    break;
  case VIBE_EV_ENCODER:
    if (e->id <= VE_A) {
      int p = e->id == VE_A ? P_VOLUME : e->id;
      const vibe_param *d = &PARAMS[p];
      if (clamp_param(p, vibe_param_get(p) + e->value * (d->max - d->min) / 100.0f)) {
        if (p == P_CUTOFF || p == P_RESO) filt_req++;
        if (p == P_ATTACK || p == P_RELEASE) env_req++;
      }
    }
    break;
  default: break;
  }
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
  (void)in;
  static float src_l[VIBE_MAX_BLOCK], src_r[VIBE_MAX_BLOCK];
  static float dry_l[VIBE_MAX_BLOCK], dry_r[VIBE_MAX_BLOCK];
  uint32_t fr = filt_req, er = env_req, w = qw;
  int slot, arole;

  VIBE_ACQUIRE();
  slot = audio_slot; arole = audio_role;
  if (fr != filt_done) vd_svf_set(&filt, vibe_param_get(P_CUTOFF), vibe_param_get(P_RESO), SR);
  if (er != env_done) env_update();
  for (uint32_t k = qr; k != w; k++) {
    if (q[k % QN].vel > 0.0f) note_on(q[k % QN].note, q[k % QN].vel);
    else note_off(q[k % QN].note);
  }
  VIBE_RELEASE();
  qr = w; filt_done = fr; env_done = er;

  float vol = vibe_param_get(P_VOLUME) * 0.25f;
  for (int n = 0; n < frames; n++) {
    float mix = 0.0f;
    for (int i = 0; i < VOICES; i++) {
      voice *v = &V[i];
      if (!v->env.stage) continue;
      float s = vd_saw(v->phase, v->dt);
      v->phase += v->dt;
      if (v->phase >= 1.0f) v->phase -= 1.0f;
      mix += vd_svf_tick(&v->f, &filt, s).lp * vd_env_next(&v->env) * v->vel;
    }
    src_l[n] = src_r[n] = vd_tanh(mix * vol);
  }

  if (slot >= 0) {
    if (arole == OV_ROLE_INSTRUMENT) {
      ov_clap_process(slot, 0, 0, src_l, src_r, frames);
    } else if (arole == OV_ROLE_EFFECT) {
      for (int n = 0; n < frames; n++) { dry_l[n] = src_l[n]; dry_r[n] = src_r[n]; }
      if (ov_clap_process(slot, src_l, src_r, src_l, src_r, frames) < 0) {
        for (int n = 0; n < frames; n++) { src_l[n] = dry_l[n]; src_r[n] = dry_r[n]; }
      }
    }
  }
  for (int n = 0; n < frames; n++) { out_l[n] = src_l[n]; out_r[n] = src_r[n]; }
}

static void draw_bar(int y, int p)
{
  const vibe_param *d = &PARAMS[p];
  float v = vibe_param_get(p), t = (v - d->min) / (d->max - d->min);
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  vg_text(d->name, 16, y, VG_MED, 0xB8BCC6, 0);
  vg_rect(140, y + 4, 300, 14, 0x2A2D35);
  vg_rect(140, y + 4, (int)(300.0f * t), 14, 0xFF60BE);
}

void vibe_on_draw(uint16_t *fb)
{
  (void)fb;
  post_finish();                  /* retry the Editor message the host could not take yet */
  if (help) {
    vg_controls(page ? "OVATION · CLAP" : "OVATION · SOUND",
                page ? HELP_CLAP : HELP,
                page ? (int)(sizeof HELP_CLAP / sizeof HELP_CLAP[0] / 2)
                     : (int)(sizeof HELP / sizeof HELP[0] / 2));
    return;
  }
  vg_clear(0x101114);
  vg_text("OVATION", 16, 12, VG_BIG, 0xF2F2F2, 0);
  vg_text(page ? "CLAP" : "SOUND", 400, 14, VG_BOLD, 0xFF60BE, 1);
  vg_text(page ? "K5 · SOUND" : "K5 · CLAP", 16, 292, VG_SMALL, 0x6A6E78, 0);

  vf_begin();
  if (!page) {
    for (int p = 0; p < P_COUNT; p++) {
      draw_bar(70 + p * 42, p);
      focus_value[p] = vibe_param_get(p);
      vf_value(100 + p, 140, 74 + p * 42, 300, 14, &focus_value[p],
               PARAMS[p].min, PARAMS[p].max, (PARAMS[p].max - PARAMS[p].min) / 100.0f);
      vf_encoder(p == P_VOLUME ? VE_A : p, 140, 74 + p * 42, 300, 14);
    }
  } else {
    char line[64];
    vg_text("HOST API", 16, 70, VG_MED, 0x8A909E, 0);
    vg_text(ov_clap_supported() ? "available" : "not available (see CLAP-HOST-API.md)",
            170, 70, VG_MED, ov_clap_supported() ? 0x7DFFB0 : 0xFFB26B, 0);
    vg_text("MODE", 16, 104, VG_MED, 0x8A909E, 0);
    vg_text(role == OV_ROLE_OFF ? "OFF" : role == OV_ROLE_INSTRUMENT ? "INSTRUMENT" : "EFFECT",
            170, 104, VG_MED, 0xF2F2F2, 0);
    vg_text("PLUGIN", 16, 138, VG_MED, 0x8A909E, 0);
    vg_text(selected_name, 170, 138, VG_MED, 0xF2F2F2, 0);
    vg_text("FOUND", 16, 172, VG_MED, 0x8A909E, 0);
    vg_text(vg_itoa(plugin_count, line), 170, 172, VG_MED, 0xF2F2F2, 0);
    vg_text("SLOT", 16, 206, VG_MED, 0x8A909E, 0);
    vg_text(vg_itoa(audio_slot, line), 170, 206, VG_MED, 0xF2F2F2, 0);
    if (audio_slot >= 0) {
      int n = ov_clap_param_count(audio_slot);
      vg_text("PARAMS", 16, 240, VG_MED, 0x8A909E, 0);
      vg_text(vg_itoa(n, line), 170, 240, VG_MED, 0xF2F2F2, 0);
    }
    vg_text(status, 16, 268, VG_SMALL, 0xB8BCC6, 0);
    vf_key(VB_K1, 16, 292, 70, 26);
    vf_key(VB_K2, 92, 292, 70, 26);
    vf_key(VB_K3, 168, 292, 70, 26);
    vf_key(VB_K4, 244, 292, 70, 26);
    vf_key(VB_K5, 320, 292, 70, 26);
    vf_key(VB_K6, 396, 292, 68, 26);
  }
  vf_end(0xFF60BE);
}
