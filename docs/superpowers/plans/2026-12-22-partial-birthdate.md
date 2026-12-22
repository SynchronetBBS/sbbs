# Partial Birth Dates (#326) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let the sysop collect only a birth year, or year and month, with
ages that round down and no birthday events for an unknown month/day.

**Architecture:** Partial dates live in the existing `CCYYMMDD` user field
with `00` for unknown parts. The C helpers in `userdat.c` learn precision
(parse, validate, age, format); a new `[newuser] birthdate_precision`
setting (SCFG) drives the input format/template; JS gets the setting, a
precision-aware `check_birthdate()` and a `format_birthdate()`; the prompts,
logon re-ask, sysop editor, web registration and display paths use them.

**Tech Stack:** C/C++ (GCC/Clang/MSVC, `-std=c++11`), SpiderMonkey 1.8.5 JS,
jsexec test suite (`exec/tests/`).

**Spec:** `docs/superpowers/specs/2026-12-22-partial-birthdate-design.md`

## Global Constraints

- Storage: year only `CCYY0000`, year and month `CCYYMM00`; no user-file
  format change, no migration of existing dates.
- Default precision is full date; existing systems behave as today.
- Age rounds down: year only = current year − birth year − 1; year and month
  = exact, except during the birth month the birthday counts as not reached.
- Precision is independent of the question's Yes/No/Optional state.
- `user.birthdate` getter returns the raw stored value; its setter stores
  what it is given (partial input stays partial) and never truncates to the
  setting.
- Never show or act on a made-up month/day, except legacy drop files that
  require `MM/DD/YY` (write `01` for an unknown part).
- Build and test only in a git worktree (the main tree's build outputs are
  the live install). Follow the `synchronet-build` skill's worktree recipe.
- C style: `src/uncrustify.cfg` by hand on touched lines; no identifiers in
  the reserved namespace; `userdat.c` is also linked into utilities.
- New JS bindings: properties tagged `32200`, methods `322`, with
  `JSDOCSTR` text.
- JS represents a precision as a string, never a number: `"full"`,
  `"month"` (year and month) or `"year"` (year only). No new `sbbsdefs.js`
  constants. The same strings are the `main.ini` values.
- Commit messages wrapped at 78, ending with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`; no commit
  without the sysop's OK; cosmetic/UI changes need the sysop's live test.

## Review Focus

1. A full stored date on a year-only system: age, birthday greeting and the
   logon re-ask must behave exactly as before (any-precision validity).
2. Optional question + year-only stored on a full-date system: logon must
   *not* re-ask; required question: it must.
3. Two-field input whose first number is ≤ 12 (`12/13`, `04/1987` on a
   YY/MM/DD system): the year/month split must follow the existing
   ambiguity rules, not the setting.
4. A partial date in the current year/month (e.g. `2026` today): valid, not
   "future", and age never negative (clamp at 0).
5. Prompt prefill: a stored full date when the setting is year only must
   prefill just the year (fits the `nnnn` template), and a year-only stored
   date when the setting is full must prefill nothing.

Each line has a test in the task that owns it (marked **RF1**..**RF5**).

---

## Shared definitions (used by every task)

`src/sbbs3/sbbsdefs.h`, next to the `UQ_*` flags:

```c
enum birthdate_precision {
	BIRTHDATE_FULL,         // CCYYMMDD
	BIRTHDATE_YEAR_MONTH,   // CCYYMM00
	BIRTHDATE_YEAR_ONLY,    // CCYY0000
};
```

A lower value is more precise; "meets precision P" means
`getbirthprecision() <= P`. The enum is C-only. Its string names, in enum
order, are `"full"`, `"month"`, `"year"`, kept in one table in `userdat.c`
exposed as `extern const char* birthdate_precision_names[]` (NULL-terminated,
usable as an ini `str_list_t`), with
`int birthdate_precision_from_name(const char*)` (→ `-1` if unknown).

### Task 1: Precision-aware birth date helpers (C) and their JS surface

**Files:**
- Modify: `src/sbbs3/sbbsdefs.h` (enum above)
- Modify: `src/sbbs3/userdat.h:99-111`, `src/sbbs3/userdat.c:1120-1400`
- Modify: `src/sbbs3/js_system.cpp` (`js_check_birthdate`, new
  `js_format_birthdate`, method table near line 2879)
- Test: `exec/tests/user/birthdate.js`

**Interfaces:**
- Produces (C, `userdat.h`):
  - `int getbirthprecision(scfg_t*, const char* birth)` → a
    `BIRTHDATE_*` value, or `-1` for empty/invalid.
  - `int getbirthmonth(...)`, `int getbirthday(...)` → `0` when unknown
    (no longer forced to 1).
  - `bool birthdate_is_valid(scfg_t*, const char*)` → true at any
    precision; still rejects year < 1900, month > 12, day > 31, a day with
    an unknown month, impossible days, and anything after today (for a
    partial date, compare only the known parts).
  - `bool birthdate_meets_precision(scfg_t*, const char* birth, int precision)`
    → valid and `getbirthprecision() <= precision`.
  - `char* format_birthdate_precision(scfg_t*, const char* birth, int precision, char* out, size_t)`
    → the parts `precision` asks for, 4-digit year, system date order and
    separator (`1987`, `04/1987` MMDDYY/DDMMYY, `1987/04` YYMMDD); `""` when
    `birth` lacks a part that `precision` needs.
  - `format_birthdate()` = `format_birthdate_precision()` at the date's own
    precision. `parse_birthdate()` writes `00` for unknown parts.
  - `getage()` per the round-down rule; never below 0.
- Produces (JS):
  - `system.check_birthdate(str [, precision])` → with no `precision`,
    unchanged meaning (now accepts partial dates); with a precision string
    (`"full"`, `"month"`, `"year"`), `birthdate_meets_precision()`. An
    unknown precision string throws a JS error.
  - `system.format_birthdate(str [, precision])` → as the C function, same
    precision strings; `precision` defaults to the date's own.
  - `user.birthmonth` / `user.birthday` return 0 when unknown (via the C
    getters, no `js_user.cpp` change needed).

Parsing rules (`parse_birthdate_field()` / `split_birthdate()`):
- one number (`CCYY`, `YY`, or `CCYYMMDD` with zeros) → from the digits:
  ≤ 4 digits = year only; 8 digits = year, month, day as stored (`00` stays
  `0`).
- two fields → year and month, split by the existing rules; month `0` or
  missing = year only.
- three fields → full date, clamped as today (`12/32/1969` → `19691231`,
  `00/00/00` → `20000101`).

- [ ] **Step 1: Rewrite the expectations in `exec/tests/user/birthdate.js`**

Change these entries (all others unchanged):

```js
	"50 ":		"19500000",
	"60.1":		"19600100",
	"69e1":		"19690100",
	"70":		"19700000",
	"1970":		"19700000",
	"1970/01":	"19700100",
	"01/1970":	"19700100",
	"1970/1":	"19700100",
	"1/1970":	"19700100",
	"1":		"20010000",
	"10":		"20100000",
	"12/13":	"20131200",	// RF3
	"13/12":	"20131200",
	"19":		"20190000",
	"19870000":	"19870000",
	"19870400":	"19870400",
```

Then append checks (one `throw` per failure, same style as the file):

```js
var now = new Date(), y = now.getFullYear(), m = now.getMonth() + 1;
function age(b) { var u = new User; u.birthdate = b; return u.age; }
function md(b) { var u = new User; u.birthdate = b; return [u.birthmonth, u.birthday]; }
// round-down ages
expect(age("19870000"), y - 1987 - 1);
expect(age(format("%04u%02u00", y - 30, m)), 29);             // in birth month
expect(age(format("%04u%02u00", y - 30, m == 1 ? 12 : m - 1)), m == 1 ? 29 : 30); // month passed
expect(age(String(y) + "0000"), 0);                            // RF4: never negative
// unknown parts are 0
expect(md("19870000"), [0, 0]); expect(md("19870400"), [4, 0]);
// validity: any precision, but not future, not day-without-month
expect(system.check_birthdate("19870000"), true);
expect(system.check_birthdate(String(y) + "0000"), true);     // RF4
expect(system.check_birthdate(String(y + 1) + "0000"), false);
expect(system.check_birthdate("19870015"), false);
// precision
expect(system.check_birthdate("19870412", "year"), true);  // RF1
expect(system.check_birthdate("19870000", "full"), false);
expect(system.check_birthdate("19870400", "month"), true);
// formatting (depends on system date order: compare against system.birthdate_format order)
expect(system.format_birthdate("19870000"), "1987");
expect(system.format_birthdate("19870412", "year"), "1987"); // RF5
expect(system.format_birthdate("19870000", "full"), "");          // RF5
```

`expect(got, want)` is a small helper comparing `JSON.stringify` and
throwing with both values. For `"19870400"` formatting, assert
`"04/1987"` when `system.date_format` is not YY/MM/DD (or the separator from
`system.date_separator`), else `"1987/04"`.

- [ ] **Step 2: Run it against the unmodified worktree build; it fails**

Run: `$WT/src/sbbs3/gcc.linux.x64.exe.debug/jsexec -c /sbbs/ctrl -C $WT/exec/tests/test.js user`
Expected: FAIL on `birthdate='50 ' produced '19500101'`.

- [ ] **Step 3: Implement the C helpers and JS bindings listed in Interfaces**

`getbirthmmddyy()`/`getbirthddmmyy()`/`getbirthyymmdd()` (legacy drop
files and `getbirthdstr()`'s old path) write `01` for an unknown month/day.
`getbirthdstr()` becomes the known parts with a 2-digit year in system order
(`87`, `04/87`, `87/04`). `birthdate_format()`/`birthdate_template()` are
untouched here (Task 2).

- [ ] **Step 4: Rebuild in the worktree and rerun**

Run: same as Step 2, plus the whole suite once:
`$WT/src/sbbs3/gcc.linux.x64.exe.debug/jsexec -c /sbbs/ctrl -C $WT/exec/tests/test.js`
Expected: PASS (report any unrelated failures by name).

- [ ] **Step 5: Confirm `logon.cpp:201` needs no change**

A month or day of 0 never equals today's, so no greeting/`EVENT_BIRTHDAY`
for partial dates. No code change; note it in the commit message.

- [ ] **Step 6: Commit** (`sbbsdefs.h userdat.[ch] js_system.cpp birthdate.js`)

### Task 2: The precision setting (config, SCFG, input format)

**Files:**
- Modify: `src/sbbs3/scfgdefs.h:655` (`uint8_t birthdate_precision;` after
  `uq_optional`)
- Modify: `src/sbbs3/scfglib1.c:445`, `src/sbbs3/scfgsave.c:368`
- Modify: `src/sbbs3/scfg/scfgsys.c` (New User Questions menu, ~3262-3380)
- Modify: `src/sbbs3/userdat.c` (`birthdate_format()`, `birthdate_template()`)
- Modify: `src/sbbs3/js_system.cpp` (`system.birthdate_precision`)
- Test: `exec/tests/system/birthdate_precision.js` (create)

**Interfaces:**
- Consumes: `enum birthdate_precision` (Task 1).
- Produces: `cfg->birthdate_precision` (enum value); ini key
  `birthdate_precision` in `[newuser]` of `main.ini`, read with
  `iniGetEnum()` and written with `iniSetEnum()` over
  `birthdate_precision_names` (`full`/`month`/`year`, default `full`;
  an unrecognized value reads as `full`); `system.birthdate_precision`
  (RO string, `32200`);
  `birthdate_format()`/`birthdate_template()` per precision:

| precision | MMDDYY | DDMMYY | YYMMDD | template (sep `/`) |
|---|---|---|---|---|
| FULL | `MM/DD/YYYY` | `DD/MM/YYYY` | `YYYY/MM/DD` | as today |
| YEAR_MONTH | `MM/YYYY` | `MM/YYYY` | `YYYY/MM` | `nn/nnnn` / `nnnn/nn` |
| YEAR_ONLY | `YYYY` | `YYYY` | `YYYY` | `nnnn` |

- [ ] **Step 1: Write `exec/tests/system/birthdate_precision.js`**

Asserts, for whatever `system.birthdate_precision` the ctrl dir has, that
`system.birthdate_format` and `system.birthdate_template` match the table
row (derive the date order from `system.date_format`/`system.date_separator`
the same way `system.birthdate_format` did before), and that
`system.birthdate_template.length == system.birthdate_format.length`.

- [ ] **Step 2: Run it; it fails** (`system.birthdate_precision` undefined)

Run: `$WT/.../jsexec -c /sbbs/ctrl -C $WT/exec/tests/test.js system`

- [ ] **Step 3: Implement the field, ini read/write, JS property, format/template**

- [ ] **Step 4: Add the SCFG option**

Label `Birth Date Precision`, placed right after `Birth Date`, showing
`Full Date`, `Year and Month` or `Year Only`; selecting it opens a 3-item
list. Renumber the following `case` labels. Help text per
`src/sbbs3/scfg/CLAUDE.md` (72-column limit, run its check): say what the
setting collects, that it applies wherever users enter a birth date, that
ages round down when the date is incomplete, that existing users' dates are
kept, and that raising it asks users with a less precise date at their next
logon only when the question is required.

- [ ] **Step 5: Run the test three times**

Copy `/sbbs/ctrl` to `$S/ctrlN` (per the testing skill, check for symlinks)
and set `[newuser] birthdate_precision = month` and `= year` in two
copies; run `jsexec -c $S/ctrlN -C $WT/exec/tests/test.js system` for
full/month/year.
Expected: PASS ×3. Verify SCFG with `SBBSCTRL=$S/ctrl2 $WT/.../scfg -id`
(piped menu numbers) shows `Year Only` and saves the key.

- [ ] **Step 6: Commit**

### Task 3: Display and drop files

**Files:**
- Modify: `src/sbbs3/atcodes.cpp:1686-1705`
- Modify: `src/sbbs3/useredit.cpp:91-92,188-196`
- Modify: `src/sbbs3/xtrn_sec.cpp:1494-1496` (no change expected; verify)
- Modify: `exec/newuser.js` (notification details),
  `exec/load/user_info_to_sysop.js:43`

**Interfaces:**
- Consumes: `format_birthdate_precision()`, `getbirthdstr()`,
  `birthdate_template()`, `birthdate_meets_precision()` (Tasks 1-2);
  `system.format_birthdate()`.

- [ ] **Step 1: atcodes** — `@BDATE@`/`@BIRTH@` already route through the
  updated helpers. `@BDATE:fmt@`/`@BIRTH:fmt@`: when the stored date is not
  full, return `format_birthdate()` instead of calling `strftime()`.
- [ ] **Step 2: useredit.cpp** — display line uses `format_birthdate()`
  (shows known parts). The edit prompt prefills
  `format_birthdate_precision(cfg, user.birth, cfg.birthdate_precision)`
  and accepts input whose length equals `strlen(birthdate_template())`
  instead of the hard-coded `10`; store with `parse_birthdate()`.
- [ ] **Step 3: xtrn_sec.cpp** — confirm `doordrop_put_date()` already omits
  `USER_BIRTHDATE` when month/day is 0 (it returns for values < 1; the key is
  optional per `docs/doordrop_ini.md`), and the legacy formats get `01`
  through `getbirthmmddyy()` (Task 1). No edit unless that is not so.
- [ ] **Step 4: JS notifications** — `newuser.js` and
  `user_info_to_sysop.js` show
  `typeof system.format_birthdate == "function" ? system.format_birthdate(u.birthdate) : u.birthdate`.
- [ ] **Step 5: Build in the worktree; run the full suite** (PASS)
- [ ] **Step 6: Commit**

### Task 4: Prompts, logon re-ask and web registration

**Files:**
- Modify: `exec/load/user_info_prompts.js:692-720` (`get_birthdate`)
- Modify: `exec/logon.js:184-188`
- Modify: `webv4/root/api/register.ssjs:164-167`,
  `webv4/pages/000-register.xjs:161-166`
- Test: `exec/tests/user_info_prompts/required_prompts.js` (extend),
  `exec/tests/user_info_prompts/birthdate_precision.js` (create)

**Interfaces:**
- Consumes: `system.birthdate_precision`, `system.check_birthdate(str, precision)`,
  `system.format_birthdate(str, precision)`, `system.birthdate_template`,
  `system.birthdate_format`.

Behavior:
- `get_birthdate`: prefill `system.format_birthdate(user.birthdate, system.birthdate_precision)`
  when `user.birthdate` is set (RF5); accept when
  `system.check_birthdate(input, system.birthdate_precision)`. The
  incomplete-input message and template-length check stay, now matching the
  configured template. When `system.birthdate_precision` is undefined (older
  binary), behave as today.
- `logon.js` re-ask when UQ_BIRTH is asked and either:
  required and `!system.check_birthdate(user.birthdate, system.birthdate_precision)`
  (missing or less precise), or optional and a stored date fails
  `system.check_birthdate(user.birthdate)` (invalid at any precision). RF2.
- webv4: placeholder `system.birthdate_format`, max length
  `system.birthdate_template.length`, accept when
  `system.check_birthdate(birth, system.birthdate_precision)`; drop the
  `\d\d/\d\d/\d\d` regex.

- [ ] **Step 1: Write the tests** in `birthdate_precision.js`, reusing
  `required_prompts.js`'s `run()` harness with a mock `system` whose
  `birthdate_precision`, `birthdate_template`, `birthdate_format`,
  `check_birthdate(s, p)` and `format_birthdate(s, p)` are supplied per case:
  - year-only setting, typed `"1987"` → stored `"1987"` (setter parses it);
  - year-only, stored `"19870412"` → prefill passed to `gettemplate` is
    `"1987"` (RF5);
  - full setting, stored `"19870000"` → prefill `""` (RF5);
  - year-only, optional, typed `""` → stored `""`, no cancel question.
  For `logon.js`, extract the re-ask condition into a function
  `birthdate_needs_prompt(user, optional)` in `user_info_prompts.js` and test
  it: required + `19870000` on full → true; optional + `19870000` on full →
  false (RF2); required + `19870412` on year-only → false (RF1); optional +
  `""` → false.
- [ ] **Step 2: Run; they fail** (`jsexec ... test.js user_info_prompts`)
- [ ] **Step 3: Implement** `get_birthdate`, `birthdate_needs_prompt`, the
  `logon.js` call, and the webv4 changes.
- [ ] **Step 4: Run the `user_info_prompts` and full suites** (PASS)
- [ ] **Step 5: Live check on a scratch terminal server** (testing skill,
  SBBSCTRL on a ctrl copy with `birthdate_precision = year`): new-user signup shows
  `Enter your birthday (YYYY):` with a 4-digit template, blank accepted
  when optional; `@AGE@`/`@BIRTH@` in the user settings screen show the
  rounded age and `1987`. Report the transcript; the sysop does the final
  live test before commit.
- [ ] **Step 6: Commit**

### Task 5: Release notes

**Files:** Modify `docs/v322_new.md`

- [ ] **Step 1:** Add one bullet under the new-user / user section, matching
  the file's style: new-user birth date can collect only the year, or year
  and month (SCFG > System > New User Questions/Prompts > Birth Date
  Precision); ages round down for incomplete dates. Wiki updates
  (`config:` new user questions page, `custom:atcodes` `BDATE`/`BIRTH`/`AGE`,
  JS `system` object) are listed for after push.
- [ ] **Step 2: Commit**
