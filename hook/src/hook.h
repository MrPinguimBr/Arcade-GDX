#pragma once
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

extern FILE *g_log;
extern char g_dir[MAX_PATH];
extern char g_ini[MAX_PATH];
void hlog(const char *fmt, ...);
int iat_hook(HMODULE mod, const char *dll, const char *func, void *repl, void **orig);

// jvs.c
void jvs_reset(void);
void jvs_write(const void *buf, DWORD n);
DWORD jvs_read(void *buf, DWORD n);
void jvs_purge(DWORD flags);

// input.c
typedef struct {
    int test, service, coin1, coin2;
    uint8_t p1[2], p2[2];          // bytes de botões JVS por jogador
    uint16_t analog[8];
    int card;                      // tecla do cartão Banapass apertada
} input_state;
void input_init(void);
void input_poll(input_state *s);
void config_load(void);
int cfg_int(const char *sec, const char *key, int def);

// ipc.c / amauth.c
void *ipc_create(void);
void *amauth_create(const GUID *iid);

// patches.c
void patches_apply(HMODULE exe);
void net_hooks(HMODULE exe);
void video_hooks(HMODULE exe);
void exit_hooks(HMODULE exe);
void profile_start(void);

// ctrl.c
void server_notify(const char *path);
extern volatile LONG g_coin_events;
void card_game_said(const char *s);
void options_apply(HMODULE exe);
