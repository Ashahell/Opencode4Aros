# OpenCode machine link: handshake, frames, Noise and wire protocol sources

> Source: https://github.com/anomalyco/opencode/tree/47fd6e928cf9268ca2492ca15c508d6229bd941f/packages/core/src/machine
> Collected: 2026-12-02
> Published: Unknown

## packages/core/src/machine/link.ts
```ts
export * as Link from "./link.js"

import { Cause, Effect, Option, Result, Schema } from "effect"
import { Environment } from "../environment/index.js"
import { Frames } from "./frames.js"
import { Identity } from "./identity.js"
import { Machine } from "./index.js"
import { Machines } from "./machines.js"
import { Noise } from "./noise.js"
import { FromWorker, Hello, ToWorker, WORKER_VERSION } from "./wire.js"

// The handshake that opens a link between the home (the OpenCode server) and a machine that connects to it: a worker
// today, any client later. The side that opens the connection calls `dial`; the home calls `accept`. Both end holding
// the peer's proven identity and two ciphers for everything that follows, over a carrier that may pass through relays
// neither side trusts.
//
// It is Noise XX with the dialling side as initiator. Each side proves its long-term Ed25519 identity by signing a
// Noise static key made for this one connection together with the handshake hash so far. The home proves itself
// first, in message 2; the dialling side checks it against the home key it was given before it writes message 3, the
// one that carries its own identity and, on first contact, its join secret. Every field is fixed-size raw bytes, so the
// Rust worker reads and writes these without lengths or JSON:
//
//   1  worker -> home   e                                                                        32 bytes
//   2  home -> worker   e, s, { home key || sign(home key, HOME || home static || h1) }         192 bytes
//   3  worker -> home   s, { worker key || sign(worker key, MACHINE || worker static || h2)
//                              || has secret || secret }                                         193 bytes
//   then the home's first transport message, the machine's name in UTF-8, and frames.ts from there on
//
// h1 is the hash once message 1 is read and h2 once message 2 is read; both sides hold the same h at each step.
//
// Bytes are copied on the way in and on the way out, as in noise.ts.

const text = (value: string) => new TextEncoder().encode(value)
const PROTOCOL = Hello.fields.protocol.literal
// Matches Rust opencode-worker's `is_valid_machine_name`: `Machines.Name` (^[a-z][a-z0-9-]{1,62}$ and != "local").
const isWelcomeName = Schema.is(Machines.Name)
const isValidWelcomeName = (name: string): boolean => isWelcomeName(name)
const toWelcomeName = (machine: string) => {
  if (isValidWelcomeName(machine)) return machine
  const slug = machine.toLowerCase().replace(/[^a-z0-9-]/g, "-")
  const candidate = (/^[a-z]/.test(slug) ? slug : `w-${slug}`).slice(0, 63)
  return isValidWelcomeName(candidate) ? candidate : "workspace"
}
const PROLOGUE = text("opencode-link-v1")
const HOME = text("opencode-link-v1/home:")
const MACHINE = text("opencode-link-v1/machine:")
const KEY = 32
const SIGNATURE = 64
const TAG = 16
// A reconnect sends zeros where an enrolment sends its secret, so a relay cannot tell the two apart by length.
const NO_SECRET = new Uint8Array(KEY)
const FIRST = KEY
const SECOND = KEY + KEY + TAG + (KEY + SIGNATURE) + TAG
const THIRD = KEY + TAG + (KEY + SIGNATURE + 1 + KEY) + TAG
const DEADLINE = "10 seconds"
/** Each direction rekeys after this many transport messages: 2^20 frames of at most 64 KiB is 64 GiB per AES-GCM key. */
const REKEY_INTERVAL = 2 ** 20

/** A CipherState as JSON: its key in base64url and its nonce in decimal, so a nonce past 2^53 keeps every digit. */
const CipherStateSnapshot = Schema.Struct({ key: Schema.Uint8ArrayFromBase64Url, nonce: Schema.BigIntFromString })

/**
 * What `resume` needs to carry on a link `serve` was serving, with no handshake and no hello: the machine the handshake
 * proved, the hello the driver is given, and both ciphers as they stand. Its JSON form fits a Durable Object WebSocket
 * attachment. The transport inside is a live key and nonce: whoever holds it must keep a single copy in use, see
 * `Noise.Transport.snapshot`.
 */
export const Resumable = Schema.Struct({
  machine: Environment.ID,
  hello: Hello,
  transport: Schema.Struct({ send: CipherStateSnapshot, receive: CipherStateSnapshot }),
})
export type Resumable = typeof Resumable.Type

export interface ServeOptions {
  /**
   * Called with the link's state once its hello is read, then after every transport message it encrypts or decrypts,
   * in the same synchronous step as the cipher's change, so a caller that saves it never holds a nonce already used.
   * `undefined` while a message is half across in either direction: resuming then would splice its pieces. Nothing is
   * called during the handshake: a link cut before its hello cannot be resumed.
   */
  readonly persist?: (state: Resumable | undefined) => void
}

/** The carrier ended: the connection under it closed. */
export class Closed extends Schema.TaggedError<Closed>()("Link.Closed", {}) {}

/**
 * One failure for every refused handshake, on either side, saying nothing about which step refused it. The caller
 * closes the carrier; nothing more is sent on it.
 */
export class Refused extends Schema.TaggedError<Refused>()("Link.Refused", {}) {
  override get message() {
    return "The link was refused."
  }
}

/**
 * Carries one binary message at a time, in order: a WebSocket, through whatever relays it. Both `send` and `receive`
 * must be interruptible, or `accept`'s deadline cannot cut short a peer that stops reading or writing.
 */
export interface Carrier {
  /** Read on demand, so a path change is reflected by the next machine list. */
  readonly describe?: Machine.Connection["describe"]
  readonly send: (message: Uint8Array) => Effect.Effect<void>
  /** The next message, failing once the carrier has ended. */
  readonly receive: Effect.Effect<Uint8Array, Closed>
}

/**
 * Only for tests: the pinned transcript fixes the key pairs, and the rekey tests shorten the interval. Production
 * callers never set these and get fresh key pairs for every connection and a rekey every 2^20 messages.
 */
export interface Fixed {
  readonly static?: Noise.KeyPair
  readonly ephemeral?: Noise.KeyPair
  readonly rekeyInterval?: number
}

export interface DialOptions extends Fixed {
  /** The home's Ed25519 public key: the join string's on first contact, the caller's own record of it afterwards. */
  readonly home: Uint8Array
  /** The dialling side's long-term Ed25519 key, the one the home pairs with a machine. */
  readonly identity: Identity.Key
  /**
   * The join secret, on first contact only. Forget it only once `dial` succeeds: until then the caller cannot know
   * whether the home received it, and a home that already paired this key lets it in again whatever secret it brings.
   */
  readonly secret?: Uint8Array
}

type Authenticate = (peer: {
  readonly key: Uint8Array
  readonly hasSecret: boolean
  readonly secret: Uint8Array
}) => Effect.Effect<Environment.ID, Refused>

// A key the home already knows is a reconnect whatever else the message carries; an unknown key needs a valid secret.
const authenticateMachine =
  (machines: Machines.Interface): Authenticate =>
  (peer) =>
    machines.identify(peer.key).pipe(
      Effect.catch(() => {
        if (peer.hasSecret)
          return machines.join({ secret: peer.secret, key: peer.key }).pipe(Effect.mapError(() => new Refused()))
        return Effect.fail(new Refused())
      }),
    )

/**
 * Logs why this side refused a handshake, then fails with the bare `Refused`: the peer still learns nothing. Defects
 * (such as an unexpected crypto crash) warn; ordinary refusals (bad key, timeout, closed peer) stay at debug so an
 * unauthenticated peer cannot spam warnings.
 */
const refuse = (step: string) => (cause: Cause.Cause<unknown>) =>
  (Cause.hasInterruptsOnly(cause)
    ? Effect.void
    : Cause.hasDies(cause)
      ? Effect.logWarning(`${step} refused the link`, cause)
      : Effect.logDebug(`${step} refused the link`, cause)
  ).pipe(Effect.andThen(Effect.fail(new Refused())))

/**
 * The home's side, called with the carrier of a connection it received.
 *
 * Proves the home's key to the peer, then requires the peer's proof of its own key. A key the home has paired is a
 * reconnect; a key it has not is paired only with a valid join secret for one of its machines. On success the home
 * has already sent the welcome, the machine's name, and returns that machine's id with `send` and `receive`, the
 * ciphers for every later message on this carrier, in order.
 *
 * Anything else, including ten seconds passing, is `Refused`, and nothing that says why reaches the peer: the caller
 * closes the carrier. Interrupting `accept` interrupts it; that is never turned into `Refused`.
 */
export const accept = Effect.fn("Link.accept")(
  function* (carrier: Carrier, fixed: Fixed = {}) {
    const machines = yield* Machines.Service
    const accepted = yield* handshake(carrier, authenticateMachine(machines), fixed)
    return { machine: accepted.machine, send: accepted.ciphers.send, receive: accepted.ciphers.receive }
  },
  Effect.timeout(DEADLINE),
  Effect.catchCause(refuse("Link.accept")),
)

export type ParsedHello =
  | { readonly _tag: "Accepted"; readonly hello: Hello }
  | { readonly _tag: "Rejected"; readonly reason: Machine.Refusal }

/** A worker's first message: its hello, or why the home cannot serve it. */
export const parseHello = (bytes: Uint8Array): ParsedHello => {
  const unreadable: ParsedHello = { _tag: "Rejected", reason: { type: "protocol-error" } }
  const message = Option.flatMap(decodeUtf8(bytes), decodeJson)
  const version = Option.flatMap(message, decodeHelloProtocol)
  if (Option.isNone(message) || Option.isNone(version)) return unreadable
  if (version.value.protocol !== PROTOCOL)
    return { _tag: "Rejected", reason: { type: "protocol-mismatch", worker: version.value.protocol, server: PROTOCOL } }
  const hello = decodeHello(message.value)
  if (Option.isNone(hello)) return unreadable
  return { _tag: "Accepted", hello: hello.value }
}

/** Logs why a worker that proved its key was refused its hello. */
export const logRefusal = (machine: Environment.ID, reason: Machine.Refusal) =>
  Effect.logWarning(`Refused machine ${machine}: ${Machine.describeRefusal(reason)}`)

const serveWith = Effect.fnUntraced(function* (
  carrier: Carrier,
  authenticate: Authenticate,
  refused: (machine: Environment.ID, reason: Machine.Refusal) => Effect.Effect<void>,
  fixed: Fixed,
  options: ServeOptions,
) {
  const accepted = yield* Effect.gen(function* () {
    const accepted = yield* handshake(carrier, authenticate, fixed)
    return { ...accepted, first: yield* Frames.read(carrier, accepted.ciphers.receive) }
  }).pipe(Effect.timeout(DEADLINE), Effect.catchCause(refuse("Link.serve")))
  const parsed = parseHello(accepted.first)
  if (parsed._tag === "Rejected") {
    yield* logRefusal(accepted.machine, parsed.reason)
    yield* refused(accepted.machine, parsed.reason)
    // Tells a worker on another protocol which protocols this home speaks and, when it is the older one, a version it
    // would serve, so it can update itself. Best effort: the refusal stands whether or not this reaches it.
    if (parsed.reason.type === "protocol-mismatch")
      yield* toWorker
        .encode({
          type: "hello-refused",
          reason: "protocol-mismatch",
          minProtocol: PROTOCOL,
          maxProtocol: PROTOCOL,
          ...(parsed.reason.worker < parsed.reason.server ? { recommendedVersion: WORKER_VERSION } : {}),
        })
        .pipe(
          Effect.flatMap((bytes) => Frames.write(carrier, accepted.ciphers.send, bytes)),
          Effect.timeout(DEADLINE),
          Effect.ignore,
        )
    return yield* new Refused()
  }
  return yield* open(carrier, { ...accepted, hello: parsed.hello }, options)
})

/** A link past its hello: its frames, and `options.persist` told of every change to its ciphers from now on. */
const open = Effect.fnUntraced(function* (
  carrier: Carrier,
  link: {
    readonly machine: Environment.ID
    readonly hello: Hello
    readonly transport: Noise.Transport
    readonly ciphers: Frames.Ciphers
  },
  options: ServeOptions,
) {
  const persist = options.persist
  const half = { sending: false, receiving: false }
  const save = () => {
    // A failed cipher ends the link: nothing is resumable.
    const transport = link.transport.snapshot()
    persist?.(
      Result.isSuccess(transport) && !half.sending && !half.receiving
        ? { machine: link.machine, hello: link.hello, transport: transport.success }
        : undefined,
    )
  }
  save()
  const ciphers: Frames.Ciphers = persist
    ? {
        send: {
          encrypt: (plaintext) => {
            const result = link.ciphers.send.encrypt(plaintext)
            half.sending = Result.isSuccess(result) && Frames.continues(plaintext)
            save()
            return result
          },
        },
        receive: {
          decrypt: (ciphertext) => {
            const result = link.ciphers.receive.decrypt(ciphertext)
            half.receiving = Result.isSuccess(result) && Frames.continues(result.success)
            save()
            return result
          },
        },
      }
    : link.ciphers
  const frames = yield* Frames.open(carrier, ciphers, workerCodec)
  return {
    machine: link.machine,
    connection: { hello: link.hello, send: frames.send, messages: frames.messages, describe: carrier.describe },
  }
})

/**
 * The home's side of a connection to a worker, called with the carrier it received.
 *
 * Runs `accept`'s handshake, then requires the worker's first message to be a valid hello, all inside the same ten
 * seconds. Returns the machine the handshake proved, which the hello cannot change, and a `Connection` for the driver:
 * the caller serves it with `Machines.connect(machine, connection)` in the scope the link's fibers live in, and closes
 * that scope and the carrier once it returns. Anything else before that is `Refused`, as with `accept`, except that a
 * paired worker whose hello fails with a protocol mismatch is sent a best-effort `hello-refused` hint first.
 */
export const serve = Effect.fn("Link.serve")(function* (
  carrier: Carrier,
  fixed: Fixed = {},
  options: ServeOptions = {},
) {
  const machines = yield* Machines.Service
  return yield* serveWith(carrier, authenticateMachine(machines), machines.refuse, fixed, options)
})

/**
 * Carries on a link `serve` was serving, from the state `options.persist` last saved, over the same carrier: no
 * handshake and no hello, so the worker sees nothing happen. Returns what `serve` does, for `Machines.connect`.
 * `Refused` when the state holds no usable cipher. The caller must have stopped the copy it resumes from, and
 * `fixed.rekeyInterval` must be the one the link was served with.
 */
export const resume = Effect.fn("Link.resume")(function* (
  carrier: Carrier,
  state: Resumable,
  fixed: Fixed = {},
  options: ServeOptions = {},
) {
  const transport = yield* Effect.fromResult(Noise.restoreTransport(state.transport)).pipe(
    Effect.mapError(() => new Refused()),
  )
  const interval = fixed.rekeyInterval ?? REKEY_INTERVAL
  // Only the count since the last rekey matters, and it stays exact however large the nonce.
  const ciphers = Frames.rekeying(transport, interval, {
    sent: Number(state.transport.send.nonce % BigInt(interval)),
    received: Number(state.transport.receive.nonce % BigInt(interval)),
  })
  return yield* open(carrier, { machine: state.machine, hello: state.hello, transport, ciphers }, options)
})

/**
 * Serves a direct (pull-mode or relay-bridged) link to a worker whose Ed25519 public key `peerKey` is already
 * pinned by the caller (e.g. a cloud VM or sandbox binding), without consulting `Machines.Service`.
 */
export const serveDirect = Effect.fn("Link.serveDirect")(function* (
  carrier: Carrier,
  options: { readonly machine: Environment.ID; readonly peerKey: Uint8Array },
  fixed: Fixed = {},
) {
  const expected = new Uint8Array(options.peerKey)
  if (expected.length !== KEY) return yield* new Refused()
  return yield* serveWith(
    carrier,
    (peer) =>
      !peer.hasSecret && same(peer.key, expected) ? Effect.succeed(options.machine) : Effect.fail(new Refused()),
    () => Effect.void,
    fixed,
    {},
  )
})

const handshake = Effect.fnUntraced(function* (carrier: Carrier, authenticate: Authenticate, fixed: Fixed) {
  const identity = yield* Identity.Service
  const local = fixed.static ?? Noise.generateKeyPair()
  const noise = yield* Effect.fromResult(
    Noise.handshake({ initiator: false, prologue: PROLOGUE, static: local, ephemeral: fixed.ephemeral }),
  )
  yield* Effect.fromResult(noise.read(yield* receive(carrier, FIRST)))
  const signature = yield* identity.sign(concat(HOME, local.publicKey, yield* Effect.fromNullishOr(noise.hash)))
  yield* carrier.send(yield* Effect.fromResult(noise.write(concat(yield* identity.publicKey(), signature))))
  const h2 = yield* Effect.fromNullishOr(noise.hash)
  const payload = yield* Effect.fromResult(noise.read(yield* receive(carrier, THIRD)))
  const key = payload.slice(0, KEY)
  const signed = concat(MACHINE, yield* Effect.fromNullishOr(noise.remoteStatic), h2)
  if (!Identity.verify(key, signed, payload.subarray(KEY, KEY + SIGNATURE))) return yield* new Refused()
  const flag = payload[KEY + SIGNATURE]
  const secret = payload.slice(KEY + SIGNATURE + 1)
  if (flag > 1 || (flag === 0 && !same(secret, NO_SECRET))) return yield* new Refused()
  const machine = yield* authenticate({ key, hasSecret: flag === 1, secret })
  const transport = yield* Effect.fromResult(noise.split())
  const ciphers = Frames.rekeying(transport, fixed.rekeyInterval ?? REKEY_INTERVAL)
  yield* carrier.send(yield* Effect.fromResult(ciphers.send.encrypt(text(toWelcomeName(machine)))))
  return { machine, transport, ciphers }
})

/**
 * The side that opens the connection, called with the carrier it opened.
 *
 * Requires the home to prove the key in `options.home` first, and only then proves its own key and sends the join
 * secret, so the secret never reaches any other home. On success returns the machine name the home welcomed it as,
 * with `send` and `receive`, the ciphers for every later message on this carrier, in order.
 *
 * Anything else is `Refused`, and the caller closes the carrier. `dial` has no deadline of its own: the caller bounds
 * it, for example with `Effect.timeout`. Interrupting it interrupts it; that is never turned into `Refused`.
 */
export const dial = Effect.fn("Link.dial")(
  function* (carrier: Carrier, options: DialOptions) {
    const home = new Uint8Array(options.home)
    const secret = options.secret === undefined ? NO_SECRET : new Uint8Array(options.secret)
    if (secret.length !== KEY) return yield* new Refused()
    const local = options.static ?? Noise.generateKeyPair()
    const noise = yield* Effect.fromResult(
      Noise.handshake({ initiator: true, prologue: PROLOGUE, static: local, ephemeral: options.ephemeral }),
    )
    yield* carrier.send(yield* Effect.fromResult(noise.write(new Uint8Array(0))))
    const h1 = yield* Effect.fromNullishOr(noise.hash)
    const payload = yield* Effect.fromResult(noise.read(yield* receive(carrier, SECOND)))
    const signed = concat(HOME, yield* Effect.fromNullishOr(noise.remoteStatic), h1)
    if (!same(payload.subarray(0, KEY), home) || !Identity.verify(home, signed, payload.subarray(KEY)))
      return yield* new Refused()
    const signature = options.identity.sign(concat(MACHINE, local.publicKey, yield* Effect.fromNullishOr(noise.hash)))
    const flag = Uint8Array.of(options.secret === undefined ? 0 : 1)
    yield* carrier.send(
      yield* Effect.fromResult(noise.write(concat(options.identity.publicKey, signature, flag, secret))),
    )
    const ciphers = Frames.rekeying(yield* Effect.fromResult(noise.split()), options.rekeyInterval ?? REKEY_INTERVAL)
    const welcome = utf8.decode(yield* Effect.fromResult(ciphers.receive.decrypt(yield* carrier.receive)))
    if (!isValidWelcomeName(welcome)) return yield* new Refused()
    return { machine: welcome, send: ciphers.send, receive: ciphers.receive }
  },
  Effect.catchCause(refuse("Link.dial")),
)

/**
 * The side that opens the connection, called with the carrier it opened: the worker, and the reference for the Rust
 * one.
 *
 * Runs `dial`'s handshake and returns the machine name the home welcomed it as, `send` for messages to the home, and
 * `messages` from it, each a wire.ts message. A worker's first `send` must be its hello, or the home refuses it. The
 * link's fibers live in the caller's scope, and the link ends as `Frames.open` says, ending `messages`: the caller then
 * closes the carrier and that scope. Bounded and refused as `dial` is.
 */
export const connect = Effect.fn("Link.connect")(function* (carrier: Carrier, options: DialOptions) {
  const dialed = yield* dial(carrier, options)
  const frames = yield* Frames.open(carrier, dialed, { decode: toWorker.decode, encode: fromWorker.encode })
  return { machine: dialed.machine, send: frames.send, messages: frames.messages }
})

/** The next message, refused unless it has exactly the length its step's layout gives it, before Noise reads it. */
const receive = (carrier: Carrier, length: number) =>
  Effect.flatMap(carrier.receive, (message) =>
    message.length === length ? Effect.succeed(message) : Effect.fail(new Refused()),
  )

const utf8 = new TextDecoder("utf-8", { fatal: true })

/** A wire.ts message as the UTF-8 JSON a frame carries. */
const json = <T>(schema: Schema.Codec<T, string>): Frames.Codec<T, T> => ({
  decode: (bytes) =>
    Effect.flatMap(
      Effect.try(() => utf8.decode(bytes)),
      Schema.decodeEffect(schema),
    ),
  encode: (message) => Effect.map(Schema.encodeEffect(schema)(message), text),
})
const decodeHelloProtocol = Schema.decodeUnknownOption(
  Schema.Struct({ type: Schema.Literal("hello"), protocol: Schema.Number }),
)
const decodeHello = Schema.decodeUnknownOption(Hello)
const decodeJson = Schema.decodeUnknownOption(Schema.fromJsonString(Schema.Unknown))
const decodeUtf8 = Option.liftThrowable((bytes: Uint8Array) => utf8.decode(bytes))
const fromWorker = json(Schema.fromJsonString(FromWorker))
const toWorker = json(Schema.fromJsonString(ToWorker))

export const workerCodec: Frames.Codec<Exclude<FromWorker, Hello>, ToWorker> = {
  // A second hello is as bad as any other message that is not valid here.
  decode: (bytes) =>
    Effect.flatMap(fromWorker.decode(bytes), (message) =>
      message.type === "hello" ? Effect.fail(new Refused()) : Effect.succeed(message),
    ),
  encode: toWorker.encode,
}

const concat = (...parts: ReadonlyArray<Uint8Array>) => new Uint8Array(Buffer.concat(parts))

const same = (left: Uint8Array, right: Uint8Array) => Buffer.compare(left, right) === 0
```
## packages/core/src/machine/frames.ts
```ts
export * as Frames from "./frames.js"

import { Deferred, Effect, Queue, Result, Stream } from "effect"
import type { Carrier } from "./link.js"
import type { Noise } from "./noise.js"

// What the link carries once its handshake is done. Each carrier message is one Noise transport message, and its
// plaintext is one frame: a tag byte, then a piece of an application message, one wire.ts message as UTF-8 JSON.
//
//   0x00  final   the last or only piece of a message, of any length, empty included
//   0x01  more    a piece the next frame continues, always exactly PIECE (65,518) bytes
//
// A message too long for one frame is split across frames in order, and pieces of two messages never interleave in one
// direction. Every failure to decrypt, reassemble, decode or validate ends the link: nothing is skipped and nothing is
// answered.

const FINAL = 0
const MORE = 1
/** Noise's authentication tag, which every frame ends with, so nothing shorter is ever a frame. */
export const MIN_FRAME = 16
/** Noise's largest message, so nothing longer is ever a frame. */
export const MAX_FRAME = 65_535
/** Noise's largest message, 65,535 bytes, less its 16-byte tag and the frame's tag byte. */
const PIECE = MAX_FRAME - MIN_FRAME - 1
/**
 * The largest message either side sends or accepts, in bytes of JSON. The largest file the home reads whole is
 * video-generate's 100 MiB input (`MAX_INPUT_BYTES`), which base64 turns into about 133.4 MiB; the rest is headroom for
 * the JSON around it. A worker refuses a larger read with an `fs` error instead of sending it.
 */
export const MAX_MESSAGE = 160 * 1024 * 1024

/** One cipher per direction, each rekeying itself: see `rekeying`. */
export type Ciphers = ReturnType<typeof rekeying>

export interface Codec<In, Out> {
  readonly decode: (bytes: Uint8Array) => Effect.Effect<In, unknown>
  readonly encode: (message: Out) => Effect.Effect<Uint8Array, unknown>
}

/** Whether a frame's plaintext is a piece the next frame continues, so its message is still half across. */
export const continues = (frame: Uint8Array) => frame[0] === MORE

/** The next message's bytes, reassembled from its frames, failing on a bad frame or a message over `MAX_MESSAGE`. */
export const read = (carrier: Carrier, cipher: Ciphers["receive"]) =>
  Effect.gen(function* () {
    const pieces: Uint8Array[] = []
    let size = 0
    while (true) {
      const frame = yield* Effect.fromResult(cipher.decrypt(yield* carrier.receive))
      const tag = frame[0]
      // A full `more` bounds the pieces held for one message by MAX_MESSAGE / PIECE, whatever the peer sends.
      if (tag !== FINAL && (tag !== MORE || frame.length !== PIECE + 1)) return yield* Effect.fail("BadFrame" as const)
      size += frame.length - 1
      if (size > MAX_MESSAGE) return yield* Effect.fail("TooLong" as const)
      pieces.push(frame.subarray(1))
      if (tag === FINAL) return pieces.length === 1 ? pieces[0] : new Uint8Array(Buffer.concat(pieces))
    }
  })

/** Sends one message as frames, in order, refusing one over `MAX_MESSAGE` before anything is sent. */
export const write = (carrier: Carrier, cipher: Ciphers["send"], message: Uint8Array) =>
  message.length > MAX_MESSAGE
    ? Effect.fail("TooLong" as const)
    : Effect.forEach(
        Array.from({ length: Math.max(1, Math.ceil(message.length / PIECE)) }, (_, index) => index * PIECE),
        (offset) => {
          const last = offset + PIECE >= message.length
          const frame = new Uint8Array(
            Buffer.concat([Uint8Array.of(last ? FINAL : MORE), message.subarray(offset, offset + PIECE)]),
          )
          return Effect.flatMap(Effect.fromResult(cipher.encrypt(frame)), carrier.send)
        },
        { discard: true },
      )

/**
 * Carries messages over a link whose handshake is done, until it ends.
 *
 * `send` queues a message for one fiber, forked in the caller's scope, that alone encrypts and writes; the queue holds
 * messages until that fiber takes them, so a slow carrier holds back only what was already sent. `messages` reads as
 * it is pulled, so a peer cannot get further ahead than the carrier buffers, and only pulling notices a carrier that
 * ended or a bad frame. The link ends then, on a message to send over `MAX_MESSAGE`, or when the scope closes:
 * `messages` ends and every later `send` is dropped. The caller then closes the carrier and the scope.
 *
 * `messages` has one reader: two would split a message's pieces between them. Nothing here bounds the bytes waiting in
 * the outbox behind a carrier that stops reading, or the time between pieces of one message: the endpoint that owns the
 * socket sets those limits (an idle timeout, a send buffer limit) and closes the scope on every exit.
 */
export const open = <In, Out>(carrier: Carrier, ciphers: Ciphers, codec: Codec<In, Out>) =>
  Effect.gen(function* () {
    const outbox = yield* Queue.unbounded<Out>()
    const ended = yield* Deferred.make<void>()
    const end = Effect.andThen(Deferred.succeed(ended, undefined), Queue.shutdown(outbox))
    // On the scope, not only on the writer: a writer interrupted before its first step never runs its own finalizers.
    yield* Effect.addFinalizer(() => end)
    yield* Effect.forkScoped(
      Effect.forever(
        Effect.flatMap(Queue.take(outbox), (message) =>
          Effect.flatMap(codec.encode(message), (bytes) => write(carrier, ciphers.send, bytes)),
        ),
      ).pipe(Effect.ignore, Effect.ensuring(end)),
    )
    return {
      send: (message: Out) => {
        Queue.offerUnsafe(outbox, message)
      },
      // Checked before each read, since `interruptWhen` would start the read first and deliver a frame already waiting.
      messages: Stream.fromEffectRepeat(
        Effect.suspend(() =>
          Deferred.isDoneUnsafe(ended)
            ? Effect.fail("Ended" as const)
            : Effect.flatMap(read(carrier, ciphers.receive), codec.decode),
        ).pipe(Effect.onError(() => end)),
      ).pipe(Stream.interruptWhen(Deferred.await(ended)), Stream.ignore),
    }
  })

// Each direction rekeys itself after every `interval`th transport message it carries, the welcome included: the sender
// once it has encrypted that message and the receiver once it has decrypted it. Both sides count the same messages, so
// nothing on the wire says when. A transport restored from a snapshot counts on from its nonces: each direction's count
// is the nonce of its next message, since both start at zero and step once per message.
export const rekeying = (transport: Noise.Transport, interval: number, counted = { sent: 0, received: 0 }) => {
  let sent = counted.sent
  let received = counted.received
  return {
    send: {
      encrypt: (plaintext: Uint8Array) =>
        Result.map(transport.send.encrypt(plaintext), (ciphertext) => {
          if (++sent % interval === 0) transport.send.rekey()
          return ciphertext
        }),
    },
    receive: {
      decrypt: (ciphertext: Uint8Array) =>
        Result.map(transport.receive.decrypt(ciphertext), (plaintext) => {
          if (++received % interval === 0) transport.receive.rekey()
          return plaintext
        }),
    },
  }
}
```
## packages/core/src/machine/noise.ts
```ts
export * as Noise from "./noise.js"

import { createCipheriv, createDecipheriv, createHash, createHmac, randomBytes } from "node:crypto"
import { Result } from "effect"
import { derivePublicKey, sharedSecret } from "#x25519"

// Noise_XX_25519_AESGCM_SHA256 as the Noise Protocol Framework, revision 34, defines it:
// https://noiseprotocol.org/noise.html. Section numbers below refer to that text.
//
// Bytes are copied on the way in and on the way out: this module never keeps an array its caller holds and never hands
// out one it keeps, so a caller reusing a socket buffer or filling a returned key cannot change a handshake.

const PROTOCOL_NAME = "Noise_XX_25519_AESGCM_SHA256"
const DHLEN = 32
const HASHLEN = 32
const TAGLEN = 16
const MAX_MESSAGE = 65_535
const MAX_NONCE = 2n ** 64n - 1n
const EMPTY = new Uint8Array(0)
// Section 7.5. XX has no pre-messages; the initiator writes messages 1 and 3, the responder message 2.
const PATTERN = [["e"], ["e", "ee", "s", "es"], ["s", "se"]] as const

/**
 * Every failure ends the handshake or cipher it came from: later calls fail with `WrongStep`. `BadKey` is a key that
 * is not 32 bytes, refused before a key pair, handshake or restored transport exists; `BadNonce` a restored nonce
 * that is negative or spent.
 */
export type Failure = "WrongStep" | "BadMessage" | "TooLong" | "BadKey" | "BadNonce"

const wrongStep = Result.fail<Failure>("WrongStep")
const badMessage = Result.fail<Failure>("BadMessage")
const tooLong = Result.fail<Failure>("TooLong")
const badKey = Result.fail<Failure>("BadKey")
const badNonce = Result.fail<Failure>("BadNonce")

/** The two CipherStates of section 5.2's Split: one for the messages this side sends, one for those it receives. */
export interface Transport {
  readonly send: {
    readonly encrypt: (plaintext: Uint8Array) => Result.Result<Uint8Array, Failure>
    readonly rekey: () => void
  }
  /** Any message but the next one fails: transport messages arrive in order or not at all. */
  readonly receive: {
    readonly decrypt: (ciphertext: Uint8Array) => Result.Result<Uint8Array, Failure>
    readonly rekey: () => void
  }
  /**
   * Both CipherStates as they stand, for `restoreTransport`, or `WrongStep` once either has failed. A snapshot is the
   * right to use its nonces: restoring one while this transport, or another restored from the same snapshot, still
   * sends would encrypt two messages under one key and nonce.
   */
  readonly snapshot: () => Result.Result<TransportSnapshot, Failure>
}

/** One CipherState of section 5.1: its key k, and n, the nonce of the next message it encrypts or decrypts. */
export interface CipherStateSnapshot {
  readonly key: Uint8Array
  readonly nonce: bigint
}

export interface TransportSnapshot {
  readonly send: CipherStateSnapshot
  readonly receive: CipherStateSnapshot
}

/**
 * Raw 32-byte X25519 keys. Nothing here zeroes a private key after use: the runtime keeps copies this module cannot
 * reach, so it would be theatre. Dropping the handshake when it is done is the real lifetime control.
 */
export interface KeyPair {
  readonly publicKey: Uint8Array
  readonly privateKey: Uint8Array
}

export interface Options {
  readonly initiator: boolean
  readonly prologue: Uint8Array
  readonly static: KeyPair
  /**
   * Only for reproducing published test vectors, which fix it. Production callers omit it and get a fresh key pair:
   * an ephemeral used twice gives up forward secrecy.
   */
  readonly ephemeral?: KeyPair
}

/** Section 12.1 GENERATE_KEYPAIR: any 32 random bytes are an X25519 private key. */
export const generateKeyPair = () => derive(new Uint8Array(randomBytes(DHLEN)))

/** The key pair of a raw 32-byte X25519 private key. */
export const keyPair = (privateKey: Uint8Array) =>
  privateKey.length === DHLEN ? Result.succeed(derive(new Uint8Array(privateKey))) : badKey

/** Section 5.3: an XX HandshakeState for one side, or `BadKey` when a key in `options` is not 32 bytes. */
export const handshake = (options: Options) => {
  const keys = options.ephemeral ? [options.static, options.ephemeral] : [options.static]
  if (!keys.every((pair) => pair.publicKey.length === DHLEN && pair.privateKey.length === DHLEN)) return badKey
  // Read once: a role or key changed on `options` later must not reach this handshake.
  const initiator = options.initiator
  const s = copyKeyPair(options.static)
  const e = options.ephemeral ? copyKeyPair(options.ephemeral) : generateKeyPair()
  // Section 5.2 InitializeSymmetric: the name fits in HASHLEN, so h is the name padded with zeros, not its hash.
  let h = new Uint8Array(HASHLEN)
  h.set(Buffer.from(PROTOCOL_NAME))
  let ck = h
  let cipher = cipherState(undefined)
  let re: Uint8Array | undefined
  let rs: Uint8Array | undefined
  let step = 0
  let taken = false
  let failed = false

  const mixHash = (data: Uint8Array) => {
    h = new Uint8Array(createHash("sha256").update(h).update(data).digest())
  }
  const mixKey = (inputKeyMaterial: Uint8Array) => {
    const [chainingKey, tempK] = hkdf(ck, inputKeyMaterial)
    ck = chainingKey
    cipher = cipherState(tempK)
  }
  const encryptAndHash = (plaintext: Uint8Array) =>
    Result.map(cipher.encryptWithAd(h, plaintext), (ciphertext) => {
      mixHash(ciphertext)
      return ciphertext
    })
  const decryptAndHash = (ciphertext: Uint8Array) =>
    Result.map(cipher.decryptWithAd(h, ciphertext), (plaintext) => {
      mixHash(ciphertext)
      return plaintext
    })
  // Section 7: in "es" the first letter is the initiator's key and the second the responder's; each side uses the
  // private key it holds and the public key it received.
  const mixDh = (token: "ee" | "es" | "se") => {
    const local = initiator ? token[0] : token[1]
    const remote = initiator ? token[1] : token[0]
    const remoteKey = remote === "e" ? re : rs
    if (remoteKey === undefined) return badMessage
    return Result.map(dh(local === "e" ? e : s, remoteKey), mixKey)
  }
  const turn = (writing: boolean) => !failed && step < PATTERN.length && (step % 2 === 0) === (initiator === writing)
  const guard = <A>(result: Result.Result<A, Failure>) => {
    if (Result.isFailure(result)) failed = true
    return result
  }

  mixHash(options.prologue)

  return Result.succeed({
    /** Section 5.3 WriteMessage: the next handshake message, carrying `payload`. */
    write: (payload: Uint8Array) =>
      guard(
        Result.gen(function* () {
          if (!turn(true)) return yield* wrongStep
          const parts: Uint8Array[] = []
          for (const token of PATTERN[step]) {
            if (token === "e") {
              parts.push(e.publicKey)
              mixHash(e.publicKey)
              continue
            }
            if (token === "s") {
              parts.push(yield* encryptAndHash(s.publicKey))
              continue
            }
            yield* mixDh(token)
          }
          parts.push(yield* encryptAndHash(payload))
          const message = new Uint8Array(Buffer.concat(parts))
          if (message.length > MAX_MESSAGE) return yield* tooLong
          step++
          return message
        }),
      ),
    /** Section 5.3 ReadMessage: the payload inside the peer's next handshake message. */
    read: (message: Uint8Array) =>
      guard(
        Result.gen(function* () {
          if (!turn(false)) return yield* wrongStep
          if (message.length > MAX_MESSAGE) return yield* tooLong
          let offset = 0
          for (const token of PATTERN[step]) {
            if (token === "e") {
              if (message.length - offset < DHLEN) return yield* badMessage
              re = new Uint8Array(message.subarray(offset, offset + DHLEN))
              offset += DHLEN
              mixHash(re)
              continue
            }
            if (token === "s") {
              const length = DHLEN + (cipher.hasKey() ? TAGLEN : 0)
              if (message.length - offset < length) return yield* badMessage
              rs = yield* decryptAndHash(message.subarray(offset, offset + length))
              offset += length
              continue
            }
            yield* mixDh(token)
          }
          const payload = yield* decryptAndHash(message.subarray(offset))
          step++
          return payload
        }),
      ),
    /** The peer's static public key, once the message carrying it has been read and authenticated. */
    get remoteStatic() {
      return failed || rs === undefined ? undefined : new Uint8Array(rs)
    },
    /**
     * The handshake hash h so far: before message 1 it covers the protocol name and prologue, after each message every
     * message up to it. Once the handshake is complete it is the channel binding of section 11.2.
     */
    get hash() {
      return failed ? undefined : new Uint8Array(h)
    },
    /** Section 5.2 Split, once: a second pair of CipherStates with the same keys would reuse nonces. */
    split: () => {
      if (failed || taken || step < PATTERN.length) return guard(wrongStep)
      taken = true
      const [initiatorToResponder, responderToInitiator] = hkdf(ck, EMPTY)
      return Result.succeed(
        transport(
          cipherState(initiator ? initiatorToResponder : responderToInitiator),
          cipherState(initiator ? responderToInitiator : initiatorToResponder),
        ),
      )
    },
  })
}

/**
 * The transport a `snapshot` was taken of, carrying on from its nonces: what it encrypts, decrypts and rekeys is
 * byte for byte what the original would have. `BadKey` when a key is not 32 bytes, `BadNonce` when a nonce is
 * negative or spent. The snapshot's owner keeps the rule `snapshot` gives: one live copy of each nonce.
 */
export const restoreTransport = (snapshot: TransportSnapshot) => {
  const states = [snapshot.send, snapshot.receive]
  if (!states.every((state) => state.key.length === DHLEN)) return badKey
  if (!states.every((state) => state.nonce >= 0n && state.nonce < MAX_NONCE)) return badNonce
  return Result.succeed(
    transport(
      cipherState(new Uint8Array(snapshot.send.key), snapshot.send.nonce),
      cipherState(new Uint8Array(snapshot.receive.key), snapshot.receive.nonce),
    ),
  )
}

const transport = (send: CipherState, receive: CipherState): Transport => ({
  send: { encrypt: (plaintext) => send.encryptWithAd(EMPTY, plaintext), rekey: send.rekey },
  receive: { decrypt: (ciphertext) => receive.decryptWithAd(EMPTY, ciphertext), rekey: receive.rekey },
  snapshot: () => {
    const sending = send.state()
    const receiving = receive.state()
    return sending && receiving ? Result.succeed({ send: sending, receive: receiving }) : wrongStep
  },
})

type CipherState = ReturnType<typeof cipherState>

/**
 * Section 5.1. Unlike the spec, which keeps n after a failed DECRYPT so a caller may skip the message, any failure ends
 * the CipherState: on an ordered link a forged or lost message ends the link.
 */
const cipherState = (initial: Uint8Array | undefined, nonce = 0n) => {
  let k = initial
  let n = nonce
  let failed = false
  const usable = () => !failed && n < MAX_NONCE
  const advance = (result: Result.Result<Uint8Array, Failure>) => {
    failed = Result.isFailure(result)
    n++
    return result
  }
  return {
    hasKey: () => k !== undefined,
    encryptWithAd: (ad: Uint8Array, plaintext: Uint8Array) => {
      if (k === undefined) return Result.succeed(new Uint8Array(plaintext))
      if (!usable()) return wrongStep
      if (plaintext.length + TAGLEN > MAX_MESSAGE) return advance(tooLong)
      return advance(Result.succeed(encrypt(k, n, ad, plaintext)))
    },
    decryptWithAd: (ad: Uint8Array, ciphertext: Uint8Array) => {
      if (k === undefined) return Result.succeed(new Uint8Array(ciphertext))
      if (!usable()) return wrongStep
      if (ciphertext.length > MAX_MESSAGE) return advance(tooLong)
      return advance(decrypt(k, n, ad, ciphertext))
    },
    /**
     * Section 5.1 Rekey() with section 4.2's default REKEY: k becomes the first 32 bytes of
     * ENCRYPT(k, maxnonce, zerolen, zeros[32]). n is kept.
     */
    rekey: () => {
      if (k !== undefined) k = encrypt(k, MAX_NONCE, EMPTY, new Uint8Array(32)).slice(0, 32)
    },
    /** A copy of k with n, or undefined once failed, spent, or without a key. */
    state: (): CipherStateSnapshot | undefined =>
      k === undefined || !usable() ? undefined : { key: new Uint8Array(k), nonce: n },
  }
}

/**
 * Section 12.1 DH. Uses `#x25519` (native `node:crypto` on Node/Bun, RFC 7748 JS on `workerd` where `node:crypto`
 * cannot use an SPKI-imported peer key). Refuses both runtime rejections and all-zero low-order outputs.
 */
const dh = (keyPair: KeyPair, publicKey: Uint8Array) => {
  const shared = sharedSecret(keyPair.privateKey, publicKey)
  if (!shared) return badMessage
  // OR every byte rather than stop at the first non-zero one, so the time taken says nothing about the secret.
  if (shared.reduce((bits, byte) => bits | byte, 0) === 0) return badMessage
  return Result.succeed(shared)
}

/** Section 12.3 AESGCM: 32 zero bits, then the counter as a 64-bit big-endian integer. */
const nonce = (n: bigint) => {
  const bytes = Buffer.alloc(12)
  bytes.writeBigUInt64BE(n, 4)
  return bytes
}

// workerd's AES-GCM fails `final` with "Authentication failed" after `setAAD` or `update` with zero bytes, which every
// transport message's empty ad and every empty payload would hit. GCM defines empty ad and empty text as no ad and no
// text (NIST SP 800-38D), so skipping those calls gives the same bytes on every runtime.

/** Section 12.3 ENCRYPT: the 16-byte tag is appended to the ciphertext. */
const encrypt = (k: Uint8Array, n: bigint, ad: Uint8Array, plaintext: Uint8Array) => {
  const cipher = createCipheriv("aes-256-gcm", k, nonce(n), { authTagLength: TAGLEN })
  if (ad.length > 0) cipher.setAAD(ad)
  const body = plaintext.length > 0 ? cipher.update(plaintext) : EMPTY
  return new Uint8Array(Buffer.concat([body, cipher.final(), cipher.getAuthTag()]))
}

/** Section 12.3 DECRYPT. The tag check inside `final` is the only comparison of secrets this module makes. */
const decrypt = (k: Uint8Array, n: bigint, ad: Uint8Array, ciphertext: Uint8Array) => {
  if (ciphertext.length < TAGLEN) return badMessage
  const decipher = createDecipheriv("aes-256-gcm", k, nonce(n), { authTagLength: TAGLEN })
  if (ad.length > 0) decipher.setAAD(ad)
  decipher.setAuthTag(ciphertext.subarray(ciphertext.length - TAGLEN))
  const plaintext =
    ciphertext.length > TAGLEN ? decipher.update(ciphertext.subarray(0, ciphertext.length - TAGLEN)) : EMPTY
  try {
    return Result.succeed(new Uint8Array(Buffer.concat([plaintext, decipher.final()])))
  } catch {
    return badMessage
  }
}

/** Section 4.3 HKDF with two outputs, the only count XX uses; three outputs are for PSK modes. */
const hkdf = (chainingKey: Uint8Array, inputKeyMaterial: Uint8Array) => {
  const tempKey = hmac(chainingKey, inputKeyMaterial)
  const output1 = hmac(tempKey, Uint8Array.of(0x01))
  return [output1, hmac(tempKey, Buffer.concat([output1, Uint8Array.of(0x02)]))] as const
}

const hmac = (key: Uint8Array, data: Uint8Array) => new Uint8Array(createHmac("sha256", key).update(data).digest())

const derive = (privateKey: Uint8Array): KeyPair => ({
  publicKey: derivePublicKey(privateKey),
  privateKey,
})

const copyKeyPair = (pair: KeyPair): KeyPair => ({
  publicKey: new Uint8Array(pair.publicKey),
  privateKey: new Uint8Array(pair.privateKey),
})
```
## packages/core/src/machine/wire.ts
```ts
import { UpdateMode, UpdateState, Version } from "@opencode/schema/machine"
import { Schema } from "effect"
import { FileType } from "../environment/files.js"

// Messages between the home and a machine's worker. Bytes decode to `Uint8Array` and encode to base64, so the JSON
// form of a message is `Schema.encodeSync(ToWorker)(message)` and `Schema.decodeUnknownSync(FromWorker)(json)` reads it.

const Bytes = Schema.Uint8ArrayFromBase64

/** Names a process between the home and the worker. The home makes it when it starts the process. */
export const ProcessID = Schema.String.pipe(Schema.brand("Machine.ProcessID"))
export type ProcessID = typeof ProcessID.Type

/** One run of the worker program. */
export const Instance = Schema.String.pipe(Schema.brand("Machine.Instance"))
export type Instance = typeof Instance.Type

/** The signals a worker can send to a process. */
export const Signal = Schema.Literals(["SIGTERM", "SIGKILL", "SIGINT"])
export type Signal = typeof Signal.Type

const NonNegativeInt = Schema.Int.check(Schema.isGreaterThanOrEqualTo(0))

/** The worker version this home recommends to a worker it refuses, and updates a machine to when none is named. */
export const WORKER_VERSION = "0.2.0"

export { UpdateMode, UpdateState, Version }

const FileInfo = Schema.Struct({ type: FileType, size: NonNegativeInt, mtimeMs: Schema.Finite })

const exit = { type: Schema.Literal("exit"), id: ProcessID, bytes: NonNegativeInt }
/** A file call and its reply carry the same `req`. */
const fs = { type: Schema.Literal("fs"), req: NonNegativeInt }

/** A peer link between two workers, named by the home. */
export const PeerLink = Schema.String.pipe(Schema.brand("Machine.PeerLink"))
export type PeerLink = typeof PeerLink.Type

/** A process the worker still holds, as its hello lists it. */
const listed = { id: ProcessID, pid: NonNegativeInt, bytes: NonNegativeInt }

/**
 * The first message of every connection, reconnects included. It names no machine: which machine sent it is the link's
 * to prove, never the worker's to say.
 */
export const Hello = Schema.Struct({
  type: Schema.Literal("hello"),
  /** The version of the messages after the handshake: a home that does not know a worker's version ends the connection. */
  protocol: Schema.Literal(3),
  /** Node's name for the worker's OS: `win32` gives the machine Windows path rules. */
  os: Schema.String,
  arch: Schema.String,
  /**
   * The worker's home directory, where `~` in a path on this machine starts: an absolute POSIX path, or on Windows a
   * drive (`C:\Users\kit`, `C:/Users/kit`) or UNC (`\\server\share`) path.
   */
  home: Schema.String.check(Schema.isPattern(/^(?:\/|[A-Za-z]:[\\/]|\\\\[^\\/]+[\\/]+[^\\/]+)/)),
  /** The shell every command on this machine runs under, such as `pwsh`. A worker that names none runs `sh`. */
  shell: Schema.optionalKey(Schema.String),
  /** Made once per worker process start: a new value means every process the worker held is gone. */
  instance: Instance,
  processes: Schema.Array(
    Schema.Union([
      Schema.Struct({ ...listed, state: Schema.Literal("running") }),
      Schema.Struct({ ...listed, state: Schema.Literal("exited"), code: Schema.Int }),
      Schema.Struct({ ...listed, state: Schema.Literal("exited"), code: Schema.Null, signal: Schema.String }),
    ]),
  ),
  /** The peer links that are up: they outlive the worker's connection to the home. */
  links: Schema.optionalKey(Schema.Array(PeerLink)),
  /** The worker's own version, so the home can tell it which one to run. */
  version: Schema.optionalKey(Schema.String),
})
export type Hello = typeof Hello.Type

/** The home's grant for one file or one forward on a peer link. */
const Token = Schema.String
const Port = Schema.Int.check(Schema.isBetween({ minimum: 1, maximum: 65_535 }))
const peer = { req: NonNegativeInt }

export const FromWorker = Schema.Union([
  Hello,
  Schema.Struct({ type: Schema.Literal("started"), id: ProcessID, pid: NonNegativeInt }),
  /** A start, attach or kill that could not be done. */
  Schema.Struct({
    type: Schema.Literal("failed"),
    id: ProcessID,
    request: Schema.Literals(["start", "attach", "kill"]),
    message: Schema.String,
  }),
  /** `offset` is the position of the first byte of `data` in the process's merged stdout and stderr. */
  Schema.Struct({
    type: Schema.Literal("output"),
    id: ProcessID,
    offset: NonNegativeInt,
    stream: Schema.Literals(["stdout", "stderr"]),
    data: Bytes,
  }),
  Schema.Struct({ type: Schema.Literal("stdin"), id: ProcessID, req: NonNegativeInt, ok: Schema.Literal(true) }),
  Schema.Struct({
    type: Schema.Literal("stdin"),
    id: ProcessID,
    req: NonNegativeInt,
    ok: Schema.Literal(false),
    message: Schema.String,
  }),
  Schema.Struct({ ...exit, code: Schema.Int }),
  Schema.Struct({ ...exit, code: Schema.Null, signal: Schema.String }),
  Schema.Struct({
    ...fs,
    ok: Schema.Literal(true),
    result: Schema.Union([
      Schema.Null,
      FileInfo,
      Schema.Array(Schema.Struct({ name: Schema.String, type: FileType })),
      Schema.Struct({ info: FileInfo, bytes: Bytes }),
    ]),
  }),
  Schema.Struct({
    ...fs,
    ok: Schema.Literal(false),
    error: Schema.Union([
      Schema.Struct({ kind: Schema.Literals(["not_found", "failed"]), message: Schema.String }),
      Schema.Struct({ kind: Schema.Literal("wrong_kind"), message: Schema.String, actual: FileType }),
    ]),
  }),
  /** The one answer to each peer request, with its `req`. */
  Schema.Struct({ type: Schema.Literal("peer"), ...peer, ok: Schema.Literal(true) }),
  Schema.Struct({ type: Schema.Literal("peer"), ...peer, ok: Schema.Literal(false), message: Schema.String }),
  /** A link that was up ended, on either side. */
  Schema.Struct({ type: Schema.Literal("peer-closed"), link: PeerLink }),
  /**
   * The answer to `update`, with its `req`, then the later progress of the same update with that `req` again:
   * `ok: false` with a `reason` when it will not happen.
   */
  Schema.Struct({
    type: Schema.Literal("update"),
    req: Schema.optionalKey(NonNegativeInt),
    ok: Schema.Boolean,
    state: Schema.optionalKey(UpdateState),
    runningProcesses: Schema.optionalKey(NonNegativeInt),
    activeForwards: Schema.optionalKey(NonNegativeInt),
    reason: Schema.optionalKey(Schema.String),
    message: Schema.optionalKey(Schema.String),
  }),
])
export type FromWorker = typeof FromWorker.Type

/** File calls, with the semantics of the environment's `Files`. */
export const FileCall = Schema.Union([
  Schema.Struct({ ...fs, call: Schema.Literals(["stat", "list", "remove", "mkdir"]), path: Schema.String }),
  Schema.Struct({
    ...fs,
    call: Schema.Literal("read"),
    path: Schema.String,
    range: Schema.optional(Schema.Struct({ offset: NonNegativeInt, length: NonNegativeInt })),
  }),
  Schema.Struct({ ...fs, call: Schema.Literals(["write", "append"]), path: Schema.String, bytes: Bytes }),
  Schema.Struct({ ...fs, call: Schema.Literal("move"), from: Schema.String, to: Schema.String }),
])
export type FileCall = typeof FileCall.Type

/**
 * Peer requests: the home links two workers over Iroh, then grants single file transfers and port forwards on that link.
 * `key` is the other worker's key, which is also its Iroh endpoint id. Nothing on a link runs without a grant.
 */
export const PeerCall = Schema.Union([
  /** Accepts one connection from `key` naming `link`. Answered once it is up, or after 30 seconds without one. */
  Schema.Struct({ type: Schema.Literal("peer-accept"), ...peer, link: PeerLink, key: Schema.String }),
  /** Dials `key` and names `link`. Answered once the other worker accepted. */
  Schema.Struct({ type: Schema.Literal("peer-connect"), ...peer, link: PeerLink, key: Schema.String }),
  /** Takes one file presenting `token` on `link` and writes it to `path` atomically. Answered once it is written. */
  Schema.Struct({ type: Schema.Literal("peer-receive"), ...peer, link: PeerLink, token: Token, path: Schema.String }),
  /** Sends the file at `path` on `link` with `token`. Answered once the other worker wrote it. */
  Schema.Struct({ type: Schema.Literal("peer-send"), ...peer, link: PeerLink, token: Token, path: Schema.String }),
  /** Connects each stream presenting `token` on `link` to its own `127.0.0.1:port`. */
  Schema.Struct({ type: Schema.Literal("peer-allow"), ...peer, link: PeerLink, token: Token, port: Port }),
  /** Listens on `127.0.0.1:port` and carries each connection over `link` with `token`. */
  Schema.Struct({ type: Schema.Literal("peer-forward"), ...peer, link: PeerLink, token: Token, port: Port }),
  /** Ends the grant or listener of `token`: a pending receive fails. */
  Schema.Struct({ type: Schema.Literal("peer-revoke"), ...peer, token: Token }),
  Schema.Struct({ type: Schema.Literal("peer-close"), ...peer, link: PeerLink }),
])
export type PeerCall = typeof PeerCall.Type

export const ToWorker = Schema.Union([
  /** Starts the process and attaches to its output from byte 0. */
  Schema.Struct({
    type: Schema.Literal("start"),
    id: ProcessID,
    argv: Schema.Array(Schema.String),
    cwd: Schema.String,
    /** Set over the worker's own environment. */
    env: Schema.Record(Schema.String, Schema.String),
    stdin: Schema.Boolean,
  }),
  /** Acknowledged after writing to the OS pipe. Null closes it; never replayed. */
  Schema.Struct({ type: Schema.Literal("stdin"), id: ProcessID, req: NonNegativeInt, data: Schema.NullOr(Bytes) }),
  /** Sends output from byte `from` on, then the exit once every byte is sent. Replaces an earlier attach. */
  Schema.Struct({ type: Schema.Literal("attach"), id: ProcessID, from: NonNegativeInt }),
  Schema.Struct({ type: Schema.Literal("kill"), id: ProcessID, signal: Signal }),
  /** Sent once the home has the process's exit: the worker may forget the process and its output. */
  Schema.Struct({ type: Schema.Literal("release"), id: ProcessID }),
  FileCall,
  PeerCall,
  /** Updates to `version` from the machine's own update source, never one the home names. */
  Schema.Struct({
    type: Schema.Literal("update"),
    req: Schema.optionalKey(NonNegativeInt),
    version: Version,
    mode: Schema.optionalKey(UpdateMode),
  }),
  /**
   * The home will not serve this hello, sent just before it closes the connection: it speaks protocols `minProtocol`
   * to `maxProtocol`, and `recommendedVersion` is a worker version it would serve.
   */
  Schema.Struct({
    type: Schema.Literal("hello-refused"),
    reason: Schema.String,
    minProtocol: Schema.optionalKey(NonNegativeInt),
    maxProtocol: Schema.optionalKey(NonNegativeInt),
    recommendedVersion: Schema.optionalKey(Version),
  }),
])
export type ToWorker = typeof ToWorker.Type

export * as MachineWire from "./wire.js"
```
## packages/protocol/src/groups/machine.ts
```ts
import { Machine } from "@opencode/schema/machine"
import { Schema } from "effect"
import { HttpApiEndpoint, HttpApiSchema, OpenApi } from "effect/http-api"
import {
  ConflictError,
  ForbiddenError,
  InvalidRequestError,
  MachineNotFoundError,
  ServiceUnavailableError,
} from "../errors.js"

export const MACHINE_LINK_PATH = "/api/experimental/machine/link"

const EXPERIMENTAL = "Behind the machines flag. Experimental: may change without compatibility guarantees."

const annotations = (identifier: string, summary: string, description: string) =>
  OpenApi.annotations({
    identifier: `experimental.machine.${identifier}`,
    summary,
    description: `${description} ${EXPERIMENTAL}`,
    transform: (operation) => ({ ...operation, tags: ["experimental"] }),
  })

/**
 * Whether a request asks to become a WebSocket, the one request the machine link serves and the one the server lets in
 * without its password: a GET with `Upgrade: websocket` and `upgrade` among its `Connection` tokens.
 */
export function isWebSocketUpgrade(request: {
  readonly method: string
  readonly headers: Readonly<Record<string, string | undefined>>
}) {
  return (
    request.method === "GET" &&
    request.headers.upgrade?.toLowerCase() === "websocket" &&
    (request.headers.connection ?? "").split(",").some((token) => token.trim().toLowerCase() === "upgrade")
  )
}

/**
 * The same, for code that runs before the router has matched a route: the path is the request's own, up to its query,
 * compared as it was sent. A URL parser would resolve `..` and a leading `//host` to this path, and the router would not.
 */
export function isMachineLinkUpgrade(request: {
  readonly method: string
  readonly url: string
  readonly headers: Readonly<Record<string, string | undefined>>
}) {
  return request.url.split("?", 1)[0] === MACHINE_LINK_PATH && isWebSocketUpgrade(request)
}

/** Lives in the `server.experimental` group (see `groups/experimental.ts`). */
export const MachineLinkEndpoint = HttpApiEndpoint.get("machine.link", MACHINE_LINK_PATH, {
  success: Schema.Boolean,
}).annotateMerge(
  OpenApi.annotations({
    identifier: "experimental.machine.link",
    summary: "Connect a machine",
    description:
      "Upgrade to a WebSocket that carries a machine's link to this server: binary messages only, each at most 65,535 bytes. It takes no server password. The link's own handshake, which starts with the machine's first message, is the only way in: it admits a key this server has paired or a valid join string, and closes the socket on anything else without saying why. Behind the machines flag; without it the route does not exist. Experimental: may change without compatibility guarantees.",
    transform: (operation) => ({ ...operation, "x-websocket": true, tags: ["experimental"] }),
  }),
)

/** Lives in the `server.experimental` group (see `groups/experimental.ts`). */
export const MachineEndpoints = [
  MachineLinkEndpoint,
  HttpApiEndpoint.get("machine.list", "/api/experimental/machine", {
    success: Schema.Struct({ data: Schema.Array(Machine.Info) }),
    error: [ForbiddenError],
  }).annotateMerge(annotations("list", "List machines", "List known machines and the status of each.")),
  HttpApiEndpoint.post("machine.add", "/api/experimental/machine", {
    payload: Machine.AddPayload,
    success: Schema.Struct({ data: Machine.Invite }),
    error: [InvalidRequestError, ForbiddenError, MachineNotFoundError, ConflictError],
  }).annotateMerge(
    annotations(
      "add",
      "Add or invite a machine",
      "Add a machine by name if it does not exist, then create a single-use join string carrying the given reach addresses.",
    ),
  ),
  HttpApiEndpoint.delete("machine.remove", "/api/experimental/machine/:name", {
    params: { name: Schema.String },
    success: HttpApiSchema.NoContent,
    error: [ForbiddenError, MachineNotFoundError],
  }).annotateMerge(
    annotations("remove", "Remove a machine", "Forget a machine by name, closing any live link and revoking its key."),
  ),
  HttpApiEndpoint.post("machine.update", "/api/experimental/machine/:name/update", {
    params: { name: Schema.String },
    payload: Machine.UpdatePayload,
    success: Schema.Struct({ data: Machine.UpdateResult }),
    error: [InvalidRequestError, ForbiddenError, MachineNotFoundError, ConflictError, ServiceUnavailableError],
  }).annotateMerge(
    annotations(
      "update",
      "Update a machine's worker",
      "Ask an online machine's worker to update itself to a version, fetched and verified from its own update source, and return its first answer. `drain` (the default) waits for running commands and port forwards to finish; `force` stops them. The machine lists the new version once it reconnects. An invalid version is a 400 InvalidRequestError, a worker that refuses is a 409 ConflictError, and an offline machine or one that does not answer is a 503 ServiceUnavailableError.",
    ),
  ),
] as const
```
