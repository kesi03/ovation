// SPDX-License-Identifier: Apache-2.0 — part of OVATION, see ../../CLAP-HOST-API.md.
// Thin firmware-facing wrapper around the proposed vibe_clap_* host imports.
//
// Set OVATION_CLAP_HOST_API to 1 only after the VIBE FM host ships the API
// described in ../../CLAP-HOST-API.md and sdk/include/vibe_clap.h exists.
// With the default 0 the app builds with today's SDK and stays playable using
// its built-in synth; none of the host imports are linked into the WASM.
#ifndef OVATION_CLAP_BRIDGE_H
#define OVATION_CLAP_BRIDGE_H

#include <stdint.h>

#ifndef OVATION_CLAP_HOST_API
#define OVATION_CLAP_HOST_API 0
#endif

/* Proposed SDK event; define it here so the app can compile before the host adds it. */
#ifndef VIBE_EV_CLAP
#define VIBE_EV_CLAP 20
#endif
#ifndef VIBE_CLAP_EV_LIST
#define VIBE_CLAP_EV_LIST         1
#define VIBE_CLAP_EV_LOADED       2
#define VIBE_CLAP_EV_UNLOADED     3
#define VIBE_CLAP_EV_PARAM_RESCAN 4
#define VIBE_CLAP_EV_ERROR        5
#endif

enum { OV_ROLE_OFF = 0, OV_ROLE_INSTRUMENT = 1, OV_ROLE_EFFECT = 2 };

typedef struct {
  char path[512];
  char id[128];
  char name[128];
  char vendor[128];
  char version[64];
  uint32_t flags;
} ov_clap_plugin_info;

typedef struct {
  uint32_t id;
  char name[128];
  char module[128];
  double min_value, max_value, default_value;
  uint32_t flags;
} ov_clap_param_desc;

int  ov_clap_supported(void);
int  ov_clap_refresh(void);
int  ov_clap_count(void);
int  ov_clap_info(int index, ov_clap_plugin_info *out);
int  ov_clap_load(int index, int role);
int  ov_clap_unload(int slot);
int  ov_clap_status(int slot, char *out, int max_bytes);
int  ov_clap_process(int slot, const float *in_l, const float *in_r,
                     float *out_l, float *out_r, int frames);
int  ov_clap_note(int slot, int note, int on, float velocity, int frame);
int  ov_clap_midi(int slot, uint8_t status, uint8_t d1, uint8_t d2, int frame);
int  ov_clap_param_count(int slot);
int  ov_clap_param_info(int slot, int index, ov_clap_param_desc *out);
int  ov_clap_param_get(int slot, uint32_t id, double *out_value);
int  ov_clap_param_set(int slot, uint32_t id, double value, int frame);
int  ov_clap_param_text(int slot, uint32_t id, double value,
                        char *out, int max_bytes);

#endif /* OVATION_CLAP_BRIDGE_H */
