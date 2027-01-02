/* test_local.c - oc_local round trips and crash-in-the-middle: a save interrupted
 * leaves either the old file or a stale .new; a truncated main file loads as a
 * fresh document. Run on the host (make test), no server needed. */
#include "oc_local.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f) { CHECK(0, "open %s", path); return; }
    CHECK(fputs(text, f) >= 0, "write %s", path);
    CHECK(fclose(f) == 0, "close %s", path);
}

int main(void)
{
    char dir[] = "/tmp/oclocalXXXXXX";
    CHECK(mkdtemp(dir) != NULL, "tmp dir");
    setenv("OC_LOCAL_DIR", dir, 1);

    json_t *l = oc_local_load();
    CHECK(json_is_object(l) && json_is_array(json_object_get(l, "servers")), "fresh doc");
    oc_local_set_server(l, "home", "http://h:4096", NULL, "secret");
    oc_local_set_server(l, "lab", "http://l:4096", "me", NULL);
    oc_local_set_server(l, "home", "http://h2:4096", NULL, "s2");
    oc_local_set_pick(l, "http://h2:4096", "model", "opencode/big-pickle");
    CHECK(oc_local_save(l) == 0, "save %s", oc_local_path());
    json_decref(l);

    l = oc_local_load();
    json_t *h = oc_local_server(l, "home");
    CHECK(json_array_size(json_object_get(l, "servers")) == 2 && h &&
          !strcmp(json_string_value(json_object_get(h, "base")), "http://h2:4096"), "reload");
    CHECK(!strcmp(oc_local_pick(l, "http://h2:4096", "model"), "opencode/big-pickle"), "pick survives reload");
    json_decref(l);

    /* Crash in the middle of a save: stale .new, truncated main file. */
    char tmp[600]; snprintf(tmp, sizeof tmp, "%s.new", oc_local_path());
    write_file(tmp, "{\"servers\": [{\"name\": \"half");
    write_file(oc_local_path(), "{\"servers\": [");
    l = oc_local_load();
    CHECK(json_is_object(l) && json_is_array(json_object_get(l, "servers")) &&
          json_array_size(json_object_get(l, "servers")) == 0, "truncated file loads fresh");
    oc_local_set_server(l, "after", "http://a:4096", NULL, NULL);
    CHECK(oc_local_save(l) == 0, "save after crash");
    json_decref(l);
    l = oc_local_load();
    CHECK(oc_local_server(l, "after") != NULL, "save after crash survives reload");
    json_decref(l);

    remove(oc_local_path());
    remove(tmp);
    rmdir(dir);
    return t_done("local");
}
