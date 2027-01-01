# The form helpers in Blood

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

`blood/bf.blood` is a port of `app/oc_form.c` (150 lines) over `bj.blood` in place of jansson: defaults, shown, check, reply and parse. It is not in the app yet, for the same reason as the session store: it works on a `bj.Doc`, which C cannot keep. `bj.blood` gained the JSON helpers it needed: `is_num`, `is_bool`, `is_null`, `num_of`, `real`, and `equal` (numbers by value, objects by key, as `json_equal`).

- `cd blood && blood test`: 49 tests pass, including the two for `bf`, which use the same form and the same expected error strings as `tests/unit/test_view.c`'s `forms()`. `blood check` is clean; `blood lint` warns only that the new exports are not wired in yet.
- `make BLOOD=1 blood-storetest` still passes: 26507 steps, 0 differ. The `bj.blood` additions did not disturb `bt.blood`.
- `parse` follows `strtod` closely: leading white space is skipped, then only ' ' after the number; overflow and underflow are refused, as `errno` and `isfinite` do in the C. `std.num.parse_f64` takes no white space and turns overflow into `inf` and underflow into `0`, so those checks live in `bf`. `%g` is matched by stripping the ".0" that `std.text.show` adds to whole numbers.

Not done: wiring `bf` into the app, and any run on AROS.
