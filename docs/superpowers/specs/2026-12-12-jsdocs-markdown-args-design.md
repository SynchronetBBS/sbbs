# JS docs: Markdown descriptions, structured arguments, a Markdown output

Issue: #1485 (items "structured method arguments", "Markdown", "other
outputs"). Builds on the registry, `jsdocdump`, `exec/jsobjs_html.js` and
the JSON in `docs/jsobjs.json` that already exist.

## Intent

The description and usage strings in the `src/sbbs3/js_*.cpp` spec
tables are legacy HTML (`<tt>`, `<i>`, `<br>`, a few lists and tables),
and a method's usage is one free-form string. Both tie the single source
of truth to one output format and give tools (the page, an LLM
retriever, a future `.d.ts`) nothing to parse. Goal: plain, structured
source text, rendered to HTML for the page and to one Markdown file for
reading in the repo and for LLM retrieval.

## Goals

1. Descriptions, object descriptions and construction text are Markdown
   (a small, defined subset). The generated HTML page is byte-identical
   to today's except where this document says otherwise.
2. A method's usage is a plain-text signature in a defined grammar.
   `jsdocdump` parses it into structured arguments and overloads; a
   string that does not parse fails the tests.
3. `docs/jsobjs.md`: one generated file, committed, with a drift test.

## Non-goals

Per-argument descriptions (they stay in the method description); wiki
pages; a `.d.ts`; a description lint (the parser is the first lint rule
only); changing which objects, members or versions are documented;
touching the runtime or the plain build.

## Constraints

- BUILD_JSDOCS-only data: the plain `libsbbs.so` must stay 10,686,456
  bytes with no docs symbols (strings are `JSDOCSTR()`, NULL in plain
  builds).
- The generator and tests run under SpiderMonkey 1.8.5 (`jsexec`): ES5
  only, no `let`, `const`, arrows or template literals.
- JSON `format` becomes 2 (the `markup` value changes to `markdown` and
  methods gain `signatures`); the drift and parity tests are updated, not
  weakened.

## Approaches considered

1. Fully structured arguments as C++ tables per method (about 600
   entries): exact, but a large rewrite and a larger docs build.
2. **Chosen:** a plain-text signature grammar inside the existing `args`
   string, parsed by `jsdocdump`: about a tenth of the churn, still
   yields names, types, optionality, defaults and overloads. Per-method
   tables can be added later where an argument needs its own text.
3. Only strip the HTML from `args`: cheapest, no structure.

Order of work (each part its own commit, tests first): Markdown
descriptions, then the signature grammar, then the Markdown output.

## Part 1: Markdown descriptions

**Subset.** Paragraphs (blank line); hard line break (a trailing
backslash); `` `code` `` (rendered as `<tt>`); `*emphasis*` (`<i>`);
`**strong**` (`<b>`); `[text](#anchor)` links (the five descriptions that
link to another object); `- ` bullet lists (`<ul>`; the `<ol>` in File's
description is a bullet list in practice); pipe tables (`<table>`, the 11
descriptions that embed one); backslash escapes. Underscores are
never emphasis. A literal `<`, `>` or `&` is plain text and the renderer
escapes it. No raw HTML.

**Renderer.** `md_to_html()` in `exec/jsobjs_html.js` (or a `load()`ed
`exec/load/` library shared with the Markdown output), covered by its
own tests. It emits the tags the page uses today so the page does not
change.

**Scope.** Every documentation string that reaches the JSON as
markup: property and method descriptions, object descriptions,
construction text, constant descriptions and constant-group
descriptions. The JSON has one markup, `markdown`. Stray malformed HTML
in the old strings (a lone `</h2>`, an unclosed tag) is dropped and
itemized.

**Conversion.** A one-off script rewrites the `JSDOCSTR()` literals
in place (it
understands C string literals, concatenation and escapes), mapping
`<tt>` to code, `<i>` to emphasis, `<b>` to strong, `<br>` to a hard
break (two to a paragraph break), `<li>` and `<td>` groups to lists and
pipe tables. `<small>READ ONLY</small>` markers are dropped where the
property's `readonly` flag already says so and listed for a hand
decision where it does not. Construction text becomes an example
paragraph followed by a bullet list of the parameters; the generator's
`<br>where` parsing is deleted.

**Verification.** Before converting, the dump and the page are kept.
After, the regenerated `docs/jsobjs.html` must equal the old page
except for differences itemized in the commit message; every description
round-trips (render of the new Markdown equals the old HTML, normalized
for whitespace and entities); `jsdocdump` JSON `markup` is `markdown`.

## Part 2: signature grammar

```
usage     := form { " or " form }            ; overloads
form      := [ arg { [","] " " arg } ]       ; "[,x]", "[x,]" and "x, [y]" all parse
arg       := "[" arg-body "]" | arg-body     ; brackets mark optional
arg-body  := [ type " " ] name [ "=" default ] [ "..." ]
name      := letters, digits and _ . / - (so "path/filename" is one name)
default   := text up to the next "," or "]"; "*word*" marks a descriptive
             placeholder (time=*current*) as opposed to a literal value
type      := word { "|" word }               ; string number bool object array
                                             ; function any, or a class name; | is a union
```

Brackets may enclose a comma and further arguments (`[a, b]` is two
optional arguments; `[a [,b]]` nests). Defaults run to the next comma or
closing bracket. The 34 usages that spell an alternative inside one
argument with ` or ` (e.g. `number index or string id`) are rewritten by
hand to unions (`number|string index_or_id`) or to separate overloads;
the converter lists them. The grammar stays strict: usages that do not
fit it (names such as `value(s)` or `history[]`, `function(row, index)`,
`('read' | 'write')`, `['read', 'post', or 'operator']`, unclosed
brackets and the other malformed ones) are rewritten by hand, listed in
the commit message, and may change a documented name only when the old
one was not a usable identifier. `jsdocdump` writes `args`, re-serialized
from the parse in one normalized comma style (so the stored text is
normalized by the conversion and the drift test compares the
serialization), and `signatures`: an array of forms, each an array of
`{name, type, optional, default, placeholder, rest}`. A usage that does not parse is
a `jsdocdump` error naming the object and method, so it fails the build
of the docs tool and the tests.

The HTML page renders from the structure: italic type, an italic
placeholder default, and the normalized commas; the commas are the one
allowed page difference in Part 2, and each hand-rewritten usage is
itemized.
Three untyped usages in four are left untyped; types are not invented.
(Issue #1590 has since given every argument a type, `any` where the
method takes any value, and the descriptions now say which methods match
their arguments by type rather than by position.)

## Part 3: `docs/jsobjs.md`

`exec/jsobjs_md.js <json> <out.md>` writes one file: a header (version,
generation info), then per object in the page's order a `##` heading,
description, construction text, and `###` Properties (one bullet each:
name, type, read-only, version, description), Methods (`####` signature
line, returns, version, description) and Constants (grouped, names
only). Aliases appear under their target as "also". Objects the page
omits are omitted. A drift test regenerates it and compares, like the
HTML's. Descriptions are emitted as the Markdown they are stored in.

## Left to the builder

Exact Markdown layout of the `.md`, the name of the shared library file,
the order the conversion script visits files, how the 34 ` or ` usages
are re-expressed, and the diff report format.
