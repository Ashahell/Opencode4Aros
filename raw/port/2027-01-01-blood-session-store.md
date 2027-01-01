# The session store in Blood

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

`blood/bt.blood` is a port of the whole of `ocore/src/oc_store.c`. `blood/bj.blood` holds its JSON: numbered nodes, edited in place, shared where jansson shares references. OpenCode (qwen4-35b-a3b) wrote the store in a run that reached its 3-hour limit; the JSON module, the comparison and the corrections below were made in review.

## Why there is no C glue

Blood lets C pass and receive flat records only, and does not let C keep a Blood object. The store hands out JSON that the app keeps, so it is for Blood code only and enters the app when the app logic is in Blood.

## Comparison with the C store

`storecases.py` writes scenarios: recorded fixtures, each event alone, changed and damaged events, random sessions with late and failed answers. `storerun.c` and `storerun.blood` run them and print the state, the change log and the requests after every step.

| Scenarios | Steps | Differ |
|---|---|---|
| seed 1 | 26507 | 0 |
| seed 2 | 71634 | 0 |
| seed 3 | 71270 | 0 |
| seed 1 on AROS, aros-x86_64 (QEMU) | 26507 | 0 |
| seed 1 on AROS, aros-x86_64-dell (QEMU) | 26507 | 0 |

On AROS the program ran with a stack of 262144 bytes, returned 0, and its 62750308 bytes of output were compared on Linux.

**The first comparison was too weak.** `storerun.c` emptied the list of requests before printing it, so requests were never compared, and the ported program left them out as well. Events also never held fields the fixtures lack. Reading the code against the C and the better comparison gave three faults in the port:

1. a synthetic message took `metadata` from the event instead of its data;
2. a queued message without an id counted as a repeat of one with an empty id;
3. a long address was cut too late, because an escaped byte counted as 1 instead of 3.

Undoing each fix fails a named test. The comparison with seed 1 notices only the first.

**Left out on purpose:** a session id over 95 bytes that is not ASCII. The C cuts it inside a character and jansson then refuses it; a Blood `str` is always valid text, so the port drops the broken character. This gave the 10 differing steps the run ended with.

## Speed on Linux (one run each, C at -O2)

| Input | Blood | C |
|---|---|---|
| seed 1 scenarios | 248 ms | 1057 ms |
| 20000 text deltas | 15 ms | 33 ms |
| 3000 messages, then 3000 tool and step events | 71 ms | 35 ms |

The port leaves out the C's shortcuts for speed (the cached message index, the part count, the live-tool mark), which probably explains the last row; it was not profiled. Times include reading the input and, for the first row, printing.

## Faults found in the C store

- `permission.asked` and a tool event without an id crashed it (strcmp with NULL). Fixed on `phase-2` (a5845b0) and here, with a test. Release 1.0.4 has the fault; a normal server always sends an id.
- An MCP resource answer without `resources` leaks one empty JSON array. Not fixed.

## Checks

46 Blood tests pass, 9 of them for the store. `make test` and `make BLOOD=1 test` pass with 105 PASS lines each. aros_lint: 0 ERR on both targets.

Not run: the Dell, speed and memory use on AROS, the store inside the app.
