/* oc_version.h - the AROS release version, shared by OpenCode and OCUpdate (one archive, one version). */
#ifndef OC_VERSION_H
#define OC_VERSION_H
#ifndef OC_APP_VERSION                /* test builds may set it (-DOC_APP_VERSION=\"x\") */
#define OC_APP_VERSION "0.8.2"
#endif
#ifndef OC_APP_DATE
#define OC_APP_DATE "04.12.2026"
#endif
/* The OpenCode servers this release works with: OC_HOST_MIN and newer, older than OC_HOST_MAX
 * (oc_update_host_check). Signed into the feed as host_min and host_max by ci/release.sh. */
#ifndef OC_HOST_MIN
#define OC_HOST_MIN "2.4.0"
#endif
#ifndef OC_HOST_MAX
#define OC_HOST_MAX "2.5.0"
#endif
#endif
