/* h2_prompts.c - see h2_prompts.h. The composing functions follow prompts.py line by line; the
 * inline text of its f-strings is copied verbatim.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_prompts.h"
#include "h2_util.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define N(a) ((int)(sizeof(a) / sizeof *(a)))

static char *dupe(const char *s) { return strdup(s ? s : ""); }

static void set_err(char **err, char *msg) { if (err) { free(*err); *err = msg; } else free(msg); }

int h2_bench_from_json(h2_bench *bp, const json_t *j, char **err)
{
    struct { char **f; const char *key, *dflt; } fields[] = {
        { &bp->work, "work", NULL }, { &bp->domain_word, "domain_word", "domain" },
        { &bp->inv_levers, "inv_levers", "" }, { &bp->dom_levers, "dom_levers", "" },
        { &bp->yardstick, "yardstick", "" }, { &bp->deliverable_word, "deliverable_word", "deliverable" },
        { &bp->domain_guidance, "domain_guidance", "" }, { &bp->selection_checks, "selection_checks", "" },
        { &bp->selection_lead, "selection_lead", "" }, { &bp->selection_conformance, "selection_conformance", "full" },
        { &bp->prompt_pack, "prompt_pack", "adapt" },
    };
    memset(bp, 0, sizeof *bp);
    for (int i = 0; i < N(fields); i++) {
        const char *v = json_string_value(json_object_get(j, fields[i].key));
        if (!v && !fields[i].dflt) {
            set_err(err, strdup("BenchPrompts needs `work`"));
            h2_bench_free(bp);
            return -1;
        }
        *fields[i].f = dupe(v ? v : fields[i].dflt);
    }
    if (strcmp(bp->prompt_pack, "adapt") && strcmp(bp->prompt_pack, "tts")) {
        h2_sb b = { 0 };
        h2_sb_printf(&b, "BenchPrompts.prompt_pack must be 'adapt' or 'tts', got '%s'", bp->prompt_pack);
        set_err(err, h2_sb_take(&b));
        h2_bench_free(bp);
        return -1;
    }
    struct { const char *name, *value; } visible[] = {
        { "work", bp->work }, { "inv_levers", bp->inv_levers }, { "dom_levers", bp->dom_levers },
        { "yardstick", bp->yardstick }, { "domain_guidance", bp->domain_guidance },
        { "selection_checks", bp->selection_checks },
    };
    static const char *const bad[] = { "benchmark", "evaluation", "grader", "rubric", "score" };
    for (int i = 0; i < N(visible); i++) {
        char *low = dupe(visible[i].value);
        for (char *p = low; *p; p++) *p = (char)tolower((unsigned char)*p);
        for (int k = 0; k < N(bad); k++)
            if (strstr(low, bad[k])) {
                h2_sb b = { 0 };
                h2_sb_printf(&b, "BenchPrompts.%s must describe the WORK, not its measurement (found '%s'). "
                                 "Say what the practitioner needs.", visible[i].name, bad[k]);
                set_err(err, h2_sb_take(&b));
                free(low);
                h2_bench_free(bp);
                return -1;
            }
        free(low);
    }
    return 0;
}

void h2_bench_free(h2_bench *bp)
{
    char **f[] = { &bp->work, &bp->domain_word, &bp->inv_levers, &bp->dom_levers, &bp->yardstick,
                   &bp->deliverable_word, &bp->domain_guidance, &bp->selection_checks,
                   &bp->selection_lead, &bp->selection_conformance, &bp->prompt_pack };
    for (int i = 0; i < N(f); i++) { free(*f[i]); *f[i] = NULL; }
}

/* ---------------------------------------------------------------- shared pieces */

static char *work(const h2_bench *bp)
{
    char *w = h2_strip(bp->work);
    h2_sb b = { 0 };
    h2_sb_put(&b, "# THE WORK\n\n");
    h2_sb_put(&b, w);
    free(w);
    return h2_sb_take(&b);
}

static char *lens(const h2_bench *bp)
{
    char *body = h2_strip(bp->domain_guidance);
    h2_sb b = { 0 };
    if (*body) { h2_sb_put(&b, "# DOMAIN AND TASK LENS\n\n"); h2_sb_put(&b, body); }
    free(body);
    return h2_sb_take(&b);
}

static char *yardstick(const h2_bench *bp)
{
    char *y = h2_strip(bp->yardstick);
    h2_sb b = { 0 };
    if (*y) { h2_sb_put(&b, "# WHAT GOOD PROCESS LOOKS LIKE HERE\n\n"); h2_sb_put(&b, y); }
    free(y);
    return h2_sb_take(&b);
}

static int tts_refused(const h2_bench *bp, char **err)
{
    if (strcmp(bp->prompt_pack, "tts")) return 0;
    set_err(err, strdup("the \"tts\" prompt pack is not ported to AROS; use \"adapt\""));
    return 1;
}

/* the parts, owned ones freed after the join; NULL parts are left out (Python's *([...] if c else [])) */
static char *finish(int n, char **parts, const int *owned)
{
    h2_sb b = { 0 };
    int first = 1;
    for (int i = 0; i < n; i++) {
        if (!parts[i]) continue;
        if (!first) h2_sb_put(&b, "\n\n");
        h2_sb_put(&b, parts[i]);
        first = 0;
    }
    for (int i = 0; i < n; i++) if (owned[i]) free(parts[i]);
    return h2_tidy(h2_sb_take(&b));
}

/* ---------------------------------------------------------------- propose */

char *h2_prompt_propose(const h2_bench *bp, const char *dim, int k, int index, int round_t, char **err)
{
    if (strcmp(dim, "INV") && strcmp(dim, "DOM")) {
        h2_sb b = { 0 };
        h2_sb_printf(&b, "unknown proposal dimension '%s'; expected 'INV' or 'DOM'", dim);
        set_err(err, h2_sb_take(&b));
        return NULL;
    }
    if (!round_t && tts_refused(bp, err)) return NULL;
    int inv = !strcmp(dim, "INV");
    char *lev = h2_strip(inv ? bp->inv_levers : bp->dom_levers);
    const char *names[] = { "deliverable", "domain", "levers" };
    const char *vals[] = { bp->deliverable_word, bp->domain_word, lev };
    char *block = h2_format(inv ? h2_txt_inv_oc : h2_txt_dom_oc, 3, names, vals);
    free(lev);

    char *up = dupe(bp->domain_word);
    for (char *p = up; *p; p++) *p = (char)toupper((unsigned char)*p);
    const char *gn[] = { "domain_word", "DOMAIN_WORD_UPPER" };
    const char *gv[] = { bp->domain_word, up };
    char *gen = h2_format(h2_txt_generalize, 2, gn, gv);
    free(up);

    h2_sb where = { 0 };
    if (k > 1)
        h2_sb_printf(&where, "You are candidate %d of %d on this dimension, drawn independently from the "
                             "same evidence.", index, k);
    if (round_t)
        h2_sb_printf(&where, "\n\nThis is round %d. You are editing the checkpoint the previous "
                             "round produced, not the original harness, and the evidence includes every "
                             "earlier round. In this stage `KEEP_BASE` means leave that CURRENT checkpoint "
                             "unchanged; it never resets to the original harness.", round_t);
    char *w = h2_strip(h2_sb_take(&where));
    free(where.p);

    h2_sb how = { 0 };
    h2_sb_put(&how,
        "# HOW TO DECIDE WHAT TO CHANGE\n\n"
        "Every edit must trace to a moment in a trajectory. For each one ask: which run did "
        "what, and would this text have changed it? If you cannot name the moment, the edit "
        "is speculation and costs context for nothing. Prefer, in order:\n"
        "  1. a DIVERGENCE -- the runs disagreed, so the agent can already do it and just "
        "needs telling. This is the cheapest win.\n"
        "  2. a repeated concrete failure -- the same error or omission in every run.\n"
        "  3. a risk visible in a trajectory but not yet realised.\n"
        "Do not fix what the runs already got right, and do not restate what the harness "
        "already says clearly; duplicated instruction dilutes the rest.");
    if (*w) { h2_sb_put(&how, "\n\n"); h2_sb_put(&how, w); }
    free(w);
    h2_sb_put(&how,
        "\n\nDo not hedge toward an average or try to cover every base -- commit to the "
        "single most defensible version of your dimension. A later stage compares and "
        "merges.");

    char *y = yardstick(bp);
    char *parts[] = { "You are adapting an autonomous agent's harness.", work(bp), lens(bp), block, gen,
                      h2_sb_take(&how), *y ? y : NULL, (char *)h2_txt_answer_free,
                      (char *)h2_txt_evidence_boundary, (char *)h2_txt_surface_oc };
    int owned[] = { 0, 1, 1, 1, 1, 1, 1, 0, 0, 0 };
    if (!*y) free(y);
    return finish(N(parts), parts, owned);
}

/* ---------------------------------------------------------------- aggregate */

char *h2_prompt_aggregate(const h2_bench *bp, int k, int index, char **err)
{
    (void)index;
    if (tts_refused(bp, err)) return NULL;
    int n = 2 * k;
    h2_sb have = { 0 }, weigh = { 0 }, job = { 0 }, many = { 0 }, notes = { 0 };
    h2_sb_printf(&have,
        "# WHAT YOU HAVE\n\n"
        "%d rollout%s under the unmodified harness, and %d candidate "
        "harnesses -- %d on the INV dimension (how the agent works) and %d on the DOM "
        "dimension (what a practitioner knows). Each candidate was rolled out ONCE and you "
        "have that rollout.\n\n"
        "The candidates were sampled separately but share the same task, evidence and likely "
        "model biases. Agreement is support, not independent proof; contradiction is a reason "
        "to inspect the trajectories, not to vote.", k, k > 1 ? "s" : "", n, k, k);
    h2_sb_printf(&weigh,
        "# HOW TO WEIGH THE EVIDENCE\n\n"
        "The %d base rollout%s draws from ONE distribution -- "
        "read them as a set, not as %d separate stories.\n\n"
        "- A failure that repeats across the base set is a real property of the base harness "
        "and the strongest thing you can act on. A defect in 1/%d is noise, and an edit "
        "aimed at it is overfitting to one sample.\n"
        "- Each candidate has ONE rollout, so a single good or bad outcome is weak evidence "
        "either way. An edit earns its place when a SPECIFIC MOMENT in a trajectory shows "
        "the mechanism -- 'this looks like good practice' is not evidence; name the moment.\n"
        "- Judge the downside as heavily as the upside. The costliest failure on this work "
        "is a run that produces nothing; an edit that helps one rollout and risks emptiness "
        "elsewhere is a bad edit.\n"
        "- IF ANY ROLLOUT ASSOCIATED WITH AN EDIT PRODUCED NOTHING, say so explicitly in "
        "your notes and treat that edit as UNSAFE unless the rest of the evidence is "
        "overwhelming. Never merge an edit from a non-delivering rollout without stating "
        "why.", k, k > 1 ? "s are" : " is", k, k);
    h2_sb_put(&job,
        "# YOUR JOB\n\nCompose ONE harness. All of these are valid, judged only on what the "
        "rollouts support:\n"
        "- MERGE across candidates -- the expected outcome when an INV edit and a DOM edit each "
        "earn their place. Resolve the overlaps rather than concatenating.\n"
        "- ADOPT ONE WHOLESALE if a single candidate is simply the best state.\n"
        "- KEEP_BASE.\n\n");
    h2_sb_put(&job, h2_txt_keep_base);
    if (k > 1)
        h2_sb_printf(&many,
            "You are one of %d aggregators composing a final from this same evidence in "
            "parallel, and you will not see the others. Do not aim for the consensus answer -- "
            "commit to the harness you can defend.", k);
    h2_sb_printf(&notes,
        "# NOTES FORMAT\n\n"
        "In your single `<notes>` block, one line per decision, in this exact shape:\n\n"
        "    kept|revised|dropped -> <which edit> -> <the trajectory moment or base-set "
        "pattern that decided it, with counts where sets are involved, e.g. 'failed in "
        "%d/%d base rollouts'>\n\n"
        "A decision without evidence attached is a decision the next reader cannot audit.",
        k - 1 > 2 ? k - 1 : 2, k);
    char *y = yardstick(bp);
    char *parts[] = {
        "You are composing THE final harness for one piece of work. What you emit is what gets "
        "ADOPTED: it runs on this task, and if selected it enters this area's library where "
        "later tasks read it. Every rule that bound the candidate proposers binds you -- you "
        "are the last gate, and merging an edit launders it.",
        work(bp), lens(bp), h2_sb_take(&have), h2_sb_take(&weigh), h2_sb_take(&job), h2_sb_take(&many),
        *y ? y : NULL, (char *)h2_txt_answer_free, (char *)h2_txt_evidence_boundary,
        (char *)h2_txt_surface_oc, h2_sb_take(&notes),
    };
    int owned[] = { 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1 };
    if (!*y) free(y);
    return finish(N(parts), parts, owned);
}

/* ---------------------------------------------------------------- compose_round */

char *h2_prompt_compose_round(const h2_bench *bp, int t, int k, char **err)
{
    (void)err;
    int final = t >= k;
    h2_sb head = { 0 }, have = { 0 }, job = { 0 };
    h2_sb_printf(&head, "You are composing checkpoint %d of %d in a sequential adaptation loop.", t, k);
    h2_sb_put(&have,
        "# WHAT YOU HAVE\n\n"
        "The rollouts under the unmodified harness (the shared evidence, which does not change "
        "between rounds), this round's INV and DOM candidates with their rollouts, and every "
        "earlier round's candidates, checkpoints and trajectories. The previous checkpoint's "
        "own rollout is this round's on-policy evidence: it shows what the harness you are "
        "editing actually does.");
    if (t == 1)
        h2_sb_put(&have,
            "\n\nThis is the FIRST round, so the only evidence is the base rollouts and this "
            "round's two candidates.");
    h2_sb_put(&job, "# YOUR JOB\n\n");
    if (final) h2_sb_put(&job, "Compose THE FINAL harness, from the WHOLE history rather than just this round.\n");
    else h2_sb_printf(&job, "Compose checkpoint %d, which the next round will build on.\n", t);
    h2_sb_put(&job,
        "All of these are valid:\n"
        "- MERGE across rounds -- including a candidate REJECTED earlier, if a later rollout "
        "now argues for it.\n"
        "- REPRODUCE an earlier checkpoint verbatim, if that state was simply the best one "
        "and later rounds drifted away from it.\n"
        "- ADOPT this round's best candidate.\n"
        "- KEEP_BASE.\n\n");
    h2_sb_put(&job, h2_txt_keep_base);
    h2_sb_put(&job,
        "\n\nHere `KEEP_BASE` means keep the CURRENT checkpoint in `context/harness/` "
        "unchanged; it does not restore the original harness. In `<notes>`, identify which "
        "rounds' edits survive and which were dropped or restored.");
    char *parts[] = { h2_sb_take(&head), work(bp), lens(bp), h2_sb_take(&have), h2_sb_take(&job),
                      (char *)h2_txt_answer_free, (char *)h2_txt_evidence_boundary, (char *)h2_txt_surface_oc };
    int owned[] = { 1, 1, 1, 1, 1, 0, 0, 0 };
    return finish(N(parts), parts, owned);
}

/* ---------------------------------------------------------------- select */

char *h2_prompt_select(const h2_bench *bp, int n, const char *pool_kind, const char *assets_note, char **err)
{
    if (!pool_kind) pool_kind = "mixed";
    if (strcmp(pool_kind, "mixed") && strcmp(pool_kind, "finals")) {
        h2_sb b = { 0 };
        h2_sb_printf(&b, "unknown pool_kind '%s'; expected 'mixed' or 'finals'", pool_kind);
        set_err(err, h2_sb_take(&b));
        return NULL;
    }
    if (tts_refused(bp, err)) return NULL;
    h2_sb head = { 0 }, look = { 0 }, how = { 0 }, checks = { 0 };
    h2_sb_printf(&head, "You are choosing which of %d candidate answers should be delivered to the person "
                        "who asked for this work.", n);
    h2_sb_put(&look,
        "# WHAT YOU ARE LOOKING AT\n\n"
        "    context/task.md              the request, verbatim\n"
        "    context/source/             the material the work was done from\n"
        "    context/candidates/<id>.md  what that run PRODUCED -- the ");
    h2_sb_put(&look, bp->deliverable_word);
    h2_sb_put(&look, ", rendered\n");
    h2_sb_put(&look, assets_note ? assets_note : "");
    h2_sb_put(&look,
        "\n"
        "You are choosing between ARTIFACTS. You are not told how any of them was produced and "
        "you cannot see the runs that made them, so judge each one on what it is, against the "
        "request and the source -- never on how impressive or thorough it sounds.");
    h2_sb_put(&how, "# HOW TO DECIDE, IN THIS ORDER\n\n");
    char *lead = h2_strip(bp->selection_lead);
    if (*lead) h2_sb_printf(&how, "0. %s\n\n", lead);
    free(lead);
    h2_sb_printf(&how, "1. DELIVERY. Is every %s named by the instructions present, at the "
                       "requested path, in the requested form, with every named part?\n\n", bp->deliverable_word);
    if (strcmp(bp->selection_conformance, "value_only")) h2_sb_put(&how, h2_txt_conformance);
    h2_sb_put(&how,
        "3. FIDELITY. CHECK THE CLAIMS AGAINST `context/source/`, which holds the material the "
        "work was done from. Open it and verify the facts, data, names, figures and constraints "
        "a candidate asserts -- do not take its word for them, and do not settle for whether it "
        "sounds authoritative. Reject invented specifics. Where candidates disagree, the source "
        "decides it; where the source is silent, prefer the candidate that says so over the one "
        "that fills the gap confidently.\n\n"
        "4. INTERNAL CONSISTENCY. Does the artifact agree with itself? Totals that match their "
        "rows, figures that agree between a summary and the table it summarises, "
        "cross-references that resolve, counts that match the number of items actually present. "
        "A number that contradicts another number in the same artifact is a defect even when you "
        "cannot tell which one is wrong.\n\n"
        "5. OPERATIONAL FITNESS. Is this the right kind of artifact, and can the intended person "
        "or system actually use, run, open, import or act on it without reconstructing missing "
        "work? Judge this as the requester's downstream consumer, not as a reviewer wanting to "
        "be convinced -- an addition that helps a human read the file but breaks an importer is "
        "a cost, not a benefit.\n\n"
        "6. FINISH. No placeholders, TODOs, unresolved notes, broken references, empty required "
        "fields, visibly incomplete sections, or content that does not match its declared format. "
        "A renderer-truncation marker inserted for this comparison is not a defect in the original "
        "artifact; judge only what is actually visible.\n\n");
    if (strcmp(bp->selection_conformance, "full")) h2_sb_put(&how, h2_txt_value_tail);
    h2_sb_put(&how,
        "Length and polish are not merits in themselves. A shorter, correct, complete, "
        "exactly-shaped answer beats a longer one with a gap or an embellishment.");
    char *c = h2_strip(bp->selection_checks);
    if (*c) { h2_sb_put(&checks, "# WHAT CORRECTNESS MEANS FOR THIS WORK\n\n"); h2_sb_put(&checks, c); }
    free(c);
    char *parts[] = {
        h2_sb_take(&head), work(bp), lens(bp),
        (char *)(strcmp(pool_kind, "mixed") ? h2_txt_pool_finals_select : h2_txt_pool_mixed_select),
        h2_sb_take(&look), h2_sb_take(&how), h2_sb_take(&checks), (char *)h2_txt_answer_free_select,
        (char *)h2_txt_evidence_boundary_select,
        "# OUTPUT FORMAT\n\nFirst the reasoning, then the choice as the very last thing:\n\n"
        "<why>\nAt most 6 lines. Name the criterion that decided it, and the closest runner-up "
        "with the specific thing that cost it the pick. If you rejected a candidate on "
        "CONFORMANCE, say which field, column or section.\n</why>\n\n"
        "```choice\n<the id of the single candidate to submit>\n```",
    };
    int owned[] = { 1, 1, 1, 0, 1, 1, 1, 0, 0, 0 };
    return finish(N(parts), parts, owned);
}

/* ---------------------------------------------------------------- experience */

char *h2_prompt_experience(const h2_bench *bp, char **err)
{
    (void)err;
    char *parts[] = {
        "You are reading the complete record of one improvement round: a base harness, the "
        "edits proposed against it, the executions those edited harnesses produced, and which "
        "output was finally submitted. Write two things for a library that future work in this "
        "area reads before it makes its own edits.",
        work(bp), lens(bp),
        "# THE ADOPTED CANDIDATE IS NOT THE ONLY EVIDENCE\n\n"
        "Selection compared DELIVERABLES with the harnesses hidden, so the choice says which "
        "output read best -- not which edit worked. Treat every candidate as evidence. An edit "
        "that appeared only in a rejected candidate may still be the one that changed behavior "
        "for the better, and an edit inside the adopted candidate may have contributed nothing "
        "to why it was adopted. Read the trajectories, not the verdict.",
        "# WHAT EACH EDIT DID\n\n"
        "Diff every candidate harness against `context/base_harness/`. For each component any "
        "candidate changed, write one row: the component, what the edit actually changed, the "
        "observed difference in execution it produced, and a verdict.\n\n"
        "Verdicts are `helped`, `hurt`, `no observed effect` and `confounded`. Use "
        "`confounded` -- and prefer it -- whenever a candidate changed several components at "
        "once and no execution isolates one of them, or when a single rollout is all that "
        "stands behind the difference. A confounded row is a useful record; an invented "
        "attribution poisons the library for every later task. Cite the run and the point in "
        "the trajectory where behavior diverges. If two candidates changed the same component "
        "in different ways, say which forms were tried and what each produced.",
        "# THE ONE LESSON THAT TRANSFERS\n\n"
        "Now write at most one durable entry, and only if the edit rows support it.\n\n"
        "The `cue` describes the SHAPE OF SITUATION the lesson applies to, so it can fire on a "
        "different matter. Not this task's facts -- the pattern. The `lesson` is the operation "
        "to perform on a harness, stated so it can be applied and checked, and it must name "
        "the component it concerns.\n\n"
        "Too generic is useless ('be thorough'); too specific never fires again ('the fee rose "
        "to 250 on Jan 1'). Aim between: 'when an instrument performs several sequential acts "
        "and one of them terminates the actor's own authority, order them so the terminating "
        "act comes last'.\n\n"
        "The `evidence` field cites the edit rows the lesson rests on. A lesson resting only "
        "on `confounded` rows is a guess: narrow it to what the record does show, or decline. "
        "Adoption alone never establishes that an edit helped or will transfer. If the record "
        "shows no concrete, reusable execution contrast, write the single line NO_ENTRY in "
        "place of the <experience> block -- the edit rows are still worth writing.",
        (char *)h2_txt_answer_free, (char *)h2_txt_evidence_boundary,
        "# OUTPUT FORMAT\n\n"
        "<edits>\ncomponent: <name as it appears in the harness tree>\n"
        "candidates: <the labels that carried this edit>\n"
        "change: <what the edit did>\n"
        "observed: <the execution difference, and where you saw it>\n"
        "verdict: <helped|hurt|no observed effect|confounded>\n"
        "(repeat these five lines for each changed component)\n</edits>\n\n"
        "<experience>\ncue: <the shape of situation this applies to>\n"
        "lesson: <the transferable operation, naming the component>\n"
        "evidence: <the edit rows this rests on, and the execution contrast>\n"
        "confidence: <high|medium|low, and why>\n</experience>",
    };
    int owned[] = { 0, 1, 1, 0, 0, 0, 0, 0, 0 };
    return finish(N(parts), parts, owned);
}
