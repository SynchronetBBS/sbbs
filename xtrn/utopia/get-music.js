// get-music.js -- get UTOPIA's background music; run by install-xtrn.ini.
//
// The music is in the source repository, but not in the Windows installation
// packages, to keep them small. The game plays without it.
//
// Downloads the files that are missing, or with -update, all of them:
//
//     jsexec ../xtrn/utopia/get-music.js -update

"use strict";

load("xtrn_mirror.js");

var MUSIC_URL = "https://gitlab.synchro.net/main/sbbs/-/raw/master/xtrn/utopia/";
// All of the .ogg files in this directory: the packages leave them all out
var MUSIC = [
	"utopia_pirate.ogg",
	"utopia_uprising.ogg",
	"utopia_finale.ogg",
	"utopia_hawaii.ogg"
];

function is_ogg(path)
{
	var f = new File(path);
	var sig;

	if (!f.open("rb"))
		return false;
	sig = f.read(4);
	f.close();
	return sig === "OggS";
}

function get_music(name)
{
	var path = js.exec_dir + name;
	var tmp = path + ".tmp";
	var ok;

	print("Downloading " + name + " ...");
	ok = xtrn_mirror_download(MUSIC_URL + name, tmp, { name: name, verify: is_ogg }) > 0
	    && (!file_exists(path) || file_remove(path))
	    && file_rename(tmp, path);
	if (!ok) {
		file_remove(tmp);
		print("Could not get " + name);
	}
	return ok;
}

var files = MUSIC.filter(function (name) {
	return xtrn_mirror_flag("-update") || !file_exists(js.exec_dir + name);
});
if (!files.length)
	print("The background music is present.");
var failed = files.filter(function (name) { return !get_music(name); });
if (failed.length)
	print("UTOPIA plays without its music. To try again: jsexec ../xtrn/utopia/get-music.js");
exit(failed.length ? 1 : 0);
