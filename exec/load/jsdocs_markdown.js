// jsdocs_markdown.js -- the small Markdown subset used by the Synchronet JS
// docs (the description strings in the C++ spec tables and the JSON that
// jsdocdump writes), rendered to the HTML tags the object model page uses.
//
// Subset: paragraphs (blank line), a hard line break (a backslash at the end
// of a line), `code` (<tt>), *emphasis* (<i>), **strong** (<b>),
// [text](#anchor) links, "- " bullet lists, pipe tables (a header row when the
// second row is a "---" separator), and backslash escapes of punctuation.
// Underscores are never emphasis.  There is no raw HTML: <, > and & in text
// are escaped.
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

function md_escape_html(s)
{
	return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

// The index of the closing <marker> in <s> at or after <from>, skipping
// backslash escapes and code spans; -1 when there is none.
function md_find_close(s, from, marker)
{
	var i = from, end;

	while (i < s.length) {
		if (s.charAt(i) === "\\") {
			i += 2;
			continue;
		}
		if (s.charAt(i) === "`" && marker !== "`") {
			end = s.indexOf("`", i + 1);
			if (end < 0)
				return -1;
			i = end + 1;
			continue;
		}
		if (s.substr(i, marker.length) === marker) {
			if (marker === "*" && s.charAt(i + 1) === "*") {
				i += 2;
				continue;
			}
			return i;
		}
		i++;
	}
	return -1;
}

function md_inline(s)
{
	var out = "", i = 0, c, j, m, rest;

	while (i < s.length) {
		c = s.charAt(i);
		if (c === "\\") {
			if (s.charAt(i + 1) === "\n") {
				out += "<br>";
				i += 2;
			}
			else if (i + 1 < s.length && /[!-\/:-@\[-`{-~]/.test(s.charAt(i + 1))) {
				out += md_escape_html(s.charAt(i + 1));
				i += 2;
			}
			else {
				out += "\\";
				i++;
			}
		}
		else if (c === "`") {
			j = s.indexOf("`", i + 1);
			if (j < 0) {
				out += c;
				i++;
			}
			else {
				out += "<tt>" + md_escape_html(s.substring(i + 1, j)) + "</tt>";
				i = j + 1;
			}
		}
		else if (c === "*" && s.charAt(i + 1) === "*") {
			j = md_find_close(s, i + 2, "**");
			if (j < 0) {
				out += "**";
				i += 2;
			}
			else {
				out += "<b>" + md_inline(s.substring(i + 2, j)) + "</b>";
				i = j + 2;
			}
		}
		else if (c === "*") {
			j = md_find_close(s, i + 1, "*");
			if (j < 0) {
				out += c;
				i++;
			}
			else {
				out += "<i>" + md_inline(s.substring(i + 1, j)) + "</i>";
				i = j + 1;
			}
		}
		else if (c === "[" && (m = /^\[([^\]]*)\]\((#[^)\s]*)\)/.exec(s.substring(i))) !== null) {
			out += "<a href=\"" + md_escape_html(m[2]).replace(/"/g, "&quot;") + "\">" + md_inline(m[1]) + "</a>";
			i += m[0].length;
		}
		else {
			out += md_escape_html(c);
			i++;
		}
	}
	return out;
}

// Nested bullet lists: an item's depth is its indent in two-space steps.
function md_list(items)
{
	var out = "", i, d, cur = -1;

	for (i = 0; i < items.length; i++) {
		d = items[i].depth;
		if (i === 0)
			d = 0;
		else if (d > cur + 1)
			d = cur + 1;
		if (d > cur) {
			out += "<ul>";
			cur++;
		}
		else {
			out += "</li>";
			while (cur > d) {
				out += "</ul></li>";
				cur--;
			}
		}
		out += "<li>" + md_inline(items[i].text);
	}
	out += "</li>";
	while (cur > 0) {
		out += "</ul></li>";
		cur--;
	}
	return out + "</ul>";
}

function md_cells(line)
{
	var cells = [], cur = "", i, c;

	line = line.replace(/^\s*\|/, "").replace(/\|\s*$/, "");
	for (i = 0; i < line.length; i++) {
		c = line.charAt(i);
		if (c === "\\" && line.charAt(i + 1) === "|") {
			cur += "\\|";
			i++;
		}
		else if (c === "|") {
			cells.push(cur.replace(/^\s+|\s+$/g, ""));
			cur = "";
		}
		else
			cur += c;
	}
	cells.push(cur.replace(/^\s+|\s+$/g, ""));
	return cells;
}

function md_table(rows)
{
	var out = "<table>", i, j, cells, head = false, tag;

	if (rows.length > 1) {
		cells = md_cells(rows[1]);
		head = true;
		for (j = 0; j < cells.length; j++)
			if (!/^:?-+:?$/.test(cells[j]))
				head = false;
	}
	for (i = 0; i < rows.length; i++) {
		if (head && i === 1)
			continue;
		tag = head && i === 0 ? "th" : "td";
		cells = md_cells(rows[i]);
		out += "<tr>";
		for (j = 0; j < cells.length; j++)
			out += "<" + tag + ">" + md_inline(cells[j]) + "</" + tag + ">";
		out += "</tr>";
	}
	return out + "</table>";
}

// Returns the HTML for a Markdown string; "" for null, undefined or "".
// A single paragraph is returned as bare inline HTML; anything else is a
// sequence of blocks (<p>, <ul>, <table>) joined with newlines.
function md_to_html(src)
{
	var lines, blocks = [], para = [], items = null, rows = null, i, line, m;

	if (src === null || src === undefined || src === "")
		return "";
	lines = String(src).split("\n");

	function flush()
	{
		if (para.length) {
			blocks.push({ kind: "p", text: para.join("\n") });
			para = [];
		}
		if (items !== null) {
			blocks.push({ kind: "ul", items: items });
			items = null;
		}
		if (rows !== null) {
			blocks.push({ kind: "table", rows: rows });
			rows = null;
		}
	}

	for (i = 0; i < lines.length; i++) {
		line = lines[i];
		if (/^\s*$/.test(line))
			flush();
		else if ((m = /^( *)- (.*)$/.exec(line)) !== null && (items !== null || m[1].length === 0)) {
			if (items === null) {
				flush();
				items = [];
			}
			items.push({ depth: Math.floor(m[1].length / 2), text: m[2] });
		}
		else if (/^\|/.test(line)) {
			if (rows === null) {
				flush();
				rows = [];
			}
			rows.push(line);
		}
		else if (items !== null && para.length === 0 && rows === null)
			items[items.length - 1].text += "\n" + line.replace(/^\s+/, "");
		else {
			if (items !== null || rows !== null)
				flush();
			para.push(line);
		}
	}
	flush();

	if (blocks.length === 1 && blocks[0].kind === "p")
		return md_inline(blocks[0].text);
	for (i = 0; i < blocks.length; i++) {
		if (blocks[i].kind === "p")
			blocks[i] = "<p>" + md_inline(blocks[i].text) + "</p>";
		else if (blocks[i].kind === "ul")
			blocks[i] = md_list(blocks[i].items);
		else
			blocks[i] = md_table(blocks[i].rows);
	}
	return blocks.join("\n");
}
