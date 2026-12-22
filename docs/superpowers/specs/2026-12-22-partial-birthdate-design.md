# Partial birth dates (#326) — design

## Intent

Since the new-user birth date question became optional, every new user on
Vertrauen has skipped it, so the sysop learns nothing about their age. #326
asks to let a sysop collect less: only the birth year, or the year and
month. Users give up less personal information, and the sysop still gets an
approximate age. A birth date without a known month and day never triggers
birthday events.

## Decisions (made with the sysop)

- **The sysop chooses the precision in SCFG**, not each caller. One setting
  applies to every prompt that asks for a birth date: full date (today's
  behavior, the default), year and month, or year only.
- **Storage: the existing 8-digit `CCYYMMDD` field, with zeros for the
  unknown parts.** Year only is `19870000`; year and month is `19870400`. No
  user-file format change, no migration. Older Synchronet versions and
  third-party tools see an invalid date and show no age, the same as for a
  user who skipped the question.
- **Ages round down when the date is incomplete**, so an `AGE` requirement
  is never satisfied early:
  - year only: current year − birth year − 1 (up to a year low, never high);
  - year and month: exact, except that during the birth month the birthday
    is treated as not yet reached.
- **Existing full dates are kept.** Lowering the setting does not rewrite
  anyone's record. A user's stored date is reduced only when they re-enter it
  at a prompt that follows the new setting.
- **Raising the setting re-asks at logon, like other required fields.** When
  the birth date question is required (not optional) and a user's stored date
  is less precise than the setting (e.g. year only on a full-date system),
  `exec/logon.js` asks for the birth date again, the same way it already asks
  for a missing or invalid required field. When the question is optional, a
  less precise stored date is left alone (it is not invalid, only coarser),
  matching how an optional field left blank is not re-asked.

## Approaches considered

1. **Zeros for unknown parts in the existing field** (chosen): no format
   change; readers that don't know about it degrade to "no age".
2. **A separate precision field in the user record** with a placeholder full
   date: needs a new user-file column, and any reader unaware of it treats
   the placeholder (e.g. January 1) as a real birthday, firing birthday
   events and listings on it.
3. **A placeholder full date with no marker**: invents a birthday. Rejected.

## Goals

- A per-system setting with three values: full date, year and month, year
  only. It is independent of the question's existing Yes/No/Optional state:
  any precision can be required or optional (e.g. "year only, optional"
  accepts a year or a blank answer).
- Every stock place that **asks** for a birth date follows the setting: the
  terminal new-user and user-settings prompts (`exec/load/user_info_prompts.js`),
  the sysop user editor in the terminal server (`useredit.cpp`), and the
  stock web registration pages that collect a birth date (webv4
  `000-register.xjs` / `api/register.ssjs`).
- Every stock place that **reads** a birth date handles a partial one
  correctly:
  - age (`getage()`, `@AGE@`, `user.age`, the `AGE` ARS keyword, drop files'
    age fields);
  - month and day (`getbirthmonth()`/`getbirthday()`, `user.birthmonth`/
    `user.birthday`) return 0 when unknown, never a made-up 1;
  - the logon birthday greeting and `EVENT_BIRTHDAY` (`logon.cpp`) fire only
    for a known month and day; `birthdays.js` / `birthdaylist.js` match only
    known values (a year-and-month user appears in a month listing but not a
    day listing);
  - display (`@BDATE@`, `@BIRTH@`, `@BDATE:fmt@`/`@BIRTH:fmt@`, the user
    editor, the new-user notification) shows only the known parts, in the system's date
    order: e.g. `1987`, `04/1987` (MM/DD or DD/MM systems), `1987/04`
    (YY/MM/DD systems).
- **Two separate checks:**
  - *Reading a stored date* (age, the logon birthday check, `getage()`):
    a date at any precision (year only, year and month, full) is valid;
    future dates and impossible values are still rejected.
  - *Checking against the setting* (the prompts, and the logon re-ask above):
    a date is acceptable when it is at least as precise as the configured
    setting. `system.check_birthdate()` keeps its current meaning for
    existing callers; the builder adds whatever is needed (a parameter or a
    second function) for the precision comparison.
- **Parsing follows what was typed, independent of the setting.** An 8-digit
  value with zero month/day is partial; a bare year (`CCYY` or 2-digit `YY`)
  parses as year only; two fields (`MM/CCYY`, `CCYY/MM`, and the two-field
  forms already accepted) parse as year and month. Today these parse to
  January 1 or the 1st of the month, so `exec/tests/user/birthdate.js`
  expectations for them change.
- **The JS `user.birthdate` setter stores what it is given** and does not
  cut it down to the setting. The prompts and the webv4 registration apply
  the setting themselves.
- **`user.birthdate` keeps returning the raw stored value** (e.g.
  `19870400`); `logon.js`, `update.js` and the tests depend on that. Display
  of only the known parts goes through `format_birthdate()`/`getbirthdstr()`,
  `@BIRTH@`/`@BDATE@`, and the user editor. The new-user notification
  (`exec/newuser.js`) and `exec/load/user_info_to_sysop.js` switch to the
  formatted form.

## Non-goals

- Converting or truncating existing users' full dates.
- Per-user choice of precision.
- Changing the user file format or adding a user-file field.
- Changing whether the question is asked or optional (the existing
  New User Questions entry and its optional state stay as they are).

## Anti-goals

- Any code path that turns an unknown month or day into a real-looking one
  that then counts as a birthday (birthday greeting, events, listings).
- An age that is higher than the user's true age.

## Constraints

- C/C++ must build with GCC, Clang and MSVC; `userdat.c` is also compiled
  into utilities.
- JS runs on SpiderMonkey 1.8.5.
- The setting is new configuration: it must be shown and editable in SCFG
  (with help text following `src/sbbs3/scfg/CLAUDE.md`), saved in
  `ctrl/main.ini` with the other new-user question settings (`[newuser]`
  section, next to `questions`/`questions_optional`), and default to full
  date so existing systems are unchanged.
- `system.birthdate_format` and `system.birthdate_template` already drive
  the JS prompt and the `@BDATEFMT@` text; they should reflect the setting so
  the prompt text (`EnterYourBirthday`, "Enter your birthday (MM/DD/YYYY)")
  adapts without new strings. Any new or changed user-visible string goes
  through `ctrl/text.dat` / `gettext()` per the `text` skill.
- Release notes entry in `docs/v322_new.md`; the wiki pages for the
  new-user questions and the affected at-codes need updating after push.

## Left to the builder

- The name of the setting and its ini key (follow the existing style in
  `[newuser]`; e.g. `birthdate_precision`) and the SCFG option label.
- Exact helper API shape in `userdat.c` (e.g. a precision accessor, or
  0-returning month/day getters), as long as the read-side behavior above
  holds.
- **(Builder's call, flagged for the sysop)** Legacy drop files whose
  formats require a full `MM/DD/YY` (DOOR.SYS, PCBOARD.SYS, etc.): write
  `01` for an unknown month or day, since some doors reject `00`. This is the
  one place a placeholder appears, and only in a file the door reads.
- `@BDATE:fmt@`/`@BIRTH:fmt@` (strftime formats) for a partial date: how
  to render a format that asks for an unknown month or day, as long as it
  never shows a made-up one (e.g. output only the year-based conversions, or
  nothing).
- Unit tests: `exec/tests/` JS tests for the JS-visible behavior (age,
  birthmonth/birthday, format, validation at each precision) and whatever
  C-level checks fit.
