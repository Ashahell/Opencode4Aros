# Inputs for an all-C client: curl/openssl ports, OpenAPI schema counts, upstream codegen rules

> Source: https://github.com/aros-development-team/contrib/tree/4e7036822ead7fe8b594575cf810b3144099b7f4/development/libs ; https://github.com/anomalyco/opencode/tree/47fd6e928cf9268ca2492ca15c508d6229bd941f/packages
> Collected: 2026-12-02
> Published: Unknown

## contrib development/libs/curl/mmakefile.src
```make
# Copyright © 2009-2026, The AROS Development Team. All rights reserved.
# $Id$

include $(SRCDIR)/config/aros-contrib.cfg

#MM- contrib-curl : development-curl
#MM- development-curl : contrib-openssl contrib-brotli linklibs-pthread workbench-libs-zstd-library-linklib
#MM development-curl-fixconfig : development-curl-pakagefiles

REPOSITORIES := https://curl.se/download \
 http://piotrkosoft.net/pub/mirrors/curl \
 https://ftp.icm.edu.pl/packages/curl \
 https://mirror.sobukus.de/files/src/curl

CURL_VERSION=8.21.0
USER_CPPFLAGS= \
        -D_XOPEN_SOURCE=600 \
        -D__BSD_VISIBLE=1
# curl uses C11 atomics.  Targets whose CPU has no native atomic instructions
# resolve them through libatomic; configure flags those with TARGET_LIBATOMIC.
ifeq ($(TARGET_LIBATOMIC),yes)
CURL_ATOMIC_LIBS := -latomic
endif

# The 68000 (d8,PC,Xn) addressing mode has only an 8-bit displacement, so the
# switch jump tables GCC emits for casesi cannot be encoded once a function
# grows ("value of -1530 too large for field of 1 byte" in cookie.c).  Fall
# back to comparison chains there.
ifeq ($(AROS_TARGET_CPU),m68k)
USER_CFLAGS += $(CFLAGS_NO_JUMP_TABLES)
endif

# curl_multi_init() now treats a failing wakeup pipe/socketpair as fatal.  On
# AROS the wakeup pipe cannot be made non-blocking (PIPE: has no
# ACTION_CHANGE_MODE), so every transfer would die as CURLE_OUT_OF_MEMORY.
#
# Without --with-brotli, curl only probes the default places: it finds
# brotli/decode.h, then tests the library with -lbrotlidec alone, which
# cannot link because libbrotlidec needs libbrotlicommon. The feature is
# left enabled with nothing linked. Asking for it explicitly makes curl
# query pkg-config, which names both libraries.
CURL_OPTIONS=--disable-shared --without-libpsl --disable-ipv6 --disable-socketpair --with-brotli --with-openssl=$(AROS_DEVELOPER) --libdir=$(AROS_LIB) LIBS="-lmiami -lnet $(CURL_ATOMIC_LIBS)"

%fetch_and_build_gnu_development package=curl version=$(CURL_VERSION) \
    patch=yes package_repo="$(REPOSITORIES)" \
    extraoptions="$(CURL_OPTIONS)" \
    postinstall="development-curl-fixconfig"

#MM
development-curl-fixconfig :
	@for file in $(AROS_DEVELOPER)/bin/curl-config; \
	do \
	$(SED) -i -e 's@-lssl -lssl -lcrypto -lz@-lssl -lcrypto -lz@' $$file; \
	done; \
	$(ECHO) "SYS:Developer" > $(AROS_ENVARC)/SYS/Packages/Curl
```
## contrib development/libs/openssl/mmakefile.src (head)
```make
# Copyright Â© 2008-2026, The AROS Development Team. All rights reserved.
# $Id$

include $(SRCDIR)/config/aros-contrib.cfg

OPENSSL_RELEASE=4.0
REPOSITORIES = http://www.openssl.org/source/ \
 ftp://mirror.switch.ch/mirror/openssl/source/ \
 http://www.openssl.org/source/old/$(OPENSSL_RELEASE)/ \
 ftp://mirror.switch.ch/mirror/openssl/source/old/$(OPENSSL_RELEASE)/

OPENSSL_VERSION=$(OPENSSL_RELEASE).1
ARCHBASE := openssl-$(OPENSSL_VERSION)
OPENSSL_SOURCE := $(PORTSDIR)/openssl/$(ARCHBASE)
OPENSSL_BUILD_DIR := $(GENDIR)/$(CURDIR)/$(ARCHBASE)

NOWARN_FLAGS := $(NOWARN_FORMAT_SECURITY) $(NOWARN_UNUSED_BUT_SET_VARIABLE) \
        $(NOWARN_UNUSED_VALUE) $(NOWARN_UNUSED_VARIABLE) \
        $(NOWARN_MISLEADING_INDENTATION) $(NOWARN_MAYBE_UNINITIALIZED)
OPENSSL_CPPFLAGS :=  \
```
## openapi.json schema counts (computed)
- components.schemas: 575
- V2Event anyOf variants: 105
- /api/event 200 text/event-stream schema: {"type": "object", "properties": {"id": {"anyOf": [{"type": "string"}, {"type": "null"}]}, "event": {"type": "string"}, "data": {"$ref": "#/components/schemas/V2EventEncoded"}}, "required": ["event", "data"], "additionalProperties": false}
- x-effect-stream encoding: sse
- V2EventEncoded: {"type": "string", "contentMediaType": "application/json", "contentSchema": {"$ref": "#/components/schemas/V2Event"}}

## protocol/src/groups
- agent.ts
- artifact.ts
- automation.ts
- blob.ts
- command.ts
- config.ts
- credential.ts
- debug.ts
- event.ts
- experimental
- experimental.ts
- flag.ts
- form.ts
- fs.ts
- generate.ts
- integration.ts
- job.ts
- location.ts
- machine.ts
- mcp.ts
- media.ts
- message.ts
- migration.ts
- model.ts
- permission.ts
- persistent-pty.ts
- plugin.ts
- project.ts
- provider.ts
- pty.ts
- push.ts
- reference.ts
- rpc.ts
- server.ts
- session.ts
- shell.ts
- skill.ts
- space.ts
- usage.ts
- vcs.ts
- voice.ts
- websearch.ts
- worktree.ts

## packages/httpapi-codegen/README.md
# @opencode/httpapi-codegen

Build-time source generation for domain-oriented Promise and Effect APIs derived directly from `HttpApi` and Effect Schema contracts.

The package is private while its API is explored. Its tests are the executable specification for the generator. It must remain independent of OpenCode Core and use synthetic `HttpApi` fixtures.

## Settled rules

- Reflect one authoritative `HttpApi` into a shared contract with `compile(Api)`.
- Emit clients independently with `emitPromise(contract)` and `emitEffect(contract)`.
- Give each emitter its own public type projection; the shared contract, not a generated type package, is the common source.
- Generate a rich Effect client with decoded Effect-native values, runtime schemas, preserved transformations, and `HttpApiClient`.
- Generate a zero-Effect Promise client with structural wire-oriented values, direct `fetch`, and syntax parsing without runtime structural validation.
- Keep the Promise surface domain-oriented rather than Hey API compatible: methods return unwrapped values and reject with tagged declared errors or `ClientError`.
- Return Promise streams as lazy `AsyncIterable` values and Effect streams as `Stream` values. Neither runtime reconnects automatically.

- Flatten path, query, header, and struct payload fields into one input object.
- Represent every non-struct payload (including unions, arrays, primitives, and records with index signatures) as one required `payload` input field and send that value as the request body directly.
- Reject an opaque `payload` field when its name collides with a path, query, or header field.
- Reject duplicate field names across input channels.
- Emit no method argument for zero fields, an optional object when every field is optional, and a required object when any field is required.
- Unwrap exact `{ data: A }` success envelopes.
- Map no-content success to `void`.
- Preserve other single success values.
- Reject ambiguous multiple-success contracts.
- Expose streaming success as `Stream`, not `Effect<Stream>`.
- Reject schemas whose wire/domain transformation cannot be generated exactly.
- Map transport, unexpected-status, and response-decoding failures to one stable generated `ClientError`.
- Commit generated source for review; CI regenerates and fails when the worktree changes.
- Track generated files in `.httpapi-codegen.json` so regeneration removes only stale files previously owned by the generator.

## Boundary

This package generates only client APIs derived from `HttpApi`. It does not generate embedded-only capabilities. Networked and embedded OpenCode use the same generated Effect client against network and in-memory `HttpClient` transports respectively; the embedded host structurally extends that client with same-process capabilities.

Codegen generates every endpoint in the `HttpApi` it receives. OpenCode owns the product decision by composing the exact remote API before invoking the generator; the generic package has no endpoint filtering policy.

The existing public `generate(Api, { directory })` operation writes the rich Effect output and remains an Effect requiring `FileSystem`. The staged API uses pure `compile(Api)`, `emitEffect(contract)`, and `emitPromise(contract)` phases before `write(output, directory)`. Compiler tests inspect virtual files directly; writer tests use `FileSystem.makeNoop`.

Generation formats TypeScript with Prettier before writing. Output paths are flat, unique, and checked against traversal, reserved manifest names, and existing symbolic links.

Portable Effect output uses one self-contained module per `HttpApiGroup`, plus root client and index modules. Promise output uses shared type and client modules, while imported Effect output keeps adapters in the root client module. Schema dependencies may be duplicated across portable Effect group modules. Cross-group schema partitioning is deferred until measured output or bundle cost requires it.

Codegen preserves transport identifiers internally. `compile` may explicitly map consumer-facing group names, and endpoint operation IDs are projected to their final dot-delimited segment. The generator performs no other implicit product-specific naming or public-name annotation mapping.
