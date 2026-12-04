/* oc_update.h - self-update for OpenCode on AROS (PLAN.md Phase 6).
 *
 * Feed: one JSON file per channel and target, e.g. <base>/dev/aros-x86_64.json:
 *   {channel, target, version, upstream_version, host_min, host_max, url, sha512, size, date,
 *    notes, sig}
 * sig is Ed25519 over oc_update_message() (tools/release/ocrelease.py builds the same bytes),
 * made with the release key; the app holds the public half (app/aros/update_key.h).
 *
 * Install folder layout (DIR is the program's folder, PROGDIR: on AROS):
 *   DIR/Update/...         the next version, unpacked; DIR/Update/.files lists its files and
 *                          DIR/Update/.ready holds its version once it is complete
 *   DIR/Previous/...       the files an applied update replaced, for oc_update_rollback()
 * oc_update_apply() runs while the app is not running (OCUpdate APPLY, or the app before it opens
 * anything). Files are moved one at a time; running it again after an interruption carries on. */
#ifndef OC_UPDATE_H
#define OC_UPDATE_H

#include <stddef.h>
#include <stdint.h>

#define OC_UPDATE_FEED_MAX (64 * 1024)
#define OC_UPDATE_ARCHIVE_MAX (256UL * 1024 * 1024)

typedef struct oc_update {
    char channel[32], target[48], version[32], upstream_version[32], host_min[32], host_max[32];
    char url[1024], sha512[129], date[40];
    unsigned long size;
    char *notes;               /* malloc'd, may be "" */
    uint8_t sig[64];
} oc_update;

/* Settings: ENV:OpenCode/update on AROS (else ENVARC:OpenCode/update), ~/.config/opencode/update on the host, "key=value"
 * lines: channel=stable|beta|dev, feed=URL with {channel} and {target}, ca=PEM bundle,
 * check=0 (the app does not look for updates by itself; the default is OC_UPDATE_CHECK, 1 unless the
 * build says otherwise). */
#define OC_UPDATE_DEFAULT_FEED "https://github.com/Ashahell/Opencode4Aros/releases/download/feed-{channel}/{target}.json"
typedef struct oc_update_cfg { char channel[32], feed[512], ca[512]; int check; } oc_update_cfg;
void oc_update_cfg_load(oc_update_cfg *c);                  /* defaults, then the settings file */
int  oc_update_cfg_set(oc_update_cfg *c, const char *key, const char *val);   /* 0, -1 unknown key */
void oc_update_feed_url(const oc_update_cfg *c, const char *target, char *out, size_t cap);
/* c->ca, else DIR/cacert.pem when it exists, else NULL (curl's default) */
const char *oc_update_cafile(const oc_update_cfg *c, const char *dir, char *buf, size_t cap);

/* Feed JSON -> u. 0, or -1 with err. oc_update_clear() frees notes. */
int  oc_update_parse(const char *json, size_t len, oc_update *u, char *err, size_t errlen);
void oc_update_clear(oc_update *u);
/* The signed bytes; returns their length (>= cap: too small), or 0 when a field holds a newline. */
size_t oc_update_message(const oc_update *u, char *buf, size_t cap);
/* 1 when sig is good for pub, else 0. */
int  oc_update_verify(const oc_update *u, const uint8_t pub[32]);
/* Dotted versions: <0, 0, >0 like strcmp ("0.10.0" > "0.9.1"; "1.0" == "1.0.0"). */
int  oc_version_cmp(const char *a, const char *b);
/* Is the OpenCode server's version inside a build's host range? host_min is the oldest server it
 * works with, host_max the first one it does not (both may be "": no bound; a leading 'v' on
 * server is skipped). 0 inside or unknown (server "" or NULL), -1 older than min, 1 max or newer. */
int  oc_update_host_check(const char *min, const char *max, const char *server);
/* SHA-512 of a file as 128 hex digits; 0, or -1. */
int  oc_sha512_file(const char *path, char hex[129]);

/* GET url into memory (max bytes, NUL-terminated) or into a file. cafile: PEM bundle for https,
 * NULL for curl's default. 0, or -1 with err. */
int  oc_update_get(const char *url, const char *cafile, size_t max, char **body, size_t *len,
                   char *err, size_t errlen);
int  oc_update_download(const char *url, const char *cafile, const char *path, unsigned long max,
                        char *err, size_t errlen);

/* Fetch and check the feed: signature, channel, target. Returns 1 when its version is newer than
 * current (u filled), 0 when not (u cleared), -1 with err. */
int  oc_update_check(const char *feed_url, const char *cafile, const uint8_t pub[32],
                     const char *channel, const char *target, const char *current,
                     oc_update *u, char *err, size_t errlen);
/* Download u's archive into DIR, check size and SHA-512, unpack into DIR/Update, mark it ready. */
int  oc_update_fetch(const oc_update *u, const char *cafile, const char *dir, char *err, size_t errlen);

/* Unpack an LHA archive (level 2 headers, -lh0- stored or -lh5- compressed) whose files all sit
 * under ROOT/ into DEST (ROOT/ removed), writing DEST/.files. Names with "..", ':', '\\' or empty parts are refused. */
int  oc_lha_unpack(const char *archive, const char *root, const char *dest, char *err, size_t errlen);

/* Version of a ready update in DIR/Update into ver, 1; 0 when there is none. */
int  oc_update_ready(const char *dir, char *ver, size_t cap);
/* Move DIR/Update into place, the replaced files into DIR/Previous. 0, or -1 with err. */
int  oc_update_apply(const char *dir, char *err, size_t errlen);
/* Put DIR/Previous back (files the update added are deleted). 0, or -1 with err. */
int  oc_update_rollback(const char *dir, char *err, size_t errlen);

#endif
