# JS Docs: Markdown Descriptions, Signatures, Markdown Output Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Description and usage strings in the `js_*.cpp` spec tables become Markdown and a parsed plain-text signature, and the JSON renders to both the HTML page and one `docs/jsobjs.md`.

**Architecture:** A small Markdown-subset renderer (`exec/load/jsdocs_markdown.js`) is shared by the HTML generator and the new Markdown generator. A one-off script converts the C++ string literals; `jsdocdump` parses each `args` string into structured signatures and writes JSON format 2.

**Tech Stack:** C++ (`src/sbbs3/jsdocdump.cpp`, `js_*.cpp`), SpiderMonkey 1.8.5 JS run by `jsexec` (ES5 only), Python for the one-off conversion.

**Spec:** `docs/superpowers/specs/2026-12-12-jsdocs-markdown-args-design.md`

## Global Constraints

- Plain `libsbbs.so` stays 10,686,456 bytes, 0 warnings, 0 docs symbols in all libraries (`nm -D ... | grep -c 'jsdoc\|_docs_register'`).
- JS: ES5 only (no `let`, `const`, arrows, template literals). Library files go in `exec/load/`, tests in `exec/tests/jsdocs/`, generated output in `docs/`.
- Never build `BUILD_JSDOCS` in the main tree: use the worktree `/tmp/claude-1000/s/654329682425/scratchpad/wt-objs` (copy changed `src/sbbs3` files there; `make RELEASE=1 BUILD_JSDOCS=1 -j10 gcc.linux.x64.exe.release-jsdocs/jsdocdump gcc.linux.x64.exe.release-jsdocs/jsexec`, run twice for the link race).
- JSON `format` 2; `markup` `"markdown"`. Constants have no values; groups as today.
- C string literals in `js_*.cpp` may contain CP437 bytes: the conversion reads and writes them as latin-1 and never goes through an editor tool.
- Commit messages: <= 78 columns (verify with `awk 'length > 78'`), trailer `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`, no unpushed SHAs, no "honest", no em-dashes. Ask before each commit. Never push.
- Docs regeneration (after sources are committed): worktree `git checkout -q -f --detach master`, rebuild, `jsdocdump -i 1 -o ~/sbbs/docs/jsobjs.json`, `sed -i 's/^ "git_branch": "HEAD",/ "git_branch": "master",/'`, `jsexec -n exec/jsobjs_html.js <json> <html>` (and `exec/jsobjs_md.js` once it exists), `git commit --amend --no-edit -- <generated files>`.
- Suites (run from `~/sbbs` with `/sbbs/exec/jsexec -n exec/tests/jsdocs/<test>.js ...`, strip ANSI): `jsdocdump_test.js <jsdocdump>`, `jsobjs_drift_test.js <jsdocdump>`, `jsobjs_html_test.js [<jsdocdump> <nix page>]`, `registry_diff_test.js`, `$T/jsdocreg_test`, plus the new tests below.

## Review Focus

- A description containing literal `*`, `_`, `` ` ``, `|`, `\`, `<`, `>` or `&` as prose (not markup) renders as the same visible text; the converter escapes it and the renderer honors the escape.
- A table cell containing `|`; a list item containing inline code; an empty or NULL description; a description that is only a list.
- Hard break versus paragraph break: a single old `<br>` must not become a paragraph (the page's vertical spacing is part of the byte comparison).
- `args` forms: empty usage, a lone `[...]`, nested brackets, defaults with spaces or `|`, `...` rest, two overloads, a type union, `a/b` names.
- A usage that fails to parse names the object and method and stops `jsdocdump` (exit non-zero) rather than emitting partial JSON.
- Non-ASCII/CP437 bytes in a converted literal survive unchanged.

## File Structure

- Create `exec/load/jsdocs_markdown.js`: `md_to_html(src)` (block + inline), shared.
- Create `exec/tests/jsdocs/jsdocs_markdown_test.js`: renderer tests.
- Create `src/sbbs3/jsdocsig.{h,cpp}`: signature parser (BUILD_JSDOCS tools only), tested in `jsdocreg_test.cpp`.
- Modify `src/sbbs3/jsdocdump.cpp`: `signatures`, `format: 2`, `markup: "markdown"`, parse errors.
- Modify `exec/jsobjs_html.js` and its test: Markdown rendering; render args from `signatures`.
- Create `exec/jsobjs_md.js`, `exec/tests/jsdocs/jsobjs_md_test.js`, generated `docs/jsobjs.md`; extend `jsobjs_drift_test.js`.
- Modify `src/sbbs3/js_*.cpp` (strings only), scratch conversion scripts (not committed).

### Task 1: Markdown renderer

**Files:** Create `exec/load/jsdocs_markdown.js`, `exec/tests/jsdocs/jsdocs_markdown_test.js`.

**Interfaces:**
- Produces: `md_to_html(src: string): string`. Output tags: paragraphs joined with `\n` as `<p>`..`</p>` only when there is more than one block, else bare inline text; `` `x` `` -> `<tt>x</tt>`, `*x*` -> `<i>x</i>`, `**x**` -> `<b>x</b>`, `[t](#a)` -> `<a href="#a">t</a>`, trailing `\` + newline -> `<br>`, `- ` list -> `<ul><li>..</li></ul>`, pipe table -> `<table>` with `<tr><td>` rows (header row as `<th>` when followed by a `---` separator). `<`, `>`, `&` in text are escaped; `\x` escapes any punctuation; `_` never starts emphasis; NULL/empty returns `""`.

- [ ] **Step 1: Write the failing test** `jsdocs_markdown_test.js` with named checks for each construct above, each escape (`\*`, `\|`, `\\`), `a_b_c` unchanged, `x < y & z` escaped, an empty string, a code span containing `*` and `<`, a list followed by a paragraph, a table with a `|` escaped in a cell, and an unclosed `*` left literal.
- [ ] **Step 2: Run it; expect FAIL** (library missing).
- [ ] **Step 3: Implement `md_to_html`** in `exec/load/jsdocs_markdown.js`: line-based block pass (blank line splits blocks; `- ` runs are lists; a `|` row followed by a `---|---` row starts a table), then an inline pass that scans left to right (code spans first so their content is not interpreted).
- [ ] **Step 4: Run; expect PASS.**
- [ ] **Step 5: Commit** after approval: "jsdocs: a small Markdown renderer for the docs".

### Task 2: Convert the descriptions to Markdown

**Files:** Modify `exec/jsobjs_html.js`, `exec/tests/jsdocs/jsobjs_html_test.js`, `src/sbbs3/jsdocdump.cpp`, `src/sbbs3/js_*.cpp`, `docs/jsobjs.{json,html}`; scratch `html2md.py`.

**Interfaces:**
- Consumes: `md_to_html` (Task 1).
- Produces: JSON `markup: "markdown"`, `format: 2`; `ctor` is an example paragraph plus an optional blank line and `- ` parameter list; all description-bearing fields (property, method, object, constant-group descriptions) are Markdown.

- [ ] **Step 1: Keep the baseline:** copy the current `docs/jsobjs.json` and `docs/jsobjs.html` to the scratchpad (`base.json`, `base.html`).
- [ ] **Step 2: Write the failing tests:** `jsdocdump_test.js` expects `format === 2` and `markup === "markdown"` and no `<tt>`/`<i>`/`<br>`/`<td>` in any description, ctor or group description; `jsobjs_html_test.js` fixtures use Markdown (code span, emphasis, hard break, list, link, table) and expect the rendered tags; the ctor fixture is an example plus a `- ` list and expects `<ul class="params">`.
- [ ] **Step 3: Run; expect FAIL.**
- [ ] **Step 4: Write `html2md.py`** (scratch): reads each `js_*.cpp` as latin-1, finds every `JSDOCSTR(...)` string-literal run (adjacent literals concatenated, C escapes honored), converts `<tt>`/`<i>`/`<b>`/`<br>`/`<li>`/`<td>`/`<a href=#x>`/entities per the spec's mapping, escapes prose punctuation, re-emits the literal with the original line breaks where possible, and writes a report of: strings with a `<small>` marker, malformed tags, tables, links, and anything it could not map (these are fixed by hand). Skip `args` strings (Task 4). Run it over all files.
- [ ] **Step 5: Implement the generator side:** `exec/jsobjs_html.js` loads `jsdocs_markdown.js` and passes every description, ctor and group description through `md_to_html`; delete the `<br>where` construction parsing and the `strip_ro`-on-HTML logic that the conversion makes redundant; `jsdocdump.cpp` writes `format: 2` and `markup: "markdown"`.
- [ ] **Step 6: Round-trip check** (scratch `roundtrip.js`): dump the new JSON; for every description compare `md_to_html(new)` with the baseline HTML description after normalizing whitespace, entities and `<tt>`/`<code>` spelling; list differences. Resolve each by fixing the Markdown or recording an intended difference. Then regenerate the page and `diff` it against `base.html`; every remaining difference is itemized for the commit message.
- [ ] **Step 7: Run all suites and the plain-build check; expect PASS** (drift after regeneration).
- [ ] **Step 8: Commit** after approval: "jsdocs: descriptions are Markdown" with the itemized page differences; then regenerate the docs and amend them in.

### Task 3: Signature parser

**Files:** Create `src/sbbs3/jsdocsig.h`, `src/sbbs3/jsdocsig.cpp`; modify `src/sbbs3/jsdocreg_test.cpp`, `src/sbbs3/GNUmakefile`, `src/sbbs3/jsdocdump.cpp`, `exec/tests/jsdocs/jsdocdump_test.js`.

**Interfaces:**
- Produces: `bool jsdocsig_parse(const char* usage, std::string& err, jsdocsig_usage_t& out)` where `out.forms` is a vector of forms, each a vector of `{name, type, optional, deflt, placeholder, rest}` (all strings but the flags), and `std::string jsdocsig_text(const jsdocsig_usage_t&)` re-serializing in normalized comma style (`[,x]` style: a comma before an optional argument, none after).

- [ ] **Step 1: Write the failing tests** in `jsdocreg_test.cpp`: round trips (`a, b`, `[a] [,b]`, `[a,] b`, `[number a=1 [,string b]]`), defaults with spaces and `|`, `time=*current*` sets `placeholder`, `type1|type2 name`, `name...`, `path/filename`, two forms joined by ` or `, empty usage, and failures (`[a`, `a]`, `[]`, empty name) that set `err`.
- [ ] **Step 2: Run; expect FAIL** (link error).
- [ ] **Step 3: Implement** the parser per the spec's grammar and `jsdocsig_text`; link into `jsdocdump` and `jsdocreg_test` via the GNUmakefile.
- [ ] **Step 4: Emit in `jsdocdump.cpp`:** `args` is the re-serialized text, plus `signatures` (array of forms; each argument an object with `name`, `type`, `optional`, `default`, `placeholder`, `rest`); a parse failure prints `jsdocdump: <object>.<method>: <err>` and exits non-zero before writing any output.
- [ ] **Step 5: Extend `jsdocdump_test.js`:** every method with args has `signatures` and the serialization of the parsed forms equals `args`; a method with no args has an empty first form.
- [ ] **Step 6: Run; expect FAIL on the tree's existing usage strings** (they still contain HTML); that is Task 4's job. Run the new unit tests alone and expect PASS.
- [ ] **Step 7: Commit** after approval: "jsdocs: parse method usages into structured signatures".

### Task 4: Rewrite the usages

**Files:** Modify `src/sbbs3/js_*.cpp` (the `args` strings only), `exec/jsobjs_html.js`, its test, docs.

- [ ] **Step 1: Write the failing test** in `jsobjs_html_test.js`: a fixture method with `signatures` (typed, optional, a placeholder default, an overload) renders `<tt>` usage text with `<i>type</i>`, `<i>` placeholders and normalized commas.
- [ ] **Step 2: Run; expect FAIL.**
- [ ] **Step 3: Convert the `args` strings** with a scratch script: strip `<i>type</i>` to `type`, `<i>word</i>` defaults to `*word*`, remove stray tags, normalize commas to `[,x]`; list every string that still fails `jsdocsig_parse` (the 34 ` or ` usages and the malformed ones) and fix those by hand (unions for argument alternatives, separate overloads for whole-form alternatives, identifier fixes). Record each hand edit.
- [ ] **Step 4: Render from `signatures`** in `jsobjs_html.js` (italic type, italic placeholder default, normalized commas, overloads joined with ` or `).
- [ ] **Step 5: Run `jsdocdump`; expect no parse errors; run all suites and the plain-build check; expect PASS.** Diff the regenerated page against the Task 2 page; itemize the differences (comma normalization and each hand-rewritten usage).
- [ ] **Step 6: Commit** after approval: "jsdocs: usages follow a parsed plain-text grammar"; regenerate and amend the docs.

### Task 5: The Markdown output

**Files:** Create `exec/jsobjs_md.js`, `exec/tests/jsdocs/jsobjs_md_test.js`, `docs/jsobjs.md`; modify `exec/tests/jsdocs/jsobjs_drift_test.js`.

**Interfaces:**
- Consumes: the JSON (format 2). Produces: `jsexec -n exec/jsobjs_md.js <json> <out.md>`, exit 0, or 1 with a message for unreadable/unsupported input (same rules as `jsobjs_html.js`).

- [ ] **Step 1: Write the failing test** `jsobjs_md_test.js` with a fixture document: expects the header line, a `##` per object in JSON order (objects with no content omitted, as on the page), alias rows folded as "also", a Properties bullet `- name (type, read-only, v3.10): description`, a method heading `#### name(usage)` with a returns line, version and description, constant groups as a heading plus names, construction text before members, and that descriptions appear unchanged as the Markdown they are stored in; `main` returns 1 for bad JSON, format 1 and a missing argument.
- [ ] **Step 2: Run; expect FAIL.**
- [ ] **Step 3: Implement `jsobjs_md.js`** sharing the object filtering and alias folding with `jsobjs_html.js` (move the shared helpers into `exec/load/jsdocs_markdown.js` or a second `exec/load/` file rather than duplicating them).
- [ ] **Step 4: Extend the drift test** to regenerate `docs/jsobjs.md` from the fresh dump and compare.
- [ ] **Step 5: Run; expect PASS** (drift after generation); generate `docs/jsobjs.md`.
- [ ] **Step 6: Commit** after approval: "jsdocs: generate docs/jsobjs.md"; amend the generated file in after regeneration.

### Task 6: Verify the whole

- [ ] **Step 1:** Regenerate everything on the clean commit; run every suite; plain build check (size, warnings, symbols).
- [ ] **Step 2:** Read `docs/jsobjs.md` for a sample of objects (`global`, `MsgBase`, `Socket`, `User`) and the rendered page in headless Firefox; confirm descriptions, usages and the index.
- [ ] **Step 3:** Update the #1485 progress note draft and the ledger; do not push.
