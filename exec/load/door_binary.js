// door_binary.js -- get a game door's native executable at install time.
//
// The Sync* doors' executables are not in the Synchronet package, to keep it
// small. Each door's install-xtrn.ini runs its get-binary.js first, as a
// required step, so that a door is never installed without its executable:
//
//     load("door_binary.js");
//     exit(door_binary_get("syncscumm", js.exec_dir));
//
//   - Windows: when <name>.exe is missing, copy it from another door directory
//     that has it (many games share syncscumm.exe and syncretro.exe), or else
//     download <name>.zip and extract it. Data files that the door needs from
//     the zip (the "data" argument) are always downloaded when missing.
//   - *nix: check that it has been built and deployed; there is no download.
//
// To replace an executable with the current download, e.g. after upgrading:
//
//     jsexec ../xtrn/<door>/get-binary.js -update
//
// The zip files are made by src/doors/common/package.js.
//
// SpiderMonkey 1.8.5-compatible (no modern ES).
//
// Copyright (C) 2026 Rob Swindell.  GPL-2.0.

load("door_deploy.js");    // door_exe_name(), door_target(), door_deploy_file()
load("xtrn_mirror.js");    // xtrn_mirror_try(), xtrn_mirror_flag()

// The zips have no published checksums, so the server's certificate is what
// verifies their source: these must be https, and are never retried without it.
var DOOR_BINARY_URLS = [
	"https://synchro.net/Synchronet/",
	"https://web.synchro.net/files/main/games/"
];

// Is the file a Windows executable?
function door_binary_is_exe(path)
{
	var f = new File(path);
	var sig;

	if (!f.open("rb"))
		return false;
	sig = f.read(2);
	f.close();
	return sig === "MZ";
}

// The most recent copy of the executable in another door's directory, or null
function door_binary_sibling(exe, dir)
{
	var best = null;

	directory(backslash(dir) + "../*").forEach(function (path) {
		var copy = backslash(path) + exe;

		if (!file_isdir(path) || fullpath(copy) == fullpath(backslash(dir) + exe))
			return;
		if (file_exists(copy) && door_binary_is_exe(copy)
		    && (best === null || file_date(copy) > file_date(best)))
			best = copy;
	});
	return best;
}

// Download <name>.zip and install `files` from it into `dir`
function door_binary_download(name, files, dir, urls)
{
	var tmpdir = backslash(system.temp_dir) + "door_binary_" + name;
	var zip = backslash(tmpdir) + name + ".zip";
	var ok = false;
	var i;

	// Extracted to a temporary directory, so that a failure leaves the existing
	// files alone
	function extract(path)
	{
		return files.every(function (file) {
			var tmp = backslash(tmpdir) + file;

			new Archive(path).extract(tmpdir, false, true, 0, file);
			return /\.exe$/i.test(file) ? door_binary_is_exe(tmp) : file_size(tmp) > 0;
		});
	}

	if (!mkpath(tmpdir)) {
		print("  ! cannot create " + tmpdir);
		return false;
	}
	for (i = 0; i < urls.length && !ok; i++) {
		print("  downloading " + urls[i] + name + ".zip ...");
		ok = xtrn_mirror_try(urls[i] + name + ".zip", zip, extract, "system") > 0;
	}
	if (ok)
		ok = files.every(function (file) {
			return door_deploy_file(backslash(tmpdir) + file, backslash(dir) + file);
		});
	files.forEach(function (file) { file_remove(backslash(tmpdir) + file); });
	file_remove(zip);
	rmdir(tmpdir);
	return ok;
}

// Returns 0 when the executable is in place, else 1 (an exit status)
//
// data (optional) lists other files that the door needs from the zip. On *nix,
// they are in the source repository's xtrn/<door>/ instead.
function door_binary_get(name, dir, urls, data)
{
	var exe = door_exe_name(name, system.platform);
	var win = door_platform(system.platform) == "win32";
	var target = door_target(system.platform, system.architecture);
	var update = xtrn_mirror_flag("-update");
	var files, copy;

	dir = backslash(dir);
	if (!win) {
		if (file_exists(dir + exe) || file_exists(backslash(dir + target) + exe)) {
			print(exe + " is present.");
			return 0;
		}
		print("'" + exe + "' is missing from " + fullpath(dir));
		print("Build and deploy it (see README.md), then run this installer again.");
		return 1;
	}

	files = [ exe ].concat(data || []);
	if (!update) {
		if (!file_exists(dir + exe) && (copy = door_binary_sibling(exe, dir)) !== null)
			door_deploy_file(copy, dir + exe);
		files = files.filter(function (file) { return !file_exists(dir + file); });
		if (!files.length) {
			print(exe + " is present.");
			return 0;
		}
	}
	print("Getting " + files.join(", ") + " ...");
	if (door_binary_download(name, files, dir, urls || DOOR_BINARY_URLS))
		return 0;
	print("Could not get " + files.join(", ") + ". Try again later, or see README.md.");
	return 1;
}
