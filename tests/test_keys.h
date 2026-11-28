/*
 * The synthetic keyboard queue behind wm_hooks.key_poll, shared by the UI
 * tests that type into windows.
 */
#ifndef ETERNALSLUMBER_TESTS_TEST_KEYS_H
#define ETERNALSLUMBER_TESTS_TEST_KEYS_H

#include <stdbool.h>

#include "ui/wm.h"

typedef struct {
    int type, key, ch;
} Key;
static Key g_keys[64];
static int g_key_r, g_key_w;

static bool key_poll(int *type, int *key, int *ch)
{
    if (g_key_r == g_key_w)
        return false;
    *type = g_keys[g_key_r].type;
    *key = g_keys[g_key_r].key;
    *ch = g_keys[g_key_r].ch;
    g_key_r = (g_key_r + 1) % 64;
    return true;
}

static void push_key(int type, int key, int ch)
{
    g_keys[g_key_w] = (Key){type, key, ch};
    g_key_w = (g_key_w + 1) % 64;
}

static void key_tap(int vk, int ch)
{
    push_key(WM_KEY_DOWN, vk, ch);
    push_key(WM_KEY_UP, vk, ch);
}

#endif
