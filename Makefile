# OpenCode for AROS - top-level build.
#   make test        Linux unit + replay tests under ASan/UBSan
#   make BLOOD=1 ... the same with the Blood modules in blood/ in place of the C diff and
#                    parser (output in build/host-blood; plain make builds the C ones as before)
#   make fuzz        libFuzzer targets for FUZZ_SECS seconds each (clang; bwrap for fuzz_lha)
#   make fuzz-replay the committed fuzz corpus as a regression test (part of make test)
#   make fuzz-merge  minimize build/host/corpus into tests/fuzz/corpus
#   make gen         regenerate ocore/gen from upstream/packages/protocol/openapi.json
#   make gen-check   regenerate into a temp dir and fail on any diff (also the golden spec)
#   make aros        cross build libocore.a and the AROS test programs (gates: r12, libpthread)
#   make docs        OpenCode.guide and OpenCode.html from docs/OpenCode.md (tools/docgen.py)
#   make lha         AROS release archive in build/dist
#   make aros-test   run the AROS test programs on the QEMU lane (ci/aros-test.sh)
#   make apidiff OLD=x.json   API diff against the pinned spec (tools/apidiff/bound.txt)
#   make record      refresh tests/fixtures from a throwaway local opencode serve

UPSTREAM     := upstream
SPEC         := $(UPSTREAM)/packages/protocol/openapi.json
UPSTREAM_TAG := $(shell git -C $(UPSTREAM) describe --tags --exact-match 2>/dev/null || git -C $(UPSTREAM) rev-parse --short HEAD 2>/dev/null)
FIXTURES     := $(UPSTREAM)/packages/core/test/fixture
PY           := python3

CC       ?= cc
FUZZCC   ?= clang
SAN      := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
WARN     := -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
HOSTCFLAGS := -std=gnu99 -g -O1 $(WARN)
HOSTLIBS := -ljansson -lcrypto

B        := build/host

# ---------------------------------------------------------------- blood
# BLOOD=1 builds the host programs with the Blood modules in blood/ (the diff, blood/bd.blood,
# the event-stream parser, blood/bs.blood, and the -lh5- decoder, blood/bl.blood) in place of
# the C ones; plain make builds the C ones exactly as before, and no release uses Blood.
# app/oc_diff.c, the parser part of ocore/src/oc_sse.c and the lh5_* decoder in
# ocore/src/oc_update.c compile to nothing under -DOC_BLOOD; blood/glue_diff.c, blood/glue_sse.c,
# blood/glue_lh5.c and the Blood static library provide the functions, under one lock
# (blood/ocb_lock.c). Output goes to build/host-blood. The *_tsan programs stay C: they do not
# use HOSTCFLAGS.
BLOOD_BIN ?= $(HOME)/.blood/bin/blood
BLOOD_SRC := blood/package.blood blood/ba.blood blood/bb.blood blood/bc.blood blood/bd.blood blood/be.blood blood/bf.blood blood/bj.blood blood/bl.blood blood/bg.blood blood/bk.blood blood/bm.blood blood/bn.blood blood/bo.blood blood/bp.blood blood/bq.blood blood/br.blood blood/bs.blood blood/bt.blood blood/bu.blood blood/bv.blood blood/bw.blood blood/bx.blood blood/by.blood blood/bz.blood blood/bh.blood blood/bi.blood blood/hl.blood blood/hc.blood blood/hd.blood
ifeq ($(BLOOD),1)
B          := build/host-blood
HOSTCFLAGS += -DOC_BLOOD
BLOOD_TEST := $(B)/libocbglue.a $(B)/blood/libocb.a
BLOOD_LINK := -lm
else
BLOOD_TEST :=
BLOOD_LINK :=
endif
BLOOD_OUT  := $(B)/blood

OCORE_SRC := ocore/src/oc_rt.c ocore/src/oc_noise.c
GEN_SRC  := ocore/gen/oc_types.c ocore/gen/oc_api.c
GOLDEN   := tests/ocgen/golden

TESTS    := $(B)/test_rt $(B)/test_golden $(B)/test_noise $(B)/test_replay $(B)/test_store $(B)/test_sse $(B)/test_connect $(B)/test_net $(B)/test_ws $(B)/test_view $(B)/test_diff $(B)/test_h2_tree $(B)/test_h2_oc $(B)/test_h2_guard $(B)/test_h2_prompts $(B)/test_h2_core $(B)/test_h2_lib $(B)/test_h2_report $(B)/test_h2_select $(B)/test_mfs $(B)/test_mproc $(B)/test_update $(B)/test_big $(B)/test_local
FUZZ_T   := event link decode sse store update lha diff view mfs
FOLDS    := tests/fixtures/store/folds-2.7.0.json
NET_SRC  := ocore/src/oc_net.c ocore/src/oc_sys.c ocore/src/oc_sse.c ocore/src/oc_ws.c
CORE_SRC := ocore/src/ocore.c ocore/src/oc_local.c ocore/src/oc_store.c $(NET_SRC) $(GEN_SRC) ocore/src/oc_rt.c

.PHONY: all test test-live fuzz fuzz-replay fuzz-merge gen gen-check apidiff record aros aros-dell lha aros-test docs clean
all: test

# ---------------------------------------------------------------- generator
gen:
	$(PY) tools/ocgen/ocgen.py $(SPEC) --out ocore/gen --upstream-tag $(UPSTREAM_TAG)
	$(PY) tools/ocgen/ocgen.py tests/ocgen/mini-openapi.json --out $(GOLDEN) >/dev/null

gen-check:
	@t=$$(mktemp -d); \
	$(PY) tools/ocgen/ocgen.py $(SPEC) --out $$t/gen --upstream-tag $(UPSTREAM_TAG) >/dev/null && \
	$(PY) tools/ocgen/ocgen.py tests/ocgen/mini-openapi.json --out $$t/golden >/dev/null && \
	diff -r ocore/gen $$t/gen && diff -r $(GOLDEN) $$t/golden; rc=$$?; rm -rf $$t; \
	if [ $$rc = 0 ]; then echo "PASS gen-check: ocore/gen and golden match the generator"; \
	else echo "FAIL gen-check: run 'make gen' and commit the result"; fi; exit $$rc

# ---------------------------------------------------------------- host tests
$(B):
	mkdir -p $@

# ---------------------------------------------------------------- blood modules (BLOOD=1)
# The header comes out of the same build as the library, so it only waits for it: two targets
# on one rule would start two Blood builds at once under -j. Each AROS target keeps its own
# header (blood/aros.sh), as they differ.
$(BLOOD_OUT)/libocb.a: $(BLOOD_SRC)
	mkdir -p $(BLOOD_OUT)
	cd blood && BLOOD_JOBS=2 $(BLOOD_BIN) build --staticlib --emit-header $(CURDIR)/$(BLOOD_OUT)/ocb.h -o $(CURDIR)/$(BLOOD_OUT)/libocb.a
$(BLOOD_OUT)/ocb.h: $(BLOOD_OUT)/libocb.a ;

# The C side, with the same sanitizer flags as the programs that link it.
$(B)/glue_diff.o: blood/glue_diff.c blood/ocb_lock.h app/oc_diff.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iapp -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_sse.o: blood/glue_sse.c blood/ocb_lock.h ocore/include/oc_sse.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_lh5.o: blood/glue_lh5.c blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iblood -I$(BLOOD_OUT) -c $< -o $@

$(B)/ocb_lock.o: blood/ocb_lock.c blood/ocb_lock.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -c $< -o $@

$(B)/glue_ws.o: blood/glue_ws.c blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_mfs.o: blood/glue_mfs.c blood/ocb_lock.h ocore/include/oc_mfs.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_mproc.o: blood/glue_mproc.c blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_update.o: blood/glue_update.c blood/ocb_lock.h ocore/include/oc_update.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_why.o: blood/glue_why.c blood/ocb_lock.h ocore/include/ocore.h ocore/include/oc_net.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_noise.o: blood/glue_noise.c blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_conn.o: blood/glue_conn.c blood/ocb_lock.h ocore/include/oc_sse.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_form.o: blood/glue_form.c blood/ocb_lock.h app/oc_form.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iapp -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_local.o: blood/glue_local.c blood/ocb_lock.h ocore/include/oc_local.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_view.o: blood/glue_view.c blood/ocb_lock.h app/oc_view.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iapp -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_app.o: blood/glue_app.c blood/ocb_lock.h ocore/include/oc_rt.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_rt.o: blood/glue_rt.c blood/ocb_lock.h ocore/include/oc_rt.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_store.o: blood/glue_store.c blood/ocb_lock.h ocore/include/oc_store.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_rexx.o: blood/glue_rexx.c blood/ocb_lock.h blood/ocb_store.h app/oc_rexx.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Iapp -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_net.o: blood/glue_net.c blood/ocb_lock.h ocore/include/oc_net.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_worker.o: blood/glue_worker.c blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_hdiff.o: blood/glue_hdiff.c blood/ocb_lock.h h2/h2_diff.h h2/h2_util.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_context.o: blood/glue_context.c blood/ocb_lock.h h2/h2_context.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_ledger.o: blood/glue_ledger.c blood/ocb_lock.h h2/h2_ledger.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_tree.o: blood/glue_tree.c blood/ocb_lock.h h2/h2_tree.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -I$(BLOOD_OUT) -c $< -o $@

$(B)/glue_h2.o: blood/glue_h2.c blood/ocb_lock.h h2/h2_guard.h h2/h2_util.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -I$(BLOOD_OUT) -c $< -o $@

$(B)/libocbglue.a: $(B)/glue_diff.o $(B)/glue_sse.o $(B)/glue_lh5.o $(B)/glue_ws.o $(B)/glue_mfs.o $(B)/glue_mproc.o $(B)/glue_update.o $(B)/glue_why.o $(B)/glue_noise.o $(B)/glue_conn.o $(B)/glue_app.o $(B)/glue_view.o $(B)/glue_local.o $(B)/glue_form.o $(B)/glue_rt.o $(B)/glue_store.o $(B)/glue_rexx.o $(B)/glue_net.o $(B)/glue_worker.o $(B)/glue_h2.o $(B)/glue_tree.o $(B)/glue_ledger.o $(B)/glue_context.o $(B)/glue_hdiff.o $(B)/ocb_lock.o
	rm -f $@ && ar rcs $@ $^

# make BLOOD=1 blood-locktest: two tasks, one in the diff and one in the parser. The second
# program has no lock and must fail with two tasks inside Blood, or the test proves nothing.
LOCK_SRC := blood/locktest.c blood/glue_diff.c blood/glue_sse.c blood/ocb_lock.c ocore/src/oc_sys.c
$(B)/locktest $(B)/locktest-nolock: $(LOCK_SRC) blood/ocb_lock.h $(BLOOD_OUT)/ocb.h | $(B)
	$(CC) $(HOSTCFLAGS) -DOCB_TEST $(if $(findstring nolock,$@),-DOCB_NO_LOCK) -Iapp -Iocore/include -Iblood -I$(BLOOD_OUT) $(LOCK_SRC) \
	  $(BLOOD_OUT)/libocb.a -ljansson -lcurl -lpthread -lm -o $@

.PHONY: blood-locktest
blood-locktest: $(B)/locktest $(B)/locktest-nolock
	$(B)/locktest
	$(B)/locktest-nolock >$(B)/locktest-nolock.out; [ $$? = 20 ] && grep -q 'highest inside 2' $(B)/locktest-nolock.out && echo 'PASS locktest sees a missing lock'

# make BLOOD=1 blood-lh5test: the C and the Blood -lh5- decoders compared on 50000+ inputs
# (blood/lh5test.c). It includes ocore/src/oc_update.c for the C decoder, so this rule must
# not use HOSTCFLAGS: under BLOOD=1 that carries -DOC_BLOOD, which would empty the C side.
$(B)/lh5test: blood/lh5test.c blood/glue_lh5.c blood/ocb_lock.c ocore/src/oc_noise.c ocore/src/oc_sys.c $(BLOOD_OUT)/ocb.h $(BLOOD_OUT)/libocb.a | $(B)
	$(CC) -std=gnu99 -g -O1 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers $(SAN) -Iocore/include -Iblood -I$(BLOOD_OUT) blood/lh5test.c blood/glue_lh5.c blood/ocb_lock.c ocore/src/oc_noise.c ocore/src/oc_sys.c $(BLOOD_OUT)/libocb.a -lcurl $(HOSTLIBS) -lm -o $@

$(B)/lh5enc: tools/lha/lh5enc.c | $(B)
	$(CC) -O2 -o $@ $<

.PHONY: blood-lh5test
blood-lh5test: $(B)/lh5test $(B)/lh5enc
	$(B)/lh5test $(B)/lh5enc

# make BLOOD=1 blood-storetest: the C store and the Blood store run the same scenarios
# (blood/storecases.py) and must print the same state and requests after every step.
$(B)/storerun-c: blood/storerun.c ocore/src/oc_store.c ocore/include/oc_store.h | $(B)
	$(CC) -std=gnu11 -g -O1 -Wall -Wextra -Wno-unused-parameter $(SAN) -Iocore/include blood/storerun.c ocore/src/oc_store.c -ljansson -o $@

$(B)/storerun: blood/storerun.blood blood/bt.blood blood/bj.blood | $(B)
	cd blood && BLOOD_JOBS=2 $(BLOOD_BIN) build storerun.main -o $(CURDIR)/$@

.PHONY: blood-storetest
blood-storetest: $(B)/storerun-c $(B)/storerun
	python3 blood/storecases.py make $(B)/store.cases
	ASAN_OPTIONS=detect_leaks=0 $(B)/storerun-c $(B)/store.cases >$(B)/store.c.out
	$(B)/storerun <$(B)/store.cases >$(B)/store.blood.out
	python3 blood/storecases.py diff $(B)/store.cases $(B)/store.c.out $(B)/store.blood.out

$(B)/test_rt: tests/unit/test_rt.c ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_golden: tests/unit/test_golden.c $(GOLDEN)/oc_types.c $(GOLDEN)/oc_api.c ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(GOLDEN) -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_noise: tests/unit/test_noise.c ocore/src/oc_noise.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_replay: tests/unit/test_replay.c $(GEN_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_mfs: tests/unit/test_mfs.c ocore/src/oc_mfs.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_local: tests/unit/test_local.c ocore/src/oc_local.c | $(B)
	$(CC) $(filter-out -DOC_BLOOD,$(HOSTCFLAGS)) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) -o $@

# test_update and ocupdate get the Blood -lh5- decoder under BLOOD=1, like every program that
# links ocore/src/oc_update.c (the replay_ fuzz targets below, through FZBLOOD_*)
$(B)/test_update: tests/unit/test_update.c ocore/src/oc_update.c ocore/src/oc_noise.c ocore/src/oc_sys.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -lcurl $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/ocupdate: app/ocupdate.c ocore/src/oc_update.c ocore/src/oc_noise.c ocore/src/oc_sys.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iapp -DOC_UPDATE_TARGET='"host"' -DOC_UPDATE_KEY_FILE='"../tests/fixtures/update/test_key.h"' $^ -lcurl $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_mproc: tests/unit/test_mproc.c ocore/src/oc_mproc.c ocore/src/oc_mfs.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/ocworker: worker/ocworker.c ocore/src/oc_mproc.c ocore/src/oc_mfs.c ocore/src/oc_noise.c ocore/src/oc_sys.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include $^ $(HOSTLIBS) -lcurl $(BLOOD_LINK) -o $@

$(B)/test_store: tests/unit/test_store.c ocore/src/oc_store.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -ljansson $(BLOOD_LINK) -o $@

$(B)/test_sse: tests/unit/test_sse.c ocore/src/oc_sse.c ocore/src/oc_store.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -ljansson $(BLOOD_LINK) -o $@

$(B)/test_net: tests/net/test_net.c $(NET_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/test_connect: tests/net/test_connect.c $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_core: tests/net/test_core.c $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

WS_SRC   := ocore/src/oc_ws.c ocore/src/oc_sys.c

APP_SRC  := app/oc_app.c app/oc_view.c app/oc_form.c app/oc_diff.c app/oc_rexx.c

$(B)/test_app: tests/live/test_app.c $(APP_SRC) $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Iapp -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_undo: tests/live/test_undo.c $(APP_SRC) $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Iapp -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_big: tests/unit/test_big.c app/oc_view.c app/oc_form.c ocore/src/oc_store.c ocore/src/oc_rt.c | $(B)
	$(CC) $(filter-out -DOC_BLOOD,$(HOSTCFLAGS)) -O2 -Iocore/include -Iapp -Itests/unit $^ $(HOSTLIBS) -lm -o $@

$(B)/test_view: tests/unit/test_view.c app/oc_view.c app/oc_form.c ocore/src/oc_store.c ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iapp -Itests/unit $^ $(HOSTLIBS) -lm -o $@

$(B)/test_diff: tests/unit/test_diff.c app/oc_diff.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iapp -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_h2_tree: tests/unit/test_h2_tree.c h2/h2_tree.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_h2_oc: tests/unit/test_h2_oc.c h2/h2_oc.c h2/h2_tree.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_h2_guard: tests/unit/test_h2_guard.c h2/h2_guard.c h2/h2_util.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/test_h2_prompts: tests/unit/test_h2_prompts.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) $(BLOOD_LINK) -o $@

# the Harness² modules the session programs share
H2LIB    := h2/h2_seq.c h2/h2_par.c h2/h2_select.c h2/h2_lbench.c h2/h2_stage.c h2/h2_proposer.c h2/h2_srv.c h2/h2_context.c \
            h2/h2_diff.c h2/h2_ledger.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c h2/h2_oc.c h2/h2_tree.c \
            h2/h2_lib.c h2/h2_report.c
H2CORE   := h2/h2_ledger.c h2/h2_context.c h2/h2_diff.c h2/h2_oc.c h2/h2_tree.c h2/h2_prompts_text.c h2/h2_util.c \
            h2/h2_lib.c h2/h2_report.c

$(B)/test_h2_core: tests/unit/test_h2_core.c $(H2CORE) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -lm $(BLOOD_LINK) -o $@

$(B)/h2run: h2/h2run.c h2/h2_srv.c h2/h2_guard.c h2/h2_util.c h2/h2_oc.c h2/h2_tree.c $(NET_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/test_h2_select: tests/unit/test_h2_select.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include -Itests/unit $^ $(HOSTLIBS) -lm -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/h2prop: h2/h2prop.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/h2seq: h2/h2seq.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lm -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/test_h2_lib: tests/unit/test_h2_lib.c $(H2CORE) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -lm $(BLOOD_LINK) -o $@

$(B)/test_h2_report: tests/unit/test_h2_report.c $(H2CORE) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -lm $(BLOOD_LINK) -o $@

$(B)/h2par: h2/h2par.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lm -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/test_ws: tests/net/test_ws.c $(WS_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -lcurl -lpthread $(BLOOD_LINK) -o $@

$(B)/test_ws_tsan: tests/net/test_ws.c $(WS_SRC) | $(B)
	$(CC) -std=gnu99 -g -O1 -fsanitize=thread -Iocore/include -Itests/unit $^ -lcurl -lpthread -o $@

$(B)/test_net_tsan: tests/net/test_net.c $(NET_SRC) | $(B)
	$(CC) -std=gnu99 -g -O1 -fsanitize=thread -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread -o $@

test: $(TESTS) $(B)/h2seq $(B)/test_net_tsan $(B)/test_ws_tsan $(addprefix $(B)/replay_,$(FUZZ_T))
	for ct in app/aros/catalogs/*.ct; do $(PY) tools/catcomp.py check app/aros/catalogs/OpenCode.cd $$ct || exit 1; done
	$(MAKE) --no-print-directory docs >/dev/null
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_rt
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_golden
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_noise $(FIXTURES)/noise-xx-vectors.json $(FIXTURES)/link-v1-transcript.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_replay tests/fixtures/*.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_mfs
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_mproc /tmp
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_local
	rm -rf build/host/update-scratch && mkdir -p build/host/update-scratch
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_update tests/fixtures/update build/host/update-scratch
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_store $(FOLDS)
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_sse tests/fixtures/server-v2.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_connect
	ASAN_OPTIONS=detect_leaks=1 tests/net/run.sh $(B)/test_net
	tests/net/run.sh $(B)/test_net_tsan
	ASAN_OPTIONS=detect_leaks=1 tests/net/run.sh $(B)/test_ws
	tests/net/run.sh $(B)/test_ws_tsan
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_view
	$(B)/test_big
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_diff
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_tree
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_oc
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_guard
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_prompts
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_core
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_lib
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_report
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_select
	$(MAKE) --no-print-directory fuzz-replay
	$(PY) -m unittest discover -s tests/tools -q
	$(PY) -I tools/apidiff/boundcheck.py
	$(PY) tests/tools/test_boundcheck.py
	tests/tools/h2dispatch_test.sh
	$(PY) tests/tools/h2seq_test.py $(B)/h2seq
	tests/tools/h2vm_test.sh
	ci/aros-stack.sh

$(B)/oclive: tests/live/oclive.c $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

$(B)/ocstress: tests/live/ocstress.c $(CORE_SRC) $(BLOOD_TEST) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen $^ -ljansson -lcurl -lpthread $(HOSTLIBS) $(BLOOD_LINK) -o $@

# make test-live: ocore against a throwaway local `opencode serve` (needs opencode on PATH)
test-live: $(B)/test_core $(B)/oclive $(B)/test_app $(B)/test_undo $(B)/h2run
	tests/live/with-server.sh tests/live/h2run_guard.sh $(CURDIR)/$(B)/h2run @BASE
	tests/live/with-server.sh $(B)/test_core @BASE pw
	ASAN_OPTIONS=detect_leaks=1 tests/live/with-server.sh $(B)/test_app @BASE pw
	ASAN_OPTIONS=detect_leaks=1 tests/live/with-server.sh $(B)/test_undo @BASE pw
	tests/live/with-server.sh sh -c '$(PY) -I tests/live/drive.py @BASE pw 40 & $(B)/oclive @BASE pw 45 http://127.0.0.1:9; s=$$?; wait; exit $$s'
	# a line held 7 s is late (no failure), a line never echoed is lost (FAIL)
	OCLIVE_WS_LATE_MS=8000 OCLIVE_WS_SHELL="sh $(CURDIR)/tests/live/ws-slow.sh 5" tests/live/with-server.sh $(B)/oclive @BASE pw 36 >$(B)/oclive-late.out || true
	grep -q 'line 3 came back late' $(B)/oclive-late.out && grep -q 'line 5 lost' $(B)/oclive-late.out && \
	  grep -q '^FAIL oclive: .*, 1 late$$' $(B)/oclive-late.out && echo 'PASS oclive late/lost'

# make apidiff OLD=path/to/old/openapi.json [NEW=...]: report against tools/apidiff/bound.txt
NEW ?= $(SPEC)
apidiff:
	$(PY) tools/apidiff/apidiff.py $(OLD) $(NEW) --bound tools/apidiff/bound.txt --md build/apidiff.md

# make record: refresh tests/fixtures from a throwaway local `opencode serve`
record:
	$(PY) tools/record/record.py $(SPEC) tests/fixtures

# ---------------------------------------------------------------- fuzzing
# Ten libFuzzer targets on what comes from the network or the home. tests/fuzz/corpus/<t> is the
# committed corpus (minimized, see make fuzz-merge); make test replays it through replay.c with
# the host compiler (no clang needed). make fuzz runs each target FUZZ_SECS seconds on a copy in
# build/host/corpus and stops at the first crash (crash-* files land in build/host/fuzz-crash).
# fuzz_lha writes files, so it runs inside bwrap with only a tmpfs writable.
FUZZ_SECS ?= 30
FUZZFLAGS := -std=gnu99 -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -Iocore/include -Iocore/gen -Iapp
FZ_event  := $(GEN_SRC) ocore/src/oc_rt.c
FZ_link   := ocore/src/oc_noise.c
FZ_decode := $(GEN_SRC) ocore/src/oc_rt.c
FZ_sse    := ocore/src/oc_sse.c
FZ_store  := ocore/src/oc_store.c
FZ_update := ocore/src/oc_update.c ocore/src/oc_noise.c ocore/src/oc_sys.c
FZ_lha    := $(FZ_update)
FZ_diff   := app/oc_diff.c
FZ_view   := app/oc_view.c app/oc_form.c ocore/src/oc_store.c ocore/src/oc_rt.c
FZ_mfs    := ocore/src/oc_mfs.c
# replay_sse, replay_diff and the two update targets link the Blood modules under BLOOD=1,
# like the test programs; the fuzz_ libFuzzer binaries stay C, as they always were
FZBLOOD_event  := $(BLOOD_TEST)
FZBLOOD_decode := $(BLOOD_TEST)
FZBLOOD_sse    := $(BLOOD_TEST)
FZBLOOD_store  := $(BLOOD_TEST)
FZBLOOD_diff   := $(BLOOD_TEST)
FZBLOOD_update := $(BLOOD_TEST)
FZBLOOD_lha    := $(BLOOD_TEST)
FZBLOOD_mfs    := $(BLOOD_TEST)
FZBLOOD_link   := $(BLOOD_TEST)
FZBLOOD_view   := $(BLOOD_TEST)
FZLIBS   := -lcurl -lm $(HOSTLIBS)
FZDICT_store := -dict=tests/fuzz/store.dict

.SECONDEXPANSION:
$(B)/fuzz_%: tests/fuzz/fuzz_%.c $$(FZ_$$*) | $(B)
	$(FUZZCC) $(FUZZFLAGS) $< $(FZ_$*) $(FZLIBS) -o $@
$(B)/replay_%: tests/fuzz/replay.c tests/fuzz/fuzz_%.c $$(FZ_$$*) $$(FZBLOOD_$$*) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Iapp $< tests/fuzz/fuzz_$*.c $(FZ_$*) $(FZBLOOD_$*) $(FZLIBS) -o $@

fuzz-replay: $(addprefix $(B)/replay_,$(FUZZ_T))
	@for t in $(FUZZ_T); do ASAN_OPTIONS=detect_leaks=1 FUZZ_LHA_DIR=$(B) $(B)/replay_$$t $$t tests/fuzz/corpus/$$t || exit 1; done

FUZZ_RUN = run() { t=$$1; shift; mkdir -p $(B)/corpus/$$t $(B)/fuzz-crash; cp -n tests/fuzz/corpus/$$t/* $(B)/corpus/$$t/ 2>/dev/null; \
	$$@ $(B)/fuzz_$$t -max_total_time=$(FUZZ_SECS) -print_final_stats=1 -artifact_prefix=$(B)/fuzz-crash/$$t- $(FZDICT_$$t) $(B)/corpus/$$t \
	  2>&1 | grep -E '^(stat::number_of_executed_units|==[0-9]+==ERROR|SUMMARY|artifact_prefix|Test unit written)' | sed "s/^/$$t: /"; \
	  ! ls $(B)/fuzz-crash/$$t-* >/dev/null 2>&1; }
BWRAP    := bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --bind $(CURDIR)/$(B) $(CURDIR)/$(B) --unshare-all --die-with-parent --chdir $(CURDIR)

fuzz: $(addprefix $(B)/fuzz_,$(FUZZ_T))
	@$(FUZZ_RUN); fail=0; for t in $(filter-out lha,$(FUZZ_T)); do run $$t || fail=1; done; \
	  run lha $(BWRAP) env FUZZ_LHA_DIR=/tmp || fail=1; \
	  if [ $$fail = 0 ]; then echo "PASS fuzz: $(words $(FUZZ_T)) targets, $(FUZZ_SECS) s each"; else echo "FAIL fuzz: see $(B)/fuzz-crash"; exit 1; fi

# make fuzz-merge: fold build/host/corpus and the seeds into a minimized tests/fuzz/corpus
fuzz-merge: $(addprefix $(B)/fuzz_,$(FUZZ_T))
	@for t in $(FUZZ_T); do rm -rf $(B)/merge-$$t && mkdir -p $(B)/merge-$$t $(B)/corpus/$$t; \
	  $(B)/fuzz_$$t -merge=1 $(FZDICT_$$t) $(B)/merge-$$t tests/fuzz/corpus/$$t $(B)/corpus/$$t $$(ls -d tests/fuzz/seed/$$t 2>/dev/null) >/dev/null 2>&1 || exit 1; \
	  rm -rf tests/fuzz/corpus/$$t && mv $(B)/merge-$$t tests/fuzz/corpus/$$t; echo "$$t: $$(ls tests/fuzz/corpus/$$t | wc -l) inputs"; done

# ---------------------------------------------------------------- AROS
A        := build/aros
OC_TARGET ?= aros-x86_64
AROS_ENV := . ci/aros-env.sh &&
ACFLAGS  := -D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1 -Iocore/include -Iocore/gen
ALIBS    := -L$$AROS_DEPS/lib -ljansson -lcrypto -lz
AOBJ     := $(A)/obj
LIBOCORE_SRC := ocore/src/oc_rt.c ocore/src/oc_noise.c ocore/src/oc_mfs.c ocore/src/oc_mproc.c ocore/src/oc_aros_tls.c ocore/src/oc_aros_crash.c ocore/src/oc_update.c ocore/src/oc_store.c \
                ocore/src/oc_sse.c ocore/src/oc_net.c ocore/src/oc_ws.c ocore/src/oc_sys.c ocore/src/oc_local.c ocore/src/ocore.c $(GEN_SRC)

OC_VERSION := $(shell sed -n 's/^\#define OC_APP_VERSION "\(.*\)"/\1/p' app/oc_version.h)
OC_DATE    := $(shell sed -n 's/^\#define OC_APP_DATE "\(.*\)"/\1/p' app/oc_version.h)

# the user guide (AmigaGuide and HTML) from docs/OpenCode.md; also part of make aros
docs:
	@mkdir -p $(B)/docs
	$(PY) tools/docgen.py docs/OpenCode.md --guide $(B)/docs/OpenCode.guide --html $(B)/docs/OpenCode.html \
	  --version $(OC_VERSION) --date $(OC_DATE)

# The Dell runs an SMP master kernel whose struct Task has no tc_SpinLock; build its binaries
# against build/sdk-dell (ci/sdk-freeze-dell.sh), output in build/aros-dell.
aros-dell:
	AROS_SDKROOT=$(CURDIR)/build/sdk-dell $(MAKE) aros A=build/aros-dell OC_TARGET=aros-x86_64-dell

aros:
	@mkdir -p $(AOBJ) $(A)/tests $(A)/app
	@$(AROS_ENV) set -e; objs=""; \
	for s in $(LIBOCORE_SRC); do o=$(AOBJ)/$$(basename $$s .c).o; \
	  $$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include -c $$s -o $$o; objs="$$objs $$o"; done; \
	rm -f $(A)/libocore.a; $$AROS_TOOLCHAIN/bin/llvm-ar rcs $(A)/libocore.a $$objs; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_rt.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_rt; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include tests/unit/test_noise.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_noise; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_replay.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_replay; \
	$$AROS_CC $$AROS_CFLAGS -Iocore/include -I$(GOLDEN) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_golden.c \
	  $(GOLDEN)/oc_types.c $(GOLDEN)/oc_api.c ocore/src/oc_rt.c $(ALIBS) -o $(A)/tests/test_golden; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_mfs.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_mfs; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_update.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/test_update; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_mproc.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_mproc; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_store.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_store; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_sse.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_sse; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Iapp -Itests/unit -I$$AROS_DEPS/include tests/unit/test_big.c app/oc_view.c app/oc_form.c -L$(A) -locore $(ALIBS) -lm -o $(A)/tests/test_big; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include tests/live/oclive.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/oclive; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include tests/live/ocstress.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/ocstress; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) tests/aros/mwscan.c $(ALIBS) -o $(A)/tests/mwscan; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -fno-omit-frame-pointer -I$$AROS_DEPS/include tests/aros/tcrash.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/tcrash; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include tests/aros/tsexit.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/tsexit; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) tests/aros/ocspawn.c -o $(A)/tests/ocspawn; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_tree.c h2/h2_tree.c $(ALIBS) -o $(A)/tests/test_h2_tree; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_oc.c h2/h2_oc.c h2/h2_tree.c $(ALIBS) -o $(A)/tests/test_h2_oc; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2run.c h2/h2_srv.c h2/h2_guard.c h2/h2_util.c h2/h2_oc.c h2/h2_tree.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2run; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_prompts.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c $(ALIBS) -o $(A)/tests/test_h2_prompts; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_core.c $(H2CORE) $(ALIBS) -o $(A)/tests/test_h2_core; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2prop.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2prop; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2seq.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2seq; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_lib.c $(H2CORE) $(ALIBS) -o $(A)/tests/test_h2_lib; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_report.c $(H2CORE) $(ALIBS) -o $(A)/tests/test_h2_report; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_select.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/test_h2_select; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2par.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2par; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include worker/ocworker.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/app/ocworker; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign tests/aros/ocrexx.c -lrexxsyslib -o $(A)/tests/ocrexx; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign $(ACFLAGS) -Iapp -Iapp/aros -I$$AROS_DEPS/include tests/aros/trbig.c app/aros/transcript.c app/aros/cs.c \
	  app/oc_view.c app/oc_form.c -L$(A) -locore $(ALIBS) -lm -o $(A)/tests/trbig; \
	mkdir -p $(A)/app; \
	$(PY) tools/catcomp.py header app/aros/catalogs/OpenCode.cd app/aros/strings.h; \
	for d in $(A)/app/Catalogs/*/; do [ -d "$$d" ] || continue; l=$$(basename $$d); \
	  [ -e app/aros/catalogs/$$l.ct ] || { rm -f $$d/OpenCode.catalog; rmdir $$d; }; done; \
	for ct in app/aros/catalogs/*.ct; do l=$$(basename $$ct .ct); mkdir -p $(A)/app/Catalogs/$$l; \
	  $(PY) tools/catcomp.py catalog app/aros/catalogs/OpenCode.cd $$ct $(A)/app/Catalogs/$$l/OpenCode.catalog; done; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign $(ACFLAGS) -Iapp -Iapp/aros -I$$AROS_DEPS/include -DOC_UPDATE_TARGET='"$(OC_TARGET)"' app/aros/opencode.c app/aros/transcript.c \
	  app/aros/diffview.c app/aros/cs.c $(APP_SRC) -L$(A) -locore -lcurl -lssl $(ALIBS) -liffparse -llocale -o $(A)/app/OpenCode; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Iapp -I$$AROS_DEPS/include -DOC_UPDATE_TARGET='"$(OC_TARGET)"' app/ocupdate.c \
	  -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/app/OCUpdate; \
	install -m 644 /etc/ssl/certs/ca-certificates.crt $(A)/app/cacert.pem; \
	$(PY) tools/docgen.py docs/OpenCode.md --guide $(A)/app/OpenCode.guide --html $(A)/app/OpenCode.html \
	  --version $(OC_VERSION) --date $(OC_DATE); \
	$(PY) tools/mkicons.py $$AROS_HOSTTOOLS/ilbmtoicon $(A)/icons; \
	for i in OpenCode OCUpdate OpenCode.guide Install-OpenCode ocworker-autostart; do cp $(A)/icons/$$i.info $(A)/app/; done; \
	mkdir -p $(A)/app/Icons; cp $(A)/icons/drawer.info $(A)/app/Icons/drawer.info; \
	install -m 644 dist/aros/OpenCode.install $(A)/app/OpenCode.install; \
	install -m 755 dist/aros/Install-OpenCode dist/aros/ocworker-autostart $(A)/app/; \
	ci/aros-gates.sh $(A)/libocore.a $(A)/tests/* $(A)/app/OpenCode $(A)/app/ocworker $(A)/app/OCUpdate
	ci/aros-stack.sh
	@ls -l $(A)/libocore.a $(A)/tests

lha: aros
	@mkdir -p build/dist
	$(PY) tools/lha/mklha.py build/dist/ocore-tests-$(UPSTREAM_TAG).lha --root OpenCode-tests \
	  $(A)/tests/test_rt $(A)/tests/test_noise $(A)/tests/test_replay $(A)/tests/test_golden \
	  $(FIXTURES)/noise-xx-vectors.json $(FIXTURES)/link-v1-transcript.json tests/fixtures/*.json

aros-test: aros
	ci/aros-test.sh

clean:
	rm -rf $(B) $(A)/obj $(A)/tests $(A)/libocore.a build/dist
