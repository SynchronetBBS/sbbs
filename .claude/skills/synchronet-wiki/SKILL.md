---
name: synchronet-wiki
description: Use when writing, editing or reviewing a page on the Synchronet wiki (wiki.synchro.net, DokuWiki) — documenting a new feature, option or module for sysops, fixing a stale page, or drafting wiki text. Covers the house page layout (See Also, tags, version markers), the sysop-facing voice (SCFG menu paths, no C source names), verifying claims against the source before publishing, two-pass page review, and the DokuWiki syntax traps that silently break pages (smart dashes in CLI examples, whitespace-flanked markup, wrapped list items, `''…''` and `//` collisions, acronym tooltips). Trigger on "update the wiki", "document this on the wiki", "write a wiki page for X", "review the wiki page", or any DokuWiki markup work for wiki.synchro.net.
---

# Synchronet wiki (wiki.synchro.net)

The Synchronet wiki is a DokuWiki site and the reference sysops cite for
years. Its page syntax is documented at
https://www.dokuwiki.org/wiki:syntax; this skill covers the house
conventions and the traps.

## Editing

Edit pages through the wiki's web interface, logged in with your own wiki
account, and give every save a short edit summary saying what changed
("Keep Node File Open: keep it Yes on macOS over NFS"). A save through the
web interface records the page history and announces the change on the
`SYNC` sub-board and `#synchronet` IRC automatically.

When drafting for someone else (a user asked you to document something),
show them the draft, and the summary, before saving: a saved page is public
at once.

## Creating a new page: the house layout

New pages follow the wiki's own new-page template, which the editor
pre-fills when you create a page (a few namespaces have their own):

```
====== Page Title ======

(new in v3.22)            <- only for a feature that is not in the last release

...body...

===== See Also =====
  * [[:module:|Modules]]
  * [[server:web|Web Server]]
  * [[config:modopts.ini|Module Options]]

{{tag>email web_server javascript}}
```

- **One H1, then the body, then a `===== See Also =====` section, then the
  `{{tag>...}}` line as the very last thing on the page.** A page without the
  last two looks unfinished next to its neighbors.
- **See Also:** the first entry is the namespace's index (`[[:module:|Modules]]`,
  `[[:server:index|Servers]]`), then the related pages. Every target must
  exist: in the rendered HTML a link to a missing page has `class="wikilink2"`
  (an existing one `wikilink1`), so count `wikilink2` in the See Also block and
  expect zero.
- **Tags:** space-separated, lowercase, underscores for spaces
  (`web_server`, `mail_server`). Reuse the tags on neighboring pages instead
  of coining new ones. Common ones: `configuration jsutil javascript security email files ini chat
  spam fidonet messaging scfg mail_server web_server`.
- **Link a new page from the page a sysop would come from** (for a web
  application, the Web Server page), or nobody finds it.
- **Links:** a page is `[[ns:page]]` (no trailing colon); a namespace's start
  page is `[[:ns:]]`. Link existing pages rather than repeating what they
  say.

### Images and screenshots

- Upload images with the editor's media manager into the page's namespace,
  and embed them as `{{:<ns>:<file>.png?800|caption}}` (the number is the
  display width; phone screenshots read well at `?280`, two side by side on
  one line).
- Take screenshots from a scratch system with made-up users and mail, never
  from the live BBS: a screenshot publishes whatever names, addresses and
  subjects are on screen.

### Keep it to what a typical sysop needs

The page is for a sysop running one host. Leave out limits and mechanisms that
only matter in unusual setups or to someone reading the code: internal numeric
limits (a 16-bit user number), notes for several hosts sharing one data
directory, exact byte arithmetic behind a default, what another program (IMAP,
the terminal) does differently in a corner case. The sysop asked for exactly
this kind of detail to be removed after a first publish. When in doubt, ask
whether a sysop would act on the sentence; if not, cut it.

### Check how the source file ends before publishing

Look at the tail of the page source before saving it. A draft produced by a
tool call can end with stray text
that is not wiki markup (a draft once went live ending in `</content>` and
`</invoke>`). DokuWiki shows such text literally, and the markup audits below
do not catch it, because they only look for leaked wiki syntax. After
publishing, also read the last 150 characters of the rendered text.

## Voice and audience

Pages on wiki.synchro.net are **sysop-facing**. Do not reference Synchronet's
C/C++ source files, function names, struct fields, or internal macro names
(`WEB_OPT_*`, `BBS_OPT_*`, etc.). Describe what the sysop sees, types,
configures, or finds in a log — not how the code is organized.

| Use this                                              | Not this                                            |
|-------------------------------------------------------|-----------------------------------------------------|
| "every server's console output"                       | "the `lprintf` stream"                              |
| "added to the IP filter list"                         | "from `filter_ip()` in `findstr.c`"                 |
| "`HttpLogFile` in the `[Web]` section"                | "the `logfile_base` field in `web_startup_t`"       |
| "the `HTTP_LOGGING` flag in `[Web] Options`"          | "the `WEB_OPT_HTTP_LOGGING` flag"                   |
| "the `slog` utility / `sbbsctrl` / `jsexec`"          | (utility names ARE sysop-facing — fine)             |

Where a feature exposes a sysop-visible config knob, name the **knob** as
it appears in `sbbs.ini` / SCFG (`HttpLogFile`, `RateLimitFilterThreshold`,
`LogIdent`, `[UNIX] LogFacility`). Where it exposes a published command or
utility, name the **command** (`slog`, `node`, `sbbsctrl`, `jsexec`,
`chksmb`). Source-level detail belongs in commit messages, GitLab issues,
code comments, or the developer-audience repo skills (`logs`,
`control`, etc.) — not on the wiki.

### Prefer the SCFG menu path; spell it SCFG

Most sysops configure through SCFG, not by editing `sbbs.ini`. Whenever an
option exists in SCFG, give the **menu path and option label** as the menus
show them, and add the ini key in parentheses:

> //Automatic Filter Threshold// under `[[util:SCFG]]->Servers->Global Server
> Settings->Failed Login Attempts (`LoginAttemptFilterThreshold` in `sbbs.ini`)

Read the labels from the SCFG source (`src/sbbs3/scfg/scfgsrvr.c`,
`scfgsys.c`, ...) rather than from memory: "Security" is really "Security
Options", the new-user question menu is "New User Questions/Prompts", and
the shared sub-menus (Failed Login Attempts, Rate Limiting, Max Concurrent
Connections) hang off specific server menus. Spell the utility **SCFG**, in
caps, everywhere, and in sysop pages name an option by its SCFG label or ini
key, never by a C macro. `[[util:SCFG]]` renders as written, so no link title is
needed; never write `[[util:scfg]]`, which renders as lowercase "scfg".

## Verify claims against source before publishing

Wiki pages are the authoritative reference sysops cite for years. A wrong
config key name or default (e.g. claiming `HttpLogFormat` when the real
key is `CustomLogFormat`, or `/var/log/sbbs.log` as a default Linux path
when the actual default is `/var/log/syslog`) embeds in cached pages and
gets quoted back as gospel.

When documenting any Synchronet behavior, grep the running source before
writing it down — 5 seconds saves a wrong-claim cycle. Particularly worth
verifying:

- **Config key names** — the in-memory struct field often differs from
  the ini-file key (e.g. struct `logfile_base` ↔ ini `HttpLogFile`,
  struct `custom_log_fmt` ↔ ini `CustomLogFormat`). Find the canonical
  key by grepping for the literal quoted string in parser code:
  `grep '"HttpLogFile"' src/sbbs3/sbbs_ini.c`.
- **Defaults** — don't infer "the default is X" from one host's
  configured state. Check the third argument of `iniGet*(..., "Key",
  default, ...)` calls; check `*_INIT_OPTS` for default option flags.
- **File formats** — `.tab` is plain tab-separated text, not binary;
  `.dab` is binary. Run `file <path>` and `head` before asserting format
  properties.
- **Gating logic** — when claiming "feature X is on when Y is set",
  trace the actual conditional. Don't conflate "value exists" with
  "feature active" — e.g. `HttpLogFile` is the *filename*, but the
  separate `HTTP_LOGGING` flag in `[Web] Options` is what gates whether
  anything is written at all (and that flag is on by default).

## Reviewing an existing page: two passes

A request to "review the page for stale or incorrect info" needs two separate
passes. Fact-checking alone misses what a newcomer trips over: on
`install:nix`, a claim-by-claim check against source and URLs
passed while the sysop then found three presentation problems in a row: an
Errors section written as prose around each message, a single command shown
as a numbered step, and example prompts that mixed `$`, `#` and none.

1. **Facts.** Check every claim against the source, install scripts and live
   URLs, as described above.
2. **Read the rendered page as a new sysop following it top to bottom.**
   - **Commands:** one prompt convention across the page (`$` everywhere,
     with `sudo` where root is needed, and a note saying so); the prompt
     matches who should run the command (a page that says "don't run as
     root" must not show its run steps at a `#` prompt); a reader can tell
     commands from output from file contents. A bare `#` prompt is also a
     paste trap: the shell takes the line as a comment and runs nothing.
   - **Form fits content:** a numbered list only for a real sequence of
     steps; one command on its own `<code>`/indented line; parallel items
     (an error message and its fix, an option and its meaning) as a table.
   - **The advice agrees with the examples**, and the same thing is named
     the same way everywhere.
   - **Your own edits** get the same pass: a fix written to resolve one
     problem can introduce another (the Console Mode fix above put the run
     step at a root `#` prompt).

Report both passes' findings together before editing.

## Mark the version that new behavior applies to

Sysops running older releases read the same pages. A statement about behavior
that is new, and especially not yet released, must say which version it applies
to, or a v3.21 sysop will take it as describing their system. The wiki's usual
forms:

| Form | Use for |
|---|---|
| `(new in v3.22)` | a new option, file, flag, or feature (most common) |
| `In v3.22 and later, ...` / `(v3.22+)` | changed behavior; add what earlier versions did when that helps |
| `(as of v3.22a)` | a change that landed in a point release |

The version under development is `VERSION` in `src/sbbs3/sbbsdefs.h`. Before
publishing, check each behavioral claim against the **last release tag**, not
just master, and mark only what differs:

```
git tag -l 'sbbs3*' --sort=-creatordate | head -1        # e.g. sbbs321e
git grep -n '<string>' sbbs321e -- src/sbbs3/<file>      # the old behavior
```

Example: "The FTP and Web servers create QWK packets directly" was true only of
v3.22. In v3.21 the FTP server packed through a `pack<user>.<host>.now`
semaphore, so the page now says "In v3.22 and later, ...; in earlier versions,
the FTP server requested its packets through them." The `.bad`-packet retention
in the same edit dated from v3.21 and needed no marker.

## DokuWiki syntax gotchas

The reference syntax page is https://www.dokuwiki.org/wiki:syntax, but several quirks are easy to hit and worth knowing up front.

### Smart substitutions (quotes AND dashes) apply almost everywhere

DokuWiki rewrites straight ASCII characters into typographic forms in plain prose, inline `''…''` monospace, and heading text:

- `"` → `"` / `"` (curly double quotes)
- `'` → `'` / `'` (curly single quotes / apostrophes)
- `--` → `–` (en-dash, U+2013)
- `---` → `—` (em-dash, U+2014)
- `->` → `→`, and the rest of `conf/entities.conf`: `<-`, `<->`, `=>`, `<=`, `<=>` (arrows), `>>`/`<<` (`»`/`«`), `...` (`…`), `(c)`/`(tm)`/`(r)`; also `640x480` → `640×480`

The double-hyphen substitution is **silently fatal for CLI examples**: `journalctl --follow` renders as `journalctl –follow`, and a sysop who copy-pastes from the wiki ends up running a command with an en-dash that the shell doesn't recognise. Same applies to long-option flags in `make`, `sbbs`, `mosquitto_sub`, etc.

Substitutions do **not** happen inside these wrapper forms:

- `<code>…</code>` blocks/spans (raw)
- `<file>…</file>` blocks (raw)
- `%%…%%` no-format wrappers
- `<nowiki>…</nowiki>` blocks

For inline monospace that needs raw ASCII preserved, the pattern is `''%%…%%''` — inline monospace formatting *outside*, no-format wrapper *inside*. Examples:

- `''%%"FOO"%%''` → inline monospace `"FOO"` with straight quotes preserved.
- `''%%journalctl --follow -u <unit>%%''` → inline monospace with the literal double-hyphen.
- `''%%@QUESTION->@%%''` → the Synchronet @-code with its `->` format modifier intact; a bare `''@QUESTION->@''` renders as `@QUESTION→@`, which a sysop who copies it gets wrong.

To audit a rendered page for leaked substitutions, grep the HTML for the UTF-8 byte sequences:

- `\xe2\x80\x9c` / `\xe2\x80\x9d` — curly double quotes
- `\xe2\x80\x98` / `\xe2\x80\x99` — curly single quotes
- `\xe2\x80\x93` — en-dash (the one that bites CLI examples)
- `\xe2\x80\x94` — em-dash
- `\xe2\x86\x92` — right arrow (`->`, e.g. in @-code format modifiers like `@CODE->@`)

Don't lump them into a single character class — they share the first two bytes (`\xe2\x80`), so a too-broad match flags every em-dash too, including the ones that are *supposed* to be em-dashes in prose.

### Inline formatting can't start or end with whitespace (DokuWiki "Mort")

The wiki runs DokuWiki **"Mort"** (2026), which applies markdown-style *flanking* rules to `**bold**`, `//italic//`, `__underline__`, `''monospace''`, `<del>`, `<sub>` and `<sup>`: the opener must be followed by a non-whitespace character, and the closer must be preceded by one. Kaos accepted inner whitespace, so older pages and habits may still have it.

| Source | Renders under Mort as |
|---|---|
| `** NOTE: **`, `**Answer: **` | literal `**` (no bold) |
| `''To: ''`, `'' -f file''` | literal `''`, **and the stray `''` pairs with the next one downstream** |
| `'' ''` (monospace space) | same: not monospace, and it misaligns every later `''` on the page |
| `****` (empty) | four literal asterisks |

Put the whitespace **outside** the markup: `**NOTE:** `, `''To:'' `. For a monospace space or other whitespace-only content, use `''%% %%''`.

The misaligned `''` is the one that does damage. In a table, a single `'' ''` cell can turn every following row into raw `| … |` text until the next `''`. Two more Mort details:

- **The opener can't be followed by its own delimiter.** `'''''` (monospace around one `'`) no longer opens; write `''%%'%%''`. Same for `***x**`.
- **A span can cross lines but not a blank line.** You can't monospace a whole page or several paragraphs by wrapping it in `''…''`; the pair just renders as literal `''`.

### `''…''` inline monospace and runs of apostrophes

A run of single-quote characters confuses the parser. The intent of `''expected ')'''` is "open `''`, content `expected ')'`, close `''`" — but the parser instead reads it as `''` + `expected ')` + `''` + a stray `'`, and the stray reopens monospace, eating everything downstream until the next `''` pair.

Symptom: a single bullet "swallows" the rest of the section in the rendered HTML, with later headings or table rows showing up wrapped in `<code>`, or table markup leaking as raw `|` text. Fix: wrap the offending span in `''%%…%%''` (no-format inside monospace) or split the literal into pieces that don't collide.

### Emphasis is `//italic//`, not `*italic*`

DokuWiki italic is `//text//`; bold is `**text**`. Markdown's single-asterisk `*text*` is **not** emphasis — it renders as literal asterisks, silently. Because bold `**text**` is spelled the same in both, the italic slip is easy to miss when porting Markdown: the page just shows stray `*` characters. Audit: strip tags from the rendered HTML and grep for literal `*` — any that aren't intentional (`*.ans` globs, `*nix`) are unconverted italics.

### Inline markup stays active inside `''…''` monospace

`''…''` sets monospace but does **not** disable other inline markup inside it. In particular `//` still opens italics: `''//127.0.0.1/share''` emits an *unclosed* `<em>` that italicises everything downstream until the next `//` (a whole section away). Same risk for a stray `**`. Guard the content with a no-format wrapper: `''%%//127.0.0.1/share%%''`. Audit: compare `<em>` and `</em>` counts in the rendered HTML — a mismatch means an unclosed emphasis.

### Lists: `  *` bullets, `  -` numbered, one source line each

A list item is two spaces, then `*` (bullet) or `-` (numbered), then a space.
Markdown's `1.` is not a list.

#### List items must be single source lines

A DokuWiki list item is exactly one source line. If you "wrap" a long `  * …` item across several source lines (continuation lines indented under it), the continuation is reinterpreted as a preformatted `<pre>` block — which dumps that item's raw `**bold**` and `[[links]]` into a gray code box as literal text and can swallow the items that follow. Keep each bullet (and each `  - ` numbered item) on one line; the browser wraps long lines itself. Audit: grep the rendered text for literal `**` / `[[` leaks.

### `<code>…</code>` is inline OR block depending on context

DokuWiki promotes `<code>` to a block-level `<pre>` when it leads a line (e.g. starts a bullet, follows only whitespace, or is the only content on a line) and renders it inline only when surrounded by other text on the same line. So `  * <code>foo</code> — bar` renders as a `<pre>` block followed by a separate paragraph, breaking the bullet's flow. For inline-monospace use `''…''` (or `''%%…%%''` when special chars need protection); save `<code>` for genuinely-block examples.

### Tables

- Header cell: `^ Header ^` (caret instead of pipe).
- Literal `|` inside a table cell: `%%|%%`. Plain `\|` doesn't work in DokuWiki — backslash is line-break, not escape.
- Cell content can use full inline syntax (bold, italic, monospace), but a literal `|` always needs `%%…%%`.

### Headings reverse the usual "more `=` = bigger" intuition

The H1 is `====== Title ======` (six equals) and each level drops one. H2 = five, H3 = four, etc. The DokuWiki convention is "more equals = higher level", which is the opposite of Markdown's `#` count. Easy to get inverted when porting Markdown.

### Plugins: no `<note>`, yes `<code lang>`, and auto-acronyms

- **`<note>` / `<note tip>` is NOT installed** on this wiki — it renders as literal text (`<note tip>…</note>` shows verbatim). Use a bold lead-in (`**Note:**`, `**Tip:**`) instead.
- **`<code lang>` syntax highlighting IS available** (GeSHi): `<code ini>`, `<code bash>`, `<code apache>`, etc. render highlighted config/CLI blocks — good for `smb.conf`, `sbbs.ini`, shell examples.
- **An acronym plugin auto-tooltips known acronyms** (BBS, SMB, FTP, MQTT, TLS, …) with a dotted underline and a *fixed* definition from a global list. When that definition is wrong in context — e.g. `SMB` is defined wiki-wide as "Synchronet Message Base" but your page means Server Message Block — suppress that instance with `%%SMB%%`. Headings are exempt (no acronym substitution there), so only body/prose instances need guarding.

### Verifying the rendered page

DokuWiki caches rendered HTML. After an edit, fetch with `?purge=true` to force a re-render. For a clean content-only dump (no template chrome), use the export endpoint:

```
curl -sL "http://wiki.synchro.net/<ns>:<page>?purge=true" > /tmp/rendered.html
curl -sL "http://wiki.synchro.net/_export/xhtml/<ns>:<page>?purge=true" > /tmp/content.html
```

(`/tmp` here, or your own scratch directory.) Then grep / inspect the HTML to confirm the source rendered as intended. Fast structural audits:

- **Curly-quote / en-dash leaks** in CLI examples (byte-sequence grep, above).
- **Unclosed emphasis:** `<em>` count == `</em>`, `<strong>` == `</strong>`.
- **Unconverted markup leaked as literal text:** strip tags, then grep for `**`, `''`, `[[`, or stray `*` — any hit is markup that didn't parse (whitespace-flanked span, broken list item, single-`*` italic, `//`-in-monospace, etc.).
- **The end of the page:** the rendered text must end with the See Also links and the tags, not with stray text carried over from the draft file (see "Check how the source file ends before publishing").

**Purge the index/nav pages too.** A newly *created* page may not appear in a namespace's `{{indexmenu>}}` listing until that index page is re-rendered. After creating a page, also fetch `…/<ns>:index?purge=true` (or `<ns>:start`) and confirm the new page shows up.
