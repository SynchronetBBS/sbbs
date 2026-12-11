// jsdocs_markdown_test.js -- tests for exec/load/jsdocs_markdown.js, the small
// Markdown-subset renderer the JS docs generators share.
// Run: jsexec -n exec/tests/jsdocs/jsdocs_markdown_test.js
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var checks = 0;
var failures = 0;

function check(cond, what)
{
	checks++;
	if (!cond) {
		failures++;
		print("FAIL: " + what);
	}
}

function same(src, want, what)
{
	var got = md_to_html(src);

	check(got === want, what + " (md " + JSON.stringify(src) + " gave " + JSON.stringify(got) + ", wanted " + JSON.stringify(want) + ")");
}

load(js.exec_dir + "../../load/jsdocs_markdown.js");

// inline
same("plain text", "plain text", "plain text is returned as is");
same("a `code` b", "a <tt>code</tt> b", "a code span is <tt>");
same("a *emph* b", "a <i>emph</i> b", "emphasis is <i>");
same("a **strong** b", "a <b>strong</b> b", "strong is <b>");
same("see [User](#User) now", "see <a href=\"#User\">User</a> now", "a link to an anchor");
same("`a*b<c&d`", "<tt>a*b&lt;c&amp;d</tt>", "code spans are not interpreted and are escaped");
same("x < y & z > w", "x &lt; y &amp; z &gt; w", "prose <, > and & are escaped");
same("a_b_c and _x_", "a_b_c and _x_", "underscores are never emphasis");
same("1 \\* 2 \\| 3 \\\\ 4 \\` 5", "1 * 2 | 3 \\ 4 ` 5", "backslash escapes punctuation");
same("an *unclosed star", "an *unclosed star", "an unclosed emphasis stays literal");
same("an `unclosed tick", "an `unclosed tick", "an unclosed code span stays literal");
same("**a** and *b* and `c`", "<b>a</b> and <i>b</i> and <tt>c</tt>", "several spans in one line");
same("*a `b` c*", "<i>a <tt>b</tt> c</i>", "code inside emphasis");
same("*a `*` b*", "<i>a <tt>*</tt> b</i>", "a star inside a code span does not close emphasis");
same("an **unclosed strong", "an **unclosed strong", "an unclosed strong stays literal");
same("a \\*not emphasis\\* here", "a *not emphasis* here", "escaped stars are literal");
same("a [no link] here (#x)", "a [no link] here (#x)", "brackets that are not a link stay literal");
same("", "", "an empty string");
same(null, "", "null");
same(undefined, "", "undefined");
same("tab\there", "tab\there", "a tab is kept");

// breaks and paragraphs
same("line one\\\nline two", "line one<br>line two", "a trailing backslash is a hard break");
same("line one\nline two", "line one\nline two", "a plain newline stays a newline");
same("para one\n\npara two", "<p>para one</p>\n<p>para two</p>", "a blank line splits paragraphs");
same("para one\n\n\n\npara two", "<p>para one</p>\n<p>para two</p>", "several blank lines are one split");
same("a\\\n\\\nb", "a<br><br>b", "two hard breaks in a row");

// lists
same("- one\n- two", "<ul><li>one</li><li>two</li></ul>", "a bullet list");
same("intro\n\n- one\n- *two*", "<p>intro</p>\n<ul><li>one</li><li><i>two</i></li></ul>", "a paragraph then a list");
same("- one\n- two\n\nafter", "<ul><li>one</li><li>two</li></ul>\n<p>after</p>", "a list then a paragraph");
same("- a `x` b", "<ul><li>a <tt>x</tt> b</li></ul>", "inline code in a list item");

same("- a\n  - b\n  - c\n- d", "<ul><li>a<ul><li>b</li><li>c</li></ul></li><li>d</li></ul>", "a nested list");
same("- a\n  - b\n    - c\n- d", "<ul><li>a<ul><li>b<ul><li>c</li></ul></li></ul></li><li>d</li></ul>", "a list nested three deep");
same("- a\n  more of a\n- b", "<ul><li>a\nmore of a</li><li>b</li></ul>", "a list item continues on the next line");

// tables
same("| a | b |\n|---|---|\n| 1 | 2 |", "<table><tr><th>a</th><th>b</th></tr><tr><td>1</td><td>2</td></tr></table>", "a table with a header row");
same("| a \\| b | `c` |\n|---|---|\n| 1 | *2* |", "<table><tr><th>a | b</th><th><tt>c</tt></th></tr><tr><td>1</td><td><i>2</i></td></tr></table>", "an escaped pipe and inline markup in cells");
same("intro\n\n| x |\n|---|\n| 1 |", "<p>intro</p>\n<table><tr><th>x</th></tr><tr><td>1</td></tr></table>", "a paragraph then a table");

print("checks run: " + checks + ", failures: " + failures);
exit(failures ? 1 : 0);
