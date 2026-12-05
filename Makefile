# OpenCode for AROS - top-level build.
#   make test        Linux unit + replay tests under ASan/UBSan
#   make fuzz        libFuzzer targets for FUZZ_SECS seconds each (clang)
#   make gen         regenerate ocore/gen from upstream/packages/protocol/openapi.json
#   make gen-check   regenerate into a temp dir and fail on any diff (also the golden spec)
#   make aros        cross build libocore.a and the AROS test programs (gates: r12, libpthread)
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
OCORE_SRC := ocore/src/oc_rt.c ocore/src/oc_noise.c
GEN_SRC  := ocore/gen/oc_types.c ocore/gen/oc_api.c
GOLDEN   := tests/ocgen/golden

TESTS    := $(B)/test_rt $(B)/test_golden $(B)/test_noise $(B)/test_replay $(B)/test_store $(B)/test_sse $(B)/test_net $(B)/test_ws $(B)/test_view $(B)/test_diff $(B)/test_h2_tree $(B)/test_h2_oc $(B)/test_h2_prompts $(B)/test_h2_core $(B)/test_h2_select $(B)/test_mfs $(B)/test_mproc $(B)/test_update $(B)/test_big
FOLDS    := $(UPSTREAM)/packages/cli-rs/parity/fixtures/F.7/folds.json
NET_SRC  := ocore/src/oc_net.c ocore/src/oc_sys.c ocore/src/oc_sse.c ocore/src/oc_ws.c
CORE_SRC := ocore/src/ocore.c ocore/src/oc_local.c ocore/src/oc_store.c $(NET_SRC) $(GEN_SRC) ocore/src/oc_rt.c

.PHONY: all test test-live fuzz gen gen-check apidiff record aros aros-dell lha aros-test clean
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

$(B)/test_rt: tests/unit/test_rt.c ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_golden: tests/unit/test_golden.c $(GOLDEN)/oc_types.c $(GOLDEN)/oc_api.c ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -I$(GOLDEN) -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_noise: tests/unit/test_noise.c ocore/src/oc_noise.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include $^ $(HOSTLIBS) -o $@

$(B)/test_replay: tests/unit/test_replay.c $(GEN_SRC) ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_mfs: tests/unit/test_mfs.c ocore/src/oc_mfs.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_update: tests/unit/test_update.c ocore/src/oc_update.c ocore/src/oc_noise.c ocore/src/oc_sys.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -lcurl $(HOSTLIBS) -o $@

$(B)/ocupdate: app/ocupdate.c ocore/src/oc_update.c ocore/src/oc_noise.c ocore/src/oc_sys.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iapp -DOC_UPDATE_TARGET='"host"' -DOC_UPDATE_KEY_FILE='"../tests/fixtures/update/test_key.h"' $^ -lcurl $(HOSTLIBS) -o $@

$(B)/test_mproc: tests/unit/test_mproc.c ocore/src/oc_mproc.c ocore/src/oc_mfs.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/ocworker: worker/ocworker.c ocore/src/oc_mproc.c ocore/src/oc_mfs.c ocore/src/oc_noise.c ocore/src/oc_sys.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include $^ $(HOSTLIBS) -lcurl -o $@

$(B)/test_store: tests/unit/test_store.c ocore/src/oc_store.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -ljansson -o $@

$(B)/test_sse: tests/unit/test_sse.c ocore/src/oc_sse.c ocore/src/oc_store.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -ljansson -o $@

$(B)/test_net: tests/net/test_net.c $(NET_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread -o $@

$(B)/test_core: tests/net/test_core.c $(CORE_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) -o $@

WS_SRC   := ocore/src/oc_ws.c ocore/src/oc_sys.c

APP_SRC  := app/oc_app.c app/oc_view.c app/oc_form.c app/oc_diff.c app/oc_rexx.c

$(B)/test_app: tests/live/test_app.c $(APP_SRC) $(CORE_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen -Iapp -Itests/unit $^ -ljansson -lcurl -lpthread $(HOSTLIBS) -o $@

$(B)/test_big: tests/unit/test_big.c app/oc_view.c app/oc_form.c ocore/src/oc_store.c ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) -O2 -Iocore/include -Iapp -Itests/unit $^ $(HOSTLIBS) -lm -o $@

$(B)/test_view: tests/unit/test_view.c app/oc_view.c app/oc_form.c ocore/src/oc_store.c ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iapp -Itests/unit $^ $(HOSTLIBS) -lm -o $@

$(B)/test_diff: tests/unit/test_diff.c app/oc_diff.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iapp -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_h2_tree: tests/unit/test_h2_tree.c h2/h2_tree.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_h2_oc: tests/unit/test_h2_oc.c h2/h2_oc.c h2/h2_tree.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/test_h2_prompts: tests/unit/test_h2_prompts.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -o $@

# the Harness² modules the session programs share
H2LIB    := h2/h2_seq.c h2/h2_select.c h2/h2_lbench.c h2/h2_stage.c h2/h2_proposer.c h2/h2_srv.c h2/h2_context.c \
            h2/h2_diff.c h2/h2_ledger.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c h2/h2_oc.c h2/h2_tree.c
H2CORE   := h2/h2_ledger.c h2/h2_context.c h2/h2_diff.c h2/h2_oc.c h2/h2_tree.c h2/h2_prompts_text.c h2/h2_util.c

$(B)/test_h2_core: tests/unit/test_h2_core.c $(H2CORE) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Itests/unit $^ $(HOSTLIBS) -o $@

$(B)/h2run: h2/h2run.c h2/h2_srv.c h2/h2_oc.c h2/h2_tree.c $(NET_SRC) ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lcurl -lpthread -o $@

$(B)/test_h2_select: tests/unit/test_h2_select.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include -Itests/unit $^ $(HOSTLIBS) -lcurl -lpthread -o $@

$(B)/h2prop: h2/h2prop.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lcurl -lpthread -o $@

$(B)/h2seq: h2/h2seq.c $(H2LIB) $(NET_SRC) ocore/src/oc_rt.c | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Ih2 -Iocore/include $^ $(HOSTLIBS) -lcurl -lpthread -o $@

$(B)/test_ws: tests/net/test_ws.c $(WS_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Itests/unit $^ -lcurl -lpthread -o $@

$(B)/test_ws_tsan: tests/net/test_ws.c $(WS_SRC) | $(B)
	$(CC) -std=gnu99 -g -O1 -fsanitize=thread -Iocore/include -Itests/unit $^ -lcurl -lpthread -o $@

$(B)/test_net_tsan: tests/net/test_net.c $(NET_SRC) | $(B)
	$(CC) -std=gnu99 -g -O1 -fsanitize=thread -Iocore/include -Iocore/gen -Itests/unit $^ -ljansson -lcurl -lpthread -o $@

test: $(TESTS) $(B)/test_net_tsan $(B)/test_ws_tsan
	for ct in app/aros/catalogs/*.ct; do $(PY) tools/catcomp.py check app/aros/catalogs/OpenCode.cd $$ct || exit 1; done
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_rt
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_golden
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_noise $(FIXTURES)/noise-xx-vectors.json $(FIXTURES)/link-v1-transcript.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_replay tests/fixtures/*.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_mfs
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_mproc /tmp
	rm -rf build/host/update-scratch && mkdir -p build/host/update-scratch
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_update tests/fixtures/update build/host/update-scratch
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_store $(FOLDS)
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_sse tests/fixtures/server-v2.json
	ASAN_OPTIONS=detect_leaks=1 tests/net/run.sh $(B)/test_net
	tests/net/run.sh $(B)/test_net_tsan
	ASAN_OPTIONS=detect_leaks=1 tests/net/run.sh $(B)/test_ws
	tests/net/run.sh $(B)/test_ws_tsan
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_view
	$(B)/test_big
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_diff
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_tree
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_oc
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_prompts
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_core
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_h2_select
	$(PY) -m unittest discover -s tests/tools -q

$(B)/oclive: tests/live/oclive.c $(CORE_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen $^ -ljansson -lcurl -lpthread $(HOSTLIBS) -o $@

$(B)/ocstress: tests/live/ocstress.c $(CORE_SRC) | $(B)
	$(CC) $(HOSTCFLAGS) $(SAN) -Iocore/include -Iocore/gen $^ -ljansson -lcurl -lpthread $(HOSTLIBS) -o $@

# make test-live: ocore against a throwaway local `opencode serve` (needs opencode on PATH)
test-live: $(B)/test_core $(B)/oclive $(B)/test_app
	tests/live/with-server.sh $(B)/test_core @BASE pw
	ASAN_OPTIONS=detect_leaks=1 tests/live/with-server.sh $(B)/test_app @BASE pw
	tests/live/with-server.sh sh -c '$(PY) -I tests/live/drive.py @BASE pw 40 & $(B)/oclive @BASE pw 45 http://127.0.0.1:9; s=$$?; wait; exit $$s'

# make apidiff OLD=path/to/old/openapi.json [NEW=...]: report against tools/apidiff/bound.txt
NEW ?= $(SPEC)
apidiff:
	$(PY) tools/apidiff/apidiff.py $(OLD) $(NEW) --bound tools/apidiff/bound.txt --md build/apidiff.md

# make record: refresh tests/fixtures from a throwaway local `opencode serve`
record:
	$(PY) tools/record/record.py $(SPEC) tests/fixtures

# ---------------------------------------------------------------- fuzzing
FUZZ_SECS ?= 30
FUZZFLAGS := -std=gnu99 -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -Iocore/include -Iocore/gen
$(B)/fuzz_event: tests/fuzz/fuzz_event.c $(GEN_SRC) ocore/src/oc_rt.c | $(B)
	$(FUZZCC) $(FUZZFLAGS) $^ $(HOSTLIBS) -o $@
$(B)/fuzz_link: tests/fuzz/fuzz_link.c ocore/src/oc_noise.c | $(B)
	$(FUZZCC) $(FUZZFLAGS) $^ $(HOSTLIBS) -o $@
$(B)/fuzz_decode: tests/fuzz/fuzz_decode.c $(GEN_SRC) ocore/src/oc_rt.c | $(B)
	$(FUZZCC) $(FUZZFLAGS) $^ $(HOSTLIBS) -o $@

$(B)/fuzz_sse: tests/fuzz/fuzz_sse.c ocore/src/oc_sse.c | $(B)
	$(FUZZCC) $(FUZZFLAGS) $^ -ljansson -o $@
$(B)/fuzz_store: tests/fuzz/fuzz_store.c ocore/src/oc_store.c | $(B)
	$(FUZZCC) $(FUZZFLAGS) $^ -ljansson -o $@

fuzz: $(B)/fuzz_event $(B)/fuzz_link $(B)/fuzz_decode $(B)/fuzz_sse $(B)/fuzz_store
	@mkdir -p $(B)/corpus/event $(B)/corpus/link $(B)/corpus/decode $(B)/corpus/sse $(B)/corpus/store
	$(B)/fuzz_event  -max_total_time=$(FUZZ_SECS) $(B)/corpus/event tests/fuzz/seed/event
	$(B)/fuzz_link   -max_total_time=$(FUZZ_SECS) $(B)/corpus/link
	$(B)/fuzz_decode -max_total_time=$(FUZZ_SECS) $(B)/corpus/decode tests/fuzz/seed/decode
	$(B)/fuzz_sse    -max_total_time=$(FUZZ_SECS) $(B)/corpus/sse tests/fuzz/seed/sse
	$(B)/fuzz_store  -max_total_time=$(FUZZ_SECS) -dict=tests/fuzz/store.dict $(B)/corpus/store tests/fuzz/seed/store

# ---------------------------------------------------------------- AROS
A        := build/aros
OC_TARGET ?= aros-x86_64
AROS_ENV := . ci/aros-env.sh &&
ACFLAGS  := -D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1 -Iocore/include -Iocore/gen
ALIBS    := -L$$AROS_DEPS/lib -ljansson -lcrypto -lz
AOBJ     := $(A)/obj
LIBOCORE_SRC := ocore/src/oc_rt.c ocore/src/oc_noise.c ocore/src/oc_mfs.c ocore/src/oc_mproc.c ocore/src/oc_aros_tls.c ocore/src/oc_aros_crash.c ocore/src/oc_update.c ocore/src/oc_store.c \
                ocore/src/oc_sse.c ocore/src/oc_net.c ocore/src/oc_ws.c ocore/src/oc_sys.c ocore/src/oc_local.c ocore/src/ocore.c $(GEN_SRC)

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
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_tree.c h2/h2_tree.c $(ALIBS) -o $(A)/tests/test_h2_tree; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_oc.c h2/h2_oc.c h2/h2_tree.c $(ALIBS) -o $(A)/tests/test_h2_oc; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2run.c h2/h2_srv.c h2/h2_oc.c h2/h2_tree.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2run; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_prompts.c h2/h2_prompts.c h2/h2_prompts_text.c h2/h2_util.c $(ALIBS) -o $(A)/tests/test_h2_prompts; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_core.c $(H2CORE) $(ALIBS) -o $(A)/tests/test_h2_core; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2prop.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2prop; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -I$$AROS_DEPS/include h2/h2seq.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/h2seq; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Ih2 -Itests/unit -I$$AROS_DEPS/include tests/unit/test_h2_select.c $(H2LIB) -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/tests/test_h2_select; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include worker/ocworker.c -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/app/ocworker; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign tests/aros/ocrexx.c -lrexxsyslib -o $(A)/tests/ocrexx; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign $(ACFLAGS) -Iapp -Iapp/aros -I$$AROS_DEPS/include tests/aros/trbig.c app/aros/transcript.c app/aros/cs.c \
	  app/oc_view.c app/oc_form.c -L$(A) -locore $(ALIBS) -lm -o $(A)/tests/trbig; \
	mkdir -p $(A)/app; \
	$(PY) tools/catcomp.py header app/aros/catalogs/OpenCode.cd app/aros/strings.h; \
	for ct in app/aros/catalogs/*.ct; do l=$$(basename $$ct .ct); mkdir -p $(A)/app/Catalogs/$$l; \
	  $(PY) tools/catcomp.py catalog app/aros/catalogs/OpenCode.cd $$ct $(A)/app/Catalogs/$$l/OpenCode.catalog; done; \
	$$AROS_CC $$AROS_CFLAGS -Wno-pointer-sign $(ACFLAGS) -Iapp -Iapp/aros -I$$AROS_DEPS/include -DOC_UPDATE_TARGET='"$(OC_TARGET)"' app/aros/opencode.c app/aros/transcript.c \
	  app/aros/diffview.c app/aros/cs.c $(APP_SRC) -L$(A) -locore -lcurl -lssl $(ALIBS) -liffparse -llocale -o $(A)/app/OpenCode; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Iapp -I$$AROS_DEPS/include -DOC_UPDATE_TARGET='"$(OC_TARGET)"' app/ocupdate.c \
	  -L$(A) -locore -lcurl -lssl $(ALIBS) -o $(A)/app/OCUpdate; \
	install -m 644 /etc/ssl/certs/ca-certificates.crt $(A)/app/cacert.pem; \
	ci/aros-gates.sh $(A)/libocore.a $(A)/tests/* $(A)/app/OpenCode $(A)/app/ocworker $(A)/app/OCUpdate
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
