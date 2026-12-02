/* tasknet.c - can a second exec task of one program use the C library and curl?
 * The parent starts a child process (CreateNewProc, no libpthread), both run malloc/free
 * loops at the same time, then the child runs a curl GET and both report back.
 *   tasknet URL */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <exec/ports.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void oc_aros_tls_task_exit(void);
struct job { struct Message m; const char *url; long status; int curl_rc; long churn; size_t bytes; };

static size_t sink(char *d, size_t s, size_t n, void *u) { ((struct job *)u)->bytes += s * n; (void)d; return s * n; }

static long churn(int rounds)
{
    long ok = 0;
    for (int r = 0; r < rounds; r++) {
        void *p[64];
        for (int i = 0; i < 64; i++) p[i] = malloc(16 + (i * 37 + r) % 2000);
        for (int i = 0; i < 64; i++) { if (p[i]) { memset(p[i], i, 16); ok++; } free(p[i]); }
    }
    return ok;
}

static void child(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    WaitPort(&me->pr_MsgPort);
    struct job *j = (struct job *)GetMsg(&me->pr_MsgPort);
    j->churn = churn(3000);
    CURL *c = curl_easy_init();
    if (c) {
        curl_easy_setopt(c, CURLOPT_URL, j->url);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, sink);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, j);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
        j->curl_rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &j->status);
        curl_easy_cleanup(c);
    } else j->curl_rc = -1;
    oc_aros_tls_task_exit();        /* closes this task's bsdsocket base */
    Forbid();                       /* the parent may unload us once it has the reply */
    ReplyMsg(&j->m);
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: tasknet URL\n"); return 20; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    struct MsgPort *reply = CreateMsgPort();
    struct job j; memset(&j, 0, sizeof j);
    j.m.mn_ReplyPort = reply; j.m.mn_Length = sizeof j; j.url = argv[1];
    struct Process *p = CreateNewProcTags(NP_Entry, (IPTR)child, NP_Name, (IPTR)"tasknet child",
                                          NP_StackSize, 262144, NP_Output, (IPTR)Output(), NP_CloseOutput, FALSE, TAG_END);
    if (!p) { printf("FAIL tasknet: CreateNewProc\n"); return 20; }
    PutMsg(&p->pr_MsgPort, &j.m);
    long mine = churn(3000);
    WaitPort(reply); GetMsg(reply);
    DeleteMsgPort(reply);
    printf("tasknet: parent churn=%ld child churn=%ld curl=%d status=%ld bytes=%lu\n",
           mine, j.churn, j.curl_rc, j.status, (unsigned long)j.bytes);
    int pass = mine == 192000 && j.churn == 192000 && j.curl_rc == 0 && j.status > 0;
    printf("%s tasknet\n", pass ? "PASS" : "FAIL");
    curl_global_cleanup();
    return pass ? 0 : 10;
}
