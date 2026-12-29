// word_wrap(): attribute codes after the last line break stay at the end of
// the text, without a line break of their own (a node message's trailing \1n)
var tests = [
	{ text: "Node  1: logged on\r\n\x01n", expected: "Node  1: logged on\r\n\x01n" },
	{ text: "one\r\n\x01n\x01_two\r\n\x01n", expected: "one\r\n\x01n\x01_two\r\n\x01n" },
	{ text: "hello\r\n", expected: "hello\r\n" },
	{ text: "hello", expected: "hello\n" },
	{ text: "one\r\n\x01h\r\ntwo\r\n", expected: "one\r\n\x01h\r\ntwo\r\n" },
];

for (var i = 0; i < tests.length; i++) {
	var t = tests[i];
	var result = word_wrap(t.text, 79);
	if (result != t.expected)
		throw new Error("word_wrap(" + JSON.stringify(t.text) + ") = " + JSON.stringify(result)
			+ " instead of " + JSON.stringify(t.expected));
}

// A width below 1, or an undefined or null width, wraps at the default 79
// columns. A width of 0 used to fit no characters on a line, and wrapped
// forever (#1614).
var text = "hello world";
[0, -5, null, undefined].forEach(function(len) {
	var result = word_wrap(text, len);
	if (result != text + "\n")
		throw new Error("word_wrap(" + JSON.stringify(text) + ", " + len + ") = "
			+ JSON.stringify(result));
});
if (word_wrap(text, 6, null) != "hello\nworld\n")
	throw new Error("word_wrap() with a null oldlen didn't wrap at 6 columns");

// When a quote prefix and the indent together fill the line, wrapped lines
// aren't indented, as there'd be no room for any text
var quoted = " > hello world\r\n";
var expected = " > hel\r\n > lo\r\n > wor\r\n > ld\r\n";
var result = word_wrap(quoted, 6, 79, true, 0, 3);
if (result != expected)
	throw new Error("word_wrap(" + JSON.stringify(quoted) + ", 6, 79, true, 0, 3) = "
		+ JSON.stringify(result) + " instead of " + JSON.stringify(expected));
