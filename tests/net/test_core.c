/* test_core.c - ocore.h against a real `opencode serve`: connect, pump, a generated call
 * (ocapi_session_create) through the blocking transport, the store hearing about it, an
 * oc_send() callback, and oc_local round trips.  test_core BASE PASSWORD */
#include "ocore.h"
#include "oc_sys.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int got;
static void done(void *ctx, const oc_net_reply *r) { got = r->status; (void)ctx; }

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    oc_core_cfg cfg = { .base = argv[1], .password = argv[2] };
    oc_core *c = oc_init(&cfg);
    CHECK(c && oc_connect(c) == 0, "connect");
    unsigned what = 0;
    for (int i = 0; i < 300 && !(what & OC_TOUCH_LOCATION); i++) { what |= oc_pump(c); usleep(10000); }
    CHECK(what, "store changed after connect (%x)", what);
    /* a generated call through oc_net */
    oc_arena ar; oc_arena_init(&ar, 4096); oc_arena *a = &ar;
    json_t *doc = NULL; oc_err err; memset(&err, 0, sizeof err);
    ocapi_server_info_in in; memset(&in, 0, sizeof in);
    oc_ServerInfo info; memset(&info, 0, sizeof info);
    int rc = ocapi_server_info(oc_api(c), &in, a, &doc, &info, &err);
    CHECK(rc == 0 && info.version, "ocapi_server_info: rc=%d kind=%d version=%s", rc, err.kind, info.version ? info.version : "-");
    json_decref(doc);
    oc_arena_free(&ar);
    /* a session made by request shows up in the store through the event stream */
    json_t *body = json_pack("{s:s}", "title", "core test");
    oc_send(c, "POST", "/api/session", body, done, NULL);
    json_decref(body);
    int seen = 0;
    for (int i = 0; i < 500 && !seen; i++) {
        oc_pump(c);
        const char *id; json_t *v;
        json_object_foreach(oc_store_sessions(oc_core_store(c)), id, v)
            if (json_string_value(json_object_get(v, "title")) && !strcmp(json_string_value(json_object_get(v, "title")), "core test")) {
                seen = 1;
                char p[160]; snprintf(p, sizeof p, "/api/session/%s", id);
                oc_send(c, "DELETE", p, NULL, NULL, NULL);
            }
        usleep(10000);
    }
    CHECK(got == 200 && seen, "oc_send callback %d, store saw the session %d", got, seen);
    for (int i = 0; i < 50; i++) { oc_pump(c); usleep(10000); }
    oc_free(c);
    /* oc_local */
    char dir[] = "/tmp/oclocalXXXXXX";
    CHECK(mkdtemp(dir) != NULL, "tmp dir");
    setenv("OC_LOCAL_DIR", dir, 1);
    json_t *l = oc_local_load();
    oc_local_set_server(l, "home", "http://h:4096", NULL, "secret");
    oc_local_set_server(l, "lab", "http://l:4096", "me", NULL);
    oc_local_set_server(l, "home", "http://h2:4096", NULL, "s2");
    oc_local_set_pick(l, "http://h2:4096", "model", "nvidia/minimaxai/minimax-m3.1-flash");
    oc_local_set_pick(l, "http://h2:4096", "model", "opencode/big-pickle");
    oc_local_set_pick(l, "http://l:4096", "agent", "plan");
    CHECK(oc_local_save(l) == 0, "save %s", oc_local_path());
    json_decref(l);
    l = oc_local_load();
    json_t *h = oc_local_server(l, "home");
    CHECK(json_array_size(json_object_get(l, "servers")) == 2 && h &&
          !strcmp(json_string_value(json_object_get(h, "base")), "http://h2:4096"), "reload");
    CHECK(!strcmp(oc_local_pick(l, "http://h2:4096", "model"), "opencode/big-pickle") &&
          !strcmp(oc_local_pick(l, "http://l:4096", "agent"), "plan") && !*oc_local_pick(l, "http://l:4096", "model") &&
          !*oc_local_pick(l, "http://x", "model"), "picks per server survive a reload");
    CHECK(oc_local_remove_server(l, "lab") && !oc_local_server(l, "lab"), "remove");
    json_decref(l);
    remove(oc_local_path());
    rmdir(dir);
    curl_global_cleanup();
    return t_done("core");
}
