// package.js -- make the <name>.zip files that the door installers download
// (exec/load/door_binary.js) from the Win32 executables that build.bat built.
//
//     jsexec src/doors/common/package.js [-o output-dir] [name ...]
//
// Each zip has the executable, its licenses, a source.txt that says where its
// source code is, and what a sysop of another BBS needs: an install guide
// (<door>/install-<name>.txt and common/install.txt) and sample settings. The
// installers extract only the executable (and the ScummVM data files, for the
// games that need them).
//
// The default output directory is src/doors/dist. Nothing is uploaded.
//
// SpiderMonkey 1.8.5-compatible (no modern ES).
//
// Copyright (C) 2026 Rob Swindell.  GPL-2.0.

"use strict";

load("door_deploy.js");
load("door_binary.js");    // door_binary_is_exe()

var DOORS_DIR = js.exec_dir + "../";

// These, and the paths in DOORS, are relative to DOORS_DIR
var GPL2 = "../../docs/gpl.txt";
var ADLMIDI = "termgfx/libADLMIDI/LICENSE";
var XTRN = "../../xtrn/";

// name:
//   src      source directory
//   license  license files; the first becomes license.txt
//   cmd      the command line in the install guide (<src>/install-<name>.txt)
//   dir      the example directory name in the install guide
//   files    more files: name in the zip -> source file
var DOORS = {
	syncalert: {
		src: "syncconquer", license: [ "syncconquer/vanilla/License.txt" ],
		dir: "SYNCALERT", cmd: "syncalert.exe <DROP> -home <HOME>",
		files: { "syncalert.example.ini": XTRN + "syncalert/syncalert.example.ini" }
	},
	syncdawn: {
		src: "syncconquer", license: [ "syncconquer/vanilla/License.txt" ],
		dir: "SYNCDAWN", cmd: "syncdawn.exe <DROP> -home <HOME>",
		files: { "syncdawn.example.ini": XTRN + "syncdawn/syncdawn.example.ini" }
	},
	syncdoom: {
		src: "syncdoom", license: [ GPL2, ADLMIDI ],
		dir: "SYNCDOOM", cmd: "syncdoom.exe <DROP> -home <HOME> -iwad freedoom1.wad",
		files: { "syncdoom.example.ini": XTRN + "syncdoom/syncdoom.example.ini" }
	},
	syncdrive: {
		src: "syncdrive", license: [ GPL2, "syncdrive/tdport/LICENSE" ],
		dir: "SYNCDRIVE", cmd: "syncdrive.exe <DROP> --data-dir=C:\\DOORS\\SYNCDRIVE\\SCORES",
		files: { "syncdrive.example.ini": XTRN + "syncdrive/syncdrive.example.ini" }
	},
	syncduke: {
		src: "syncduke", license: [ GPL2, ADLMIDI ],
		dir: "SYNCDUKE", cmd: "syncduke.exe <DROP> -home <HOME>",
		files: { "syncduke.example.ini": XTRN + "syncduke/syncduke.example.ini" }
	},
	syncmoo1: {
		src: "syncmoo1", license: [ "syncmoo1/1oom/COPYING", ADLMIDI ],
		dir: "SYNCMOO1", cmd: "syncmoo1.exe <DROP> -home <HOME>",
		files: { "syncmoo1.example.ini": XTRN + "syncmoo1/syncmoo1.example.ini" }
	},
	syncretro: {
		src: "syncretro", license: [ GPL2 ],
		dir: "NES", cmd: "syncretro.exe <DROP> -home <HOME> mygame.nes",
		files: {
			"nes.example.ini":           XTRN + "syncnes/syncretro.ini",
			"intellivision.example.ini": XTRN + "syncivision/syncretro.ini",
			"arcade.example.ini":        XTRN + "syncarcade/syncretro.ini",
			"games.ini":                 XTRN + "syncarcade/games.ini"
		}
	},
	syncrpg: {
		src: "syncrpg", license: [ "syncrpg/easyrpg/COPYING" ],
		dir: "SYNCRPG", cmd: "syncrpg.exe <DROP> --save-path=<HOME> yumenikki",
		files: { "syncrpg.example.ini": XTRN + "yumenikki/syncrpg.example.ini" }
	},
	syncscumm: {
		src: "syncscumm", license: [ "syncscumm/scummvm/COPYING" ],
		dir: "QUEEN",
		cmd: "syncscumm.exe <DROP> --savepath=<HOME> -c <HOME>\\scummvm.ini queen",
		files: {
			"syncscumm.example.ini": XTRN + "syncqueen/syncscumm.example.ini",
			"lure.dat":     XTRN + "synclure/lure.dat",
			"drascula.dat": XTRN + "syncdrascula/drascula.dat"
		}
	}
};

// Returns the file's text, or throws an Error
function read_text(path)
{
	var f = new File(path);
	var text;

	if (!f.open("r"))
		throw new Error("cannot read " + fullpath(path));
	text = f.readAll(4096).join("\n") + "\n";
	f.close();
	return text;
}

function write_text(path, text)
{
	var f = new File(path);

	if (!f.open("wb"))
		throw new Error("cannot write " + path);
	f.write(text.replace(/\r?\n/g, "\r\n"));
	f.close();
}

function install_guide(name)
{
	var door = DOORS[name];
	var batch = door.cmd.replace(/<DROP>/g, "%1").replace(/<HOME>/g, "%2");

	return read_text(DOORS_DIR + door.src + "/install-" + name + ".txt").split("%COMMAND%").join(door.cmd)
	    + read_text(js.exec_dir + "install.txt").split("%COMMAND%").join(batch)
	        .split("%DIR%").join(door.dir);
}

function package_door(name, outdir)
{
	var src = DOORS_DIR;
	var door = DOORS[name];
	var exe = src + door.src + "/build-msvc/Release/" + name + ".exe";
	var stage = backslash(backslash(system.temp_dir) + "package_" + name);
	var zip = backslash(outdir) + name + ".zip";
	var files = [];
	var i;

	function add(member, path)
	{
		if (!file_copy(path, stage + member))
			throw new Error("cannot copy " + fullpath(path));
		files.push(stage + member);
	}

	function add_text(member, text)
	{
		write_text(stage + member, text);
		files.push(stage + member);
	}

	if (!door_binary_is_exe(exe)) {
		print(name + ": not built (" + fullpath(exe) + ")");
		return false;
	}
	mkpath(stage);
	mkpath(outdir);
	try {
		add(name + ".exe", exe);
		add_text("install.txt", install_guide(name));
		for (i in door.files)
			add(i, src + door.files[i]);
		// license files of different origins need different names
		for (i = 0; i < door.license.length; i++)
			add((i ? file_getname(door.license[i].replace(/\/[^\/]*$/, "")) + "-" : "")
			    + "license.txt", src + door.license[i]);
		add_text("source.txt", name + ".exe is built from the Synchronet source code repository:\n"
		    + "https://gitlab.synchro.net/main/sbbs (src/doors/" + door.src + ")\n"
		    + "Built: " + strftime("%Y-%m-%d", file_date(exe)) + "\n");
		file_remove(zip);
		new Archive(zip).create("zip", false, files);
	} catch (e) {
		print(name + ": " + e);
		return false;
	} finally {
		files.forEach(function (path) { file_remove(path); });
		rmdir(stage);
	}
	print(format("%s: %s (%u bytes; built %s)", name, fullpath(zip), file_size(zip)
	    , strftime("%Y-%m-%d %H:%M", file_date(exe))));
	return true;
}

var outdir = DOORS_DIR + "dist";
var names = [];
var failed = 0;
var i;

for (i = 0; i < argc; i++) {
	if (argv[i] == "-o" && i + 1 < argc)
		outdir = argv[++i];
	else if (DOORS[argv[i]])
		names.push(argv[i]);
	else {
		print("Unknown door: " + argv[i] + " (one of: " + Object.keys(DOORS).join(" ") + ")");
		exit(1);
	}
}
if (!names.length)
	names = Object.keys(DOORS);
for (i = 0; i < names.length; i++)
	if (!package_door(names[i], outdir))
		failed++;
exit(failed ? 1 : 0);
