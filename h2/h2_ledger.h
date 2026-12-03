/* h2_ledger.h - budget accounting for one mode on one task: R = 4k rollouts and P = 3k
 * improvement sessions (a port of harness2/core/ledger.py, google-research/harness2 1cfe254,
 * Copyright 2026 Google LLC, Apache License 2.0). */
#ifndef H2_LEDGER_H
#define H2_LEDGER_H

#include <jansson.h>

typedef struct h2_entry { int session; char *label; double usd; int cached, attempts; } h2_entry;

typedef struct h2_ledger {
    char *mode, *task_id;
    int k;
    h2_entry *e;
    int n, cap;
} h2_ledger;

int    h2_expected_rollouts(int k);     /* 4k: k shared base + 2k candidates + k finals */
int    h2_expected_sessions(int k);     /* 3k: k INV + k DOM + k compositions */

h2_ledger *h2_ledger_new(const char *mode, const char *task_id, int k);
void   h2_ledger_free(h2_ledger *l);
void   h2_ledger_rollout(h2_ledger *l, const char *label, double usd, int cached);
void   h2_ledger_session(h2_ledger *l, const char *label, double usd, int cached, int attempts);
int    h2_ledger_R(const h2_ledger *l);
int    h2_ledger_P(const h2_ledger *l);
double h2_ledger_usd(const h2_ledger *l, int kind);   /* kind -1 all, 0 rollouts, 1 sessions; round(.., 6) */
/* NULL when the entries show exactly R=4k and P=3k with no duplicate label, else the
 * BudgetError text (malloc'd). */
char  *h2_ledger_check(const h2_ledger *l);
json_t *h2_ledger_dict(const h2_ledger *l);

#endif
