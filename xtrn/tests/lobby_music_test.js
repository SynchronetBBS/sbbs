// Unit test for the lobby background music: exec/load/game_lobby.js lobby_music()
// and the SyncDOOM and SyncDuke default tracks. No terminal needed.
//
//     jsexec /home/rswindell/sbbs/xtrn/tests/lobby_music_test.js

"use strict";

var gl = load({}, "game_lobby.js");

var fail = 0;
function ok(cond, msg) { if (!cond) { fail++; print("FAIL: " + msg); } else print("ok: " + msg); }

var calls = [];
js.global.console = {
	audio_files: true,
	cache_sound: function (f) { calls.push("cache " + f); return true; },
	play_music: function (f, v) { calls.push("play " + f + " " + v); return true; },
	stop_music: function (fade) { calls.push("stop"); }
};
js.global.bbs = { online: true, node_action: 0 };
js.global.user = { curxtrn: "" };

var dir = backslash(system.temp_dir + "lobby_music_test");
mkpath(dir);
function put(name, data) {
	var f = new File(dir + name);
	if (!f.open("wb"))
		throw new Error("cannot write " + f.name);
	f.write(data);
	f.close();
}
function lobby(opts, auto) { calls = []; return gl.lobby_music(dir, { lobby: opts }, auto); }

put("theme.ogg", "OggS");

var m = lobby({ music: "theme.ogg" });
m.play();
ok(calls.length == 2 && calls[0].indexOf("cache ") == 0, "file is cached, then played");
ok(/theme\.ogg -14dB$/.test(calls[1]), "relative to the door's dir, at the default volume");
m.play();
ok(calls.length == 2, "a redraw does not play it again");
m.stop();
ok(calls[2] == "stop", "stopped for the game");
m.stop();
ok(calls.length == 3, "stopped only once");
m.play();
ok(/^play .*theme\.ogg/.test(calls[4]), "resumes after the game");

m = lobby({ music: "the*.ogg", music_volume: 50 });
m.play();
ok(/theme\.ogg 50$/.test(calls[1]), "wildcard and volume");

m = lobby({ music: dir + "theme.ogg" });
m.play();
ok(calls.length == 2, "absolute path");

function auto() { return "auto.ogg"; }
m = lobby({}, auto);
m.play();
ok(calls[1] == "play auto.ogg -14dB", "unset: the door's own track");
m = lobby({ music: "none" }, auto);
m.play();
m.stop();
m.done();
ok(calls.length == 0, "none: silent");
m = lobby({});
m.play();
ok(calls.length == 0, "unset, with no track: silent");
m = lobby({ music: "missing.ogg" }, auto);
m.play();
ok(calls.length == 0, "missing file: silent");

console.audio_files = false;
m = lobby({ music: "theme.ogg" });
m.play();
m.stop();
m.done();
ok(calls.length == 0, "terminal without audio files: nothing sent");
console.audio_files = true;

// The default tracks, from scratch WADs
load("sbbsdefs.js");
function le32(n) { return String.fromCharCode(n & 0xff, (n >> 8) & 0xff, (n >> 16) & 0xff, (n >> 24) & 0xff); }
function wad(lumps) {
	var body = "", dirent = "", i;
	for (i = 0; i < lumps.length; i++) {
		dirent += le32(12 + body.length) + le32(lumps[i][1].length)
		    + (lumps[i][0] + "\0\0\0\0\0\0\0\0").substr(0, 8);
		body += lumps[i][1];
	}
	return "IWAD" + le32(lumps.length) + le32(12 + body.length) + body + dirent;
}
var doom = {};
load(doom, fullpath(js.exec_dir + "../syncdoom/syncdoom_lib.js"));
ok(doom.sd_track_name("") == "d_811c9dc5", "FNV-1a of nothing");
ok(doom.sd_track_name("a") == "d_e40c292c", "FNV-1a of 'a'");
ok(doom.sd_track_name("foobar") == "d_bf9cf968", "FNV-1a of 'foobar'");
put("t.wad", wad([["D_E1M1", "old"], ["D_E1M10", "no"], ["D_INTER", "x"], ["D_E1M1", "MUS\x1a\x00\xff"]]));
ok(doom.sd_wad_lump(dir + "t.wad", ["D_RUNNIN", "D_E1M1"]) === "MUS\x1a\x00\xff", "last lump of the name wins");
ok(doom.sd_wad_lump(dir + "t.wad", ["D_RUNNIN"]) === null, "no such lump");
ok(doom.sd_wad_lump(dir + "theme.ogg", ["D_E1M1"]) === null, "not a WAD");
ok(doom.sd_wad_lump(dir + "missing.wad", ["D_E1M1"]) === null, "no WAD");

put("GRABBAG_12345678_v1.ogg", "OggS");
ok(gl.matching_files(dir, /^grabbag_.*\.ogg$/i).length == 1, "track name matches in any case");

directory(dir + "*").forEach(function (f) { file_remove(f); });
rmdir(dir);

print(fail ? ("\n" + fail + " FAILURES") : "\nALL PASS");
exit(fail ? 1 : 0);
