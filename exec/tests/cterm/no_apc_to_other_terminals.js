// cterm_lib.js and syncterm_cache.js must not send SyncTERM APC queries to a
// terminal known not to be CTerm: some (e.g. macOS Terminal.app) print them.
// cterm_lib.js also must not query the audio or fonts of a user with ANSI off.

require("sbbsdefs.js", "K_NUL");
require("userdefs.js", "USER_ANSI");

var ansi = true;

function fake_console(cterm_version, reply)
{
	return {
		cterm_version: cterm_version,
		audio_files: false,
		ctrlkey_passthru: 0,
		sent: "",
		input: reply.split(""),
		term_supports: function(flags) { return ansi || !(flags & USER_ANSI); },
		clearkeybuffer: function() {},
		write: function(str) { this.sent += str; },
		inkey: function(mode) {
			if (this.input.length)
				return this.input.shift();
			return mode & K_NUL ? null : "";	// timeout
		}
	};
}

function check(actual, expected, desc)
{
	if (actual !== expected)
		throw new Error(desc + ": got " + actual + ", expected " + expected);
}

var real_console = js.global.console;
var con;

function audio_files(cterm_version, reply)
{
	con = js.global.console = fake_console(cterm_version, reply);
	return load({}, "cterm_lib.js").supports_audio_files();
}

function cache_supported(cterm_version, reply)
{
	con = js.global.console = fake_console(cterm_version, reply);
	var scope = {};
	load(scope, "syncterm_cache.js");
	return new scope.SyncTERMCache().supported;
}

try {
	var audio_reply = "\x1b[=7;100;1n\x1b[1;1R";
	check(audio_files(0, ""), false, "audio files, not CTerm");
	check(con.sent, "", "sent for audio, not CTerm");
	check(audio_files(1330, audio_reply), true, "audio files, CTerm");
	check(con.sent.indexOf("SyncTERM:Q;libsndfile") >= 0, true, "audio query sent to CTerm");

	ansi = false;
	check(audio_files(1330, audio_reply), false, "audio files, CTerm, ANSI off");
	check(con.sent, "", "sent for audio, ANSI off");
	con = js.global.console = fake_console(1330, "");
	con.audio_files = true;
	check(load({}, "cterm_lib.js").supports_audio_files(), false, "detected audio files, ANSI off");
	check(load({}, "cterm_lib.js").supports_fonts(), false, "fonts, ANSI off");
	check(con.sent, "", "sent for fonts, ANSI off");
	ansi = true;

	var cache_reply = "\x1b_SyncTERM:C;L\n\x1b\\";
	check(cache_supported(0, ""), false, "cache, not CTerm");
	check(con.sent, "", "sent for cache, not CTerm");
	check(cache_supported(1330, cache_reply), true, "cache, CTerm");
	// Version unknown (not auto-detected): still has to ask
	check(cache_supported(undefined, cache_reply), true, "cache, unknown terminal");
	check(con.sent.indexOf("SyncTERM:C;L;test") >= 0, true, "cache query sent to unknown terminal");
} finally {
	js.global.console = real_console;
}
