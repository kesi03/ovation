// SPDX-License-Identifier: Apache-2.0 — part of OVATION, see ../../CLAP-HOST-API.md.
#include "clap_bridge.h"

#if OVATION_CLAP_HOST_API
#include "vibe_clap.h"  /* supplied by the host when the proposed API ships */
#endif

static void ov_copy(char *dst, int max, const char *src)
{
  int i = 0;
  if (!dst || max <= 0) return;
  if (!src) { dst[0] = 0; return; }
  for (; i < max - 1 && src[i]; i++) dst[i] = src[i];
  dst[i] = 0;
}

static void ov_zero(float *p, int n)
{
  if (!p) return;
  for (int i = 0; i < n; i++) p[i] = 0.0f;
}

int ov_clap_supported(void)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_supported();
#else
  return 0;
#endif
}

int ov_clap_refresh(void)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_refresh();
#else
  return -1;
#endif
}

int ov_clap_count(void)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_count();
#else
  return 0;
#endif
}

int ov_clap_info(int index, ov_clap_plugin_info *out)
{
#if OVATION_CLAP_HOST_API
  vibe_clap_plugin_info native;
  int r = vibe_clap_info(index, &native);
  if (r < 0 || !out) return r < 0 ? r : -3;
  ov_copy(out->path, (int)sizeof out->path, native.path);
  ov_copy(out->id, (int)sizeof out->id, native.id);
  ov_copy(out->name, (int)sizeof out->name, native.name);
  ov_copy(out->vendor, (int)sizeof out->vendor, native.vendor);
  ov_copy(out->version, (int)sizeof out->version, native.version);
  out->flags = native.flags;
  return r;
#else
  (void)index; (void)out;
  return -1;
#endif
}

int ov_clap_load(int index, int role)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_load(index, role);
#else
  (void)index; (void)role;
  return -1;
#endif
}

int ov_clap_unload(int slot)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_unload(slot);
#else
  (void)slot;
  return -1;
#endif
}

int ov_clap_status(int slot, char *out, int max_bytes)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_status(slot, out, max_bytes);
#else
  (void)slot;
  ov_copy(out, max_bytes, "host CLAP API unavailable");
  return -1;
#endif
}

int ov_clap_process(int slot, const float *in_l, const float *in_r,
                    float *out_l, float *out_r, int frames)
{
#if OVATION_CLAP_HOST_API
  int r = vibe_clap_process(slot, in_l, in_r, out_l, out_r, frames);
  if (r < 0) { ov_zero(out_l, frames); ov_zero(out_r, frames); }
  return r;
#else
  (void)slot; (void)in_l; (void)in_r;
  ov_zero(out_l, frames); ov_zero(out_r, frames);
  return -1;
#endif
}

int ov_clap_note(int slot, int note, int on, float velocity, int frame)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_note(slot, note, on, velocity, frame);
#else
  (void)slot; (void)note; (void)on; (void)velocity; (void)frame;
  return -1;
#endif
}

int ov_clap_midi(int slot, uint8_t status, uint8_t d1, uint8_t d2, int frame)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_midi(slot, status, d1, d2, frame);
#else
  (void)slot; (void)status; (void)d1; (void)d2; (void)frame;
  return -1;
#endif
}

int ov_clap_param_count(int slot)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_param_count(slot);
#else
  (void)slot;
  return 0;
#endif
}

int ov_clap_param_info(int slot, int index, ov_clap_param_desc *out)
{
#if OVATION_CLAP_HOST_API
  vibe_clap_param_info native;
  int r = vibe_clap_param_info(slot, index, &native);
  if (r < 0 || !out) return r < 0 ? r : -3;
  out->id = native.id;
  ov_copy(out->name, (int)sizeof out->name, native.name);
  ov_copy(out->module, (int)sizeof out->module, native.module);
  out->min_value = native.min_value;
  out->max_value = native.max_value;
  out->default_value = native.default_value;
  out->flags = native.flags;
  return r;
#else
  (void)slot; (void)index; (void)out;
  return -1;
#endif
}

int ov_clap_param_get(int slot, uint32_t id, double *out_value)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_param_get(slot, id, out_value);
#else
  (void)slot; (void)id; (void)out_value;
  return -1;
#endif
}

int ov_clap_param_set(int slot, uint32_t id, double value, int frame)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_param_set(slot, id, value, frame);
#else
  (void)slot; (void)id; (void)value; (void)frame;
  return -1;
#endif
}

int ov_clap_param_text(int slot, uint32_t id, double value,
                       char *out, int max_bytes)
{
#if OVATION_CLAP_HOST_API
  return vibe_clap_param_text(slot, id, value, out, max_bytes);
#else
  (void)slot; (void)id; (void)value;
  ov_copy(out, max_bytes, "");
  return -1;
#endif
}
