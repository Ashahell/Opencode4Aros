/* test_undo.c - a real undo with a message waiting, against a live `opencode serve` (tests/live/with-server.sh).
 *   test_undo BASE PASSWORD
 * The waiting message is admitted after the undo point but its id sorts before it, as a prompt from an
 * automation can, so only asking the server again tells the app that the undo removed it. */
#include "oc_app.h"
#include "oc_view.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static oc_app *A; static char sid[96], turn[96]; static int posted, server_left = -1;
static oc_store *st(void) { return oc_core_store(oc_app_core(A)); }
static int until(int (*c)(void), int ms) { for (int t = 0; t < ms / 10; t++) { oc_app_pump(A); if (c()) return 1; usleep(10000); } return 0; }
static int connected(void) { return !strcmp(oc_app_connection(A), "connected"); }
static int selected(void) { return *oc_app_selected(A) != 0; }
static int has_turn(void) { const char *t = oc_app_last_turn(A); if (t) snprintf(turn, sizeof turn, "%s", t); return t != NULL; }
static int idle(void) { return !oc_store_running(st(), sid) && !oc_app_busy(A); }
static int never(void) { return 0; }
static size_t waiting(void) { return json_array_size(oc_store_pending(st(), sid)); }
static int one_waits(void) { return waiting() == 1; }
static int none_waits(void) { return waiting() == 0; }
static int staged(void) { return *oc_app_reverted(A) != 0; }
static int cleared(void) { return !staged(); }
static int have_post(void) { return posted != 0; }
static int have_left(void) { return server_left >= 0; }
static void on_post(void *x, const oc_net_reply *r) { (void)x; posted = r->err == OC_NET_OK && r->status < 300 ? 1 : -r->status - 1; }
static void on_left(void *x, const oc_net_reply *r)
{ (void)x; json_t *j = r->body ? json_loads(r->body, 0, NULL) : NULL; server_left = r->status == 200 && j ? (int)json_array_size(json_object_get(j, "data")) : 99; json_decref(j); }
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) return 2;
    oc_core_cfg cfg = { .base = argv[1], .password = argv[2] };
    A = oc_app_new(&cfg);
    CHECK(A && oc_app_connect(A) == 0 && until(connected, 15000), "connected");
    CHECK(oc_app_new_session(A, "undo") == 0 && until(selected, 10000), "session");
    snprintf(sid, sizeof sid, "%s", oc_app_selected(A));
    CHECK(oc_app_prompt(A, "first") == 0 && until(has_turn, 15000), "first message");
    until(never, 1000); oc_app_abort(A); until(never, 1000); CHECK(until(idle, 20000), "session idle");
    char p[200]; snprintf(p, sizeof p, "/api/session/%s/prompt", sid);
    json_t *b = json_pack("{s:s,s:s,s:b}", "id", "msg_0000waiting", "text", "waits", "resume", 0);
    oc_send(oc_app_core(A), "POST", p, b, on_post, NULL); json_decref(b);
    CHECK(until(have_post, 10000) && posted == 1, "waiting message accepted (%d)", posted);
    CHECK(until(one_waits, 10000), "it waits in the app: %d", (int)waiting());
    CHECK(strcmp("msg_0000waiting", turn) < 0, "its id sorts before %s", turn);
    CHECK(oc_app_revert(A, turn) == 0 && until(staged, 10000), "undo staged (notice: %s, running %d)", oc_app_notice(A), oc_store_running(st(), sid));
    CHECK(oc_app_revert_commit(A) == 0 && until(cleared, 10000), "undo confirmed");
    until(none_waits, 4000);
    snprintf(p, sizeof p, "/api/session/%s/inbox", sid);
    oc_send(oc_app_core(A), "GET", p, NULL, on_left, NULL); until(have_left, 10000);
    CHECK(server_left == 0, "the server has none waiting: %d", server_left);
    CHECK((int)waiting() == server_left, "app and server agree: app %d, server %d", (int)waiting(), server_left);
    oc_app_free(A);
    return t_done("undo");
}
