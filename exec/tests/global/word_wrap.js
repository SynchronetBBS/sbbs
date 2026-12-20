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
