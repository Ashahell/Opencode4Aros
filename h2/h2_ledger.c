/* h2_ledger.c - see h2_ledger.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0. */
#include "h2_ledger.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int h2_expected_rollouts(int k) { return 4 * k; }
int h2_expected_sessions(int k) { return 3 * k; }

h2_ledger *h2_ledger_new(const char *mode, const char *task_id, int k)
{
    h2_ledger *l = calloc(1, sizeof *l);
    if (!l) return NULL;
    l->mode = strdup(mode ? mode : "");
    l->task_id = strdup(task_id ? task_id : "");
    l->k = k;
    return l;
}

void h2_ledger_free(h2_ledger *l)
{
    if (!l) return;
    for (int i = 0; i < l->n; i++) free(l->e[i].label);
    free(l->e);
    free(l->mode);
    free(l->task_id);
    free(l);
}

static void add(h2_ledger *l, int session, const char *label, double usd, int cached, int attempts)
{
    if (l->n == l->cap) {
        int c = l->cap ? l->cap * 2 : 16;
        h2_entry *e = realloc(l->e, (size_t)c * sizeof *e);
        if (!e) return;
        l->e = e;
        l->cap = c;
    }
    l->e[l->n++] = (h2_entry){ session, strdup(label ? label : ""), usd, cached, attempts };
}

void h2_ledger_rollout(h2_ledger *l, const char *label, double usd, int cached) { add(l, 0, label, usd, cached, 1); }
void h2_ledger_session(h2_ledger *l, const char *label, double usd, int cached, int attempts) { add(l, 1, label, usd, cached, attempts); }

static int count(const h2_ledger *l, int kind)
{
    int n = 0;
    for (int i = 0; i < l->n; i++) n += l->e[i].session == kind;
    return n;
}
int h2_ledger_R(const h2_ledger *l) { return count(l, 0); }
int h2_ledger_P(const h2_ledger *l) { return count(l, 1); }

/* round(x, 6): the correctly rounded decimal, read back */
static double round6(double x)
{
    char t[64];
    snprintf(t, sizeof t, "%.6f", x);
    return strtod(t, NULL);
}

double h2_ledger_usd(const h2_ledger *l, int kind)
{
    double s = 0;
    for (int i = 0; i < l->n; i++) if (kind < 0 || l->e[i].session == kind) s += l->e[i].usd;
    return round6(s);
}

#ifndef OC_BLOOD
static void labels(const h2_ledger *l, int kind, h2_sb *b)
{
    int any = 0;
    for (int i = 0; i < l->n; i++) {
        if (l->e[i].session != kind) continue;
        if (any) h2_sb_put(b, ", ");
        h2_sb_put(b, l->e[i].label);
        any = 1;
    }
    if (!any) h2_sb_put(b, "(none)");
}

#endif /* OC_BLOOD */

#ifndef OC_BLOOD
static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
char *h2_ledger_check(const h2_ledger *l)
{
    int want_r = h2_expected_rollouts(l->k), want_p = h2_expected_sessions(l->k);
    /* labels repeated within their kind, as a sorted set */
    char **d = calloc((size_t)l->n + 1, sizeof *d);
    int nd = 0;
    for (int i = 0; d && i < l->n; i++)
        for (int j = 0; j < l->n; j++)
            if (j != i && l->e[j].session == l->e[i].session && !strcmp(l->e[j].label, l->e[i].label)) {
                int seen = 0;
                for (int k = 0; k < nd; k++) seen |= !strcmp(d[k], l->e[i].label);
                if (!seen) d[nd++] = l->e[i].label;
                break;
            }
    if (d) qsort(d, (size_t)nd, sizeof *d, cmp_str);
    if (!nd && h2_ledger_R(l) == want_r && h2_ledger_P(l) == want_p) { free(d); return NULL; }
    h2_sb b = { 0 };
    h2_sb_printf(&b, "%s-%d %s: R=%d (want %d), P=%d (want %d)\n  rollouts: ", l->mode, l->k, l->task_id,
                 h2_ledger_R(l), want_r, h2_ledger_P(l), want_p);
    labels(l, 0, &b);
    h2_sb_put(&b, "\n  sessions: ");
    labels(l, 1, &b);
    if (nd) {
        h2_sb_put(&b, "\n  DUPLICATE labels: [");
        for (int i = 0; i < nd; i++) h2_sb_printf(&b, "%s'%s'", i ? ", " : "", d[i]);
        h2_sb_put(&b, "] -- a repeated label means two stages "
                      "wrote the same run id and one silently overwrote the other, so a "
                      "candidate the ledger counts was never actually produced");
    }
    free(d);
    return h2_sb_take(&b);
}

#endif /* OC_BLOOD */

json_t *h2_ledger_dict(const h2_ledger *l)
{
    json_t *ro = json_array(), *se = json_array();
    long attempts = 0;
    for (int i = 0; i < l->n; i++) {
        json_array_append_new(l->e[i].session ? se : ro, json_string(l->e[i].label));
        if (l->e[i].session) attempts += l->e[i].attempts;
    }
    return json_pack("{s:s,s:s,s:i,s:i,s:i,s:i,s:I,s:i,s:f,s:f,s:f,s:o,s:o}",
                     "mode", l->mode, "task_id", l->task_id, "k", l->k,
                     "R", h2_ledger_R(l), "expected_R", h2_expected_rollouts(l->k),
                     "P", h2_ledger_P(l), "session_attempts", (json_int_t)attempts,
                     "expected_P", h2_expected_sessions(l->k),
                     "usd", h2_ledger_usd(l, -1), "rollout_usd", h2_ledger_usd(l, 0),
                     "session_usd", h2_ledger_usd(l, 1), "rollouts", ro, "sessions", se);
}
