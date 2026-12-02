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

TESTS    := $(B)/test_rt $(B)/test_golden $(B)/test_noise $(B)/test_replay

.PHONY: all test fuzz gen gen-check apidiff record aros lha aros-test clean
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

test: $(TESTS)
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_rt
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_golden
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_noise $(FIXTURES)/noise-xx-vectors.json $(FIXTURES)/link-v1-transcript.json
	ASAN_OPTIONS=detect_leaks=1 $(B)/test_replay tests/fixtures/*.json
	$(PY) -m unittest discover -s tests/tools -q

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

fuzz: $(B)/fuzz_event $(B)/fuzz_link $(B)/fuzz_decode
	@mkdir -p $(B)/corpus/event $(B)/corpus/link $(B)/corpus/decode
	$(B)/fuzz_event  -max_total_time=$(FUZZ_SECS) $(B)/corpus/event tests/fuzz/seed/event
	$(B)/fuzz_link   -max_total_time=$(FUZZ_SECS) $(B)/corpus/link
	$(B)/fuzz_decode -max_total_time=$(FUZZ_SECS) $(B)/corpus/decode tests/fuzz/seed/decode

# ---------------------------------------------------------------- AROS
A        := build/aros
AROS_ENV := . ci/aros-env.sh &&
ACFLAGS  := -D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1 -Iocore/include -Iocore/gen
ALIBS    := -L$$AROS_DEPS/lib -ljansson -lcrypto -lz -lmiami -lnet
AOBJ     := $(A)/obj
LIBOCORE_SRC := ocore/src/oc_rt.c ocore/src/oc_noise.c ocore/src/oc_aros_tls.c $(GEN_SRC)

aros:
	@mkdir -p $(AOBJ) $(A)/tests
	@$(AROS_ENV) set -e; objs=""; \
	for s in $(LIBOCORE_SRC); do o=$(AOBJ)/$$(basename $$s .c).o; \
	  $$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include -c $$s -o $$o; objs="$$objs $$o"; done; \
	rm -f $(A)/libocore.a; $$AROS_TOOLCHAIN/bin/llvm-ar rcs $(A)/libocore.a $$objs; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_rt.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_rt; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -I$$AROS_DEPS/include tests/unit/test_noise.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_noise; \
	$$AROS_CC $$AROS_CFLAGS $(ACFLAGS) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_replay.c -L$(A) -locore $(ALIBS) -o $(A)/tests/test_replay; \
	$$AROS_CC $$AROS_CFLAGS -Iocore/include -I$(GOLDEN) -Itests/unit -I$$AROS_DEPS/include tests/unit/test_golden.c \
	  $(GOLDEN)/oc_types.c $(GOLDEN)/oc_api.c ocore/src/oc_rt.c $(ALIBS) -o $(A)/tests/test_golden; \
	ci/aros-gates.sh $(A)/libocore.a $(A)/tests/*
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
