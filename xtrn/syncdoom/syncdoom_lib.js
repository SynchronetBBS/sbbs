// syncdoom_lib.js -- model layer for the syncdoom lobby (no UI, no bbs/user
// dependencies, so it can be exercised headless with jsexec). Loaded by lobby.js.
//
// Layers the DOOM-specific bits (wad sets, map-warp args, event text, the
// who's-online + recent-activity panel) over the shared exec/load/game_lobby.js,
// so the logic every network-game lobby needs -- [net] config with per-host
// overlay + defaults, UDP port allocation, the game registry, node paging, the
// live-node panel primitives, and events.jsonl read/prune -- is shared with
// SyncDuke rather than duplicated here. SpiderMonkey 1.8.5-compatible (no modern
// ES).
//
// Copyright(C) 2026 Rob Swindell / syncdoom. GPL-2.0.

// Loaded default-form by lobby.js, so its constants land in the lobby's scope:
// EX_NATIVE/EX_BIN (bbs.exec), K_*/P_*/NODE_* (menu + node helpers). (LOG_WARNING,
// used in sd_load_config below, is a built-in -- present here either way.)
load("sbbsdefs.js");

var gl = load({}, "game_lobby.js");   // shared lobby model layer (gl.* helpers)
load("door_deploy.js");   // door_target(), door_exe_name(): agree with deploy.js
var presence = load({}, "presence_lib.js");   // stock node-presence lib (set_node_ext_status)

// The door's own directory (where the syncdoom binary + syncdoom.ini live).
// js.exec_dir is the directory of the *running* script; when lobby.js loads
// this lib, that is xtrn/syncdoom/.
var SD_DIR    = js.exec_dir;
// "%." is a Synchronet cmdstr specifier: ".exe" on Windows, blank on *nix
// (expanded by bbs.cmdstr() at launch). So one config runs syncdoom.exe on
// Windows yet won't collide with a non-Windows "syncdoom" in the same dir.
// PREFER a per-target sub-dir, FALL BACK to the flat door dir.
//
// A *nix binary is named the same on every OS and architecture ("syncdoom"), so
// two *nix hosts sharing one install directory collide -- whichever deployed last
// wins, and the other host cannot exec it. deploy.js therefore also installs into
// an "<os>-<arch>" sub-dir (linux-x64, linux-arm64, darwin-arm64, ...), and this
// is where the lobby looks first. The flat copy remains for the DIRECT xtrn.ini
// entry, which has a fixed command line and cannot probe.
//
// Windows is always flat: door_target() returns "" there, because a .exe never
// collides with an extension-less *nix name. Same code, both cases.
var SD_TARGET = door_target(system.platform, system.architecture);
var SD_SUB    = SD_TARGET
              ? SD_TARGET + SD_DIR.charAt(SD_DIR.length - 1)   // native separator
              : "";
var SD_PFX    = (SD_SUB && file_exists(SD_DIR + SD_SUB + door_exe_name("syncdoom", system.platform)))
              ? SD_SUB : "";
var SD_BINARY = SD_DIR + SD_PFX + "syncdoom%.";
var SD_CFG    = SD_DIR + "syncdoom.ini";
var SD_GAMES  = backslash(system.data_dir + "syncdoom/games/");
var SD_EVENTS = system.data_dir + "syncdoom/events.jsonl";   // door-written activity log

// Seconds between the host's mustering-entry re-writes (heartbeat). Under [net] stale
// (default 90) so joiners keep seeing the game while players assemble.
var SD_MUSTER_HEARTBEAT = 20;

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// Read syncdoom.ini -> { net:{}, wads:{}, wadsets:[{id,name,iwad,...}], lobby:{} }
// with defaults filled in. The [net] section (with its per-host [net:<hostname>]
// overlay) and net defaults come from the shared gl helpers; the wadset catalog is
// DOOM-specific.
function sd_load_config()
{
	var cfg = { net: {}, wads: {}, wadsets: [], lobby: {} };
	var f = new File(SD_CFG);
	if (f.open("r")) {
		cfg.lobby   = f.iniGetObject("lobby") || {};
		cfg.net     = gl.read_overlaid(f, "net");   // [net] + per-host [net:<hostname>]
		cfg.wads    = f.iniGetObject("wads") || {};
		cfg.wadsets = f.iniGetAllObjects("id", "wadset:");
		f.close();
	}

	gl.apply_defaults(cfg.net, {
		port_low: 20000,
		port_high: 20063,
		max_games: 8,
		max_players: 4,
		idle_timeout: 60,
		stale: 30,
		// Default skill (1-5: ITYTD/HNTR/HMP/UV/NM) the Create flow's prompt starts on;
		// a [wadset:*] skill overrides it per set. 3 = Hurt Me Plenty (Doom's default).
		skill: 3
	});

	var i;
	for (i = 0; i < cfg.wadsets.length; i++) {
		var ws = cfg.wadsets[i];
		if (ws.name === undefined)    ws.name = ws.id;
		if (ws.enabled === undefined) ws.enabled = true;
		if (ws.modes === undefined)   ws.modes = "solo, coop, deathmatch, altdeath";

		// Validate WAD files once, here. A set whose files aren't installed is
		// hidden from the player's menu (sd_list_wadsets), but we log it so the
		// sysop knows a configured set is unusable.
		ws.present = sd_wadset_files_present(cfg, ws);
		if (!ws.present && ws.enabled !== false && ws.enabled !== "false") {
			log(LOG_WARNING, "syncdoom: WAD set '" + ws.id + "' (" + ws.name
			    + ") hidden: missing file(s) in " + sd_wad_dir(cfg));
		}
	}
	return cfg;
}

// Absolute WAD directory, from [wads] dir (blank = the door dir).
function sd_wad_dir(cfg)
{
	return gl.resolve_dir(SD_DIR, cfg.wads.dir, "");
}

// The lobby attract-art files a sysop dropped in [lobby] art_dir (blank = <door>/art),
// or []. A sysop drops full-screen DOOM ANSI (*.ans/*.asc) there; nothing ships in it,
// so the attract is silent until they do. (Don't redistribute copyrighted art.)
function sd_attract_files(cfg)
{
	return gl.attract_files(SD_DIR, cfg.lobby && cfg.lobby.art_dir);
}

// Name the door gives a music lump's rendered track, less the "_v<n>.ogg":
// "d_<FNV-1a hash of the lump>" (i_termmusic.c, I_Term_RegisterSong).
function sd_track_name(data)
{
	var h = 0x811c9dc5;
	var i;
	for (i = 0; i < data.length; i++) {
		h = (h ^ (data.charCodeAt(i) & 0xff)) >>> 0;
		h = (h * 0x193 + ((h << 24) >>> 0)) >>> 0;   // h *= 0x01000193, in 32 bits
	}
	return "d_" + ("0000000" + h.toString(16)).slice(-8);
}

// Contents of the first of the named lumps that a WAD file has, or null. As in
// the door, a lump that is in the WAD more than once is the last one.
function sd_wad_lump(path, names)
{
	var f = new File(path);
	if (!f.open("rb"))
		return null;
	var data = null;
	if (/^[IP]WAD$/.test(f.read(4))) {
		var count = f.readBin(4);
		f.position = f.readBin(4);
		var dir = f.read(count * 16);          // offset, size, name[8]
		var found = {};
		var i, n;
		for (i = 0; i * 16 + 16 <= dir.length; i++) {
			n = dir.substr(i * 16 + 8, 8).replace(/\0[\s\S]*$/, "").toUpperCase();
			if (names.indexOf(n) >= 0)
				found[n] = f_le32(dir, i * 16);
		}
		for (i = 0; i < names.length && data === null; i++) {
			if (found[names[i]]) {
				f.position = found[names[i]].offset;
				data = f.read(found[names[i]].size);
			}
		}
	}
	f.close();
	return data;

	function f_le32(s, at)
	{
		function le32(p) {
			return (s.charCodeAt(p) & 0xff) + (s.charCodeAt(p + 1) & 0xff) * 0x100
			    + (s.charCodeAt(p + 2) & 0xff) * 0x10000 + (s.charCodeAt(p + 3) & 0xff) * 0x1000000;
		}
		return { offset: le32(at), size: le32(at + 4) };
	}
}

// Default lobby music: a track the door has already rendered from an installed
// WAD (it keeps them in data/syncdoom/audio). First choice is the first level's
// music, of the default WAD set if possible; failing that, any track. Undefined
// until the door has rendered one.
function sd_auto_music(cfg)
{
	var tracks = gl.matching_files(system.data_dir + "syncdoom/audio", /^d_[0-9a-f]{8}_v\d+\.ogg$/i);
	if (!tracks.length)
		return undefined;
	var sets = sd_list_wadsets(cfg);
	var dflt = sd_find_wadset(cfg, cfg.wads.default);
	if (sets.indexOf(dflt) >= 0)
		sets.unshift(dflt);
	var tried = {};
	var i, j;
	for (i = 0; i < sets.length; i++) {
		var wad = sd_wad_path(sd_wad_dir(cfg), sets[i].iwad);
		if (tried[wad])
			continue;
		tried[wad] = true;
		var lump = sd_wad_lump(wad, ["D_E1M1", "D_RUNNIN"]);
		if (!lump)
			continue;
		var name = sd_track_name(lump);
		for (j = tracks.length - 1; j >= 0; j--)
			if (file_getname(tracks[j]).toLowerCase().indexOf(name) == 0)
				return tracks[j];
	}
	return tracks[random(tracks.length)];
}

// Does a wadset offer the given mode ("solo"/"coop"/"deathmatch"/"altdeath")?
function sd_wadset_has_mode(ws, mode)
{
	var list = String(ws.modes).toLowerCase().split(",");
	var i;
	for (i = 0; i < list.length; i++)
		if (gl.trim(list[i]) == mode)
			return true;
	return false;
}

// Enabled wadsets that offer 'mode' (or all enabled if mode is undefined).
function sd_list_wadsets(cfg, mode)
{
	var out = [];
	var i;
	for (i = 0; i < cfg.wadsets.length; i++) {
		var ws = cfg.wadsets[i];
		if (ws.enabled === false || ws.enabled === "false")
			continue;
		if (ws.present === false)        // files not installed -- hidden
			continue;
		if (mode && !sd_wadset_has_mode(ws, mode))
			continue;
		out.push(ws);
	}
	return out;
}

function sd_find_wadset(cfg, id)
{
	var i;
	for (i = 0; i < cfg.wadsets.length; i++)
		if (cfg.wadsets[i].id == id)
			return cfg.wadsets[i];
	return null;
}

// Convert a map label ("MAP07", "E5M1") to -warp args (["-warp","7"] etc.).
function sd_warp_args(map)
{
	if (!map)
		return [];
	map = String(map).toUpperCase();
	var m = map.match(/^MAP(\d+)$/);
	if (m)
		return ["-warp", String(parseInt(m[1], 10))];
	m = map.match(/^E(\d+)M(\d+)$/);
	if (m)
		return ["-warp", String(parseInt(m[1], 10)), String(parseInt(m[2], 10))];
	return [];
}

// Build the doomgeneric WAD args (absolute paths) for a wadset:
//   -iwad <dir>/<iwad> [-file <dir>/<p1> <dir>/<p2> ...] [-warp ...]
function sd_wadset_args(cfg, ws)
{
	var dir = sd_wad_dir(cfg);
	var args = ["-iwad", sd_wad_path(dir, ws.iwad)];
	var i;

	// Friendly WAD-set name for the door's who's-online status ("playing SyncDOOM:
	// <name> (E1M1)"). Quoted because it usually contains spaces; the door falls
	// back to the -iwad basename when -wadname is absent.
	if (ws.name)
		args.push("-wadname", '"' + String(ws.name).replace(/"/g, "") + '"');

	if (ws.pwad) {
		var list = String(ws.pwad).split(",");
		args.push("-file");
		for (i = 0; i < list.length; i++) {
			var name = gl.trim(list[i]);
			if (name.length)
				args.push(sd_wad_path(dir, name));
		}
	}
	if (ws.merge) {
		var ml = String(ws.merge).split(",");
		for (i = 0; i < ml.length; i++) {
			var mn = gl.trim(ml[i]);
			if (mn.length) {
				args.push("-merge");
				args.push(sd_wad_path(dir, mn));
			}
		}
	}
	if (ws.deh) {
		var dl = String(ws.deh).split(",");
		args.push("-deh");
		for (i = 0; i < dl.length; i++) {
			var dn = gl.trim(dl[i]);
			if (dn.length)
				args.push(sd_wad_path(dir, dn));
		}
	}
	var warp = sd_warp_args(ws.map);
	for (i = 0; i < warp.length; i++)
		args.push(warp[i]);

	return args;
}

// Case-insensitive real on-disk path of a WAD <name> in <dir>. Synchronet's
// file_getcase() returns the actual path, correcting case on a case-sensitive
// (Linux) filesystem -- DOS/Windows WADs are commonly UPPER-case (DOOM2.WAD), so a
// configured "doom2.wad" still resolves. Falls back to the plain join when there's
// no such file (the caller then treats it as absent).
function sd_wad_path(dir, name)
{
	return file_getcase(dir + name) || (dir + name);
}

// Are all of a wadset's WAD files actually present in the WAD dir? (Join must
// verify the local copy matches before connecting.)
function sd_wadset_files_present(cfg, ws)
{
	var dir = sd_wad_dir(cfg);
	if (!file_exists(sd_wad_path(dir, ws.iwad)))
		return false;
	if (ws.pwad) {
		var list = String(ws.pwad).split(",");
		var i;
		for (i = 0; i < list.length; i++) {
			var name = gl.trim(list[i]);
			if (name.length && !file_exists(sd_wad_path(dir, name)))
				return false;
		}
	}
	if (ws.deh) {
		var dl = String(ws.deh).split(",");
		var j;
		for (j = 0; j < dl.length; j++) {
			var dn = gl.trim(dl[j]);
			if (dn.length && !file_exists(sd_wad_path(dir, dn)))
				return false;
		}
	}
	return true;
}

// A registry stem unique across same-LAN hosts sharing the games dir: <hostid>-<port>,
// hostid = the sanitized local host name (matches the C server's mp_host_id scheme).
function sd_muster_stem(port) {
	var host = String(system.local_host_name || "host").replace(/[^A-Za-z0-9]+/g, "");
	return host + "-" + port;
}

// Write/refresh the lobby-owned "mustering" entry (single writer: the host). `players`
// is the assembled count INCLUDING the host (>=1) so sd_list_games' players<1 filter
// keeps it visible. Re-calling refreshes the heartbeat + player count. Returns the path.
function sd_write_muster(cfg, port, ws, mode, target, players) {
	var maxp = parseInt(ws.maxplayers || cfg.net.max_players, 10) || 4;
	if (maxp > 4) maxp = 4;
	return gl.write_game(SD_GAMES, sd_muster_stem(port), {
		host:       (typeof user != "undefined" && user.alias) ? user.alias : "Someone",
		wadset:     ws.id,
		mode:       mode,
		addr:       gl.advertise_addr(cfg.net) || "127.0.0.1",   // joiners dial this:port
		port:       port,
		target:     target,
		maxplayers: maxp,
		players:    (players > 0) ? players : 1,
		status:     "mustering",
		heartbeat:  time()
	});
}

// Assembled count for a mustering entry = registered waiters + 1 (the host).
function sd_muster_players(entryPath) {
	return gl.list_waiters(entryPath).length + 1;
}

// ---------------------------------------------------------------------------
// Game registry (discovery) -- read-only here; the dedicated server is the
// single writer of its own entry.
// ---------------------------------------------------------------------------

// Live, joinable games. The shared gl.list_games() reads data/syncdoom/games/*.ini
// and applies staleness/reaping (a missing heartbeat falls back to the file mtime).
// On top of that we apply DOOM's joinability rules: an entry must carry a port, and
// an empty match (players < 1 -- everyone left, or it hasn't been joined yet; the
// dedicated server is already counting down its idle-timeout to self-quit) is hidden
// so it doesn't linger in the Join menu. (players is written by the server each
// heartbeat as NET_SV_ConnectedClients().)
function sd_list_games(cfg)
{
	var all = gl.list_games(SD_GAMES, cfg.net.stale), out = [], i;
	for (i = 0; i < all.length; i++) {
		var g = all[i];
		if (g.port === undefined)
			continue;
		if (parseInt(g.players, 10) < 1)
			continue;
		out.push(g);
	}
	return out;
}

// ---------------------------------------------------------------------------
// Activity feed (door-written events.jsonl)
// ---------------------------------------------------------------------------

// One-line description of an event for the lobby, or null to hide it (the debug
// 'start'/'end' records and player 'death's -- the matching 'frag' already shows).
function sd_event_text(e)
{
	// The door stamps every frag/level/death with the map it happened on; say so,
	// since "X was killed" on repeat tells the reader nothing. Guarded: a record
	// written before the door recorded maps has no e.map, and " on undefined" is
	// worse than saying nothing.
	var on = e.map ? " on " + e.map : "";

	switch (e.type) {
		case "frag":
			return e.killer + " fragged " + e.victim + on;
		case "level":
			return e.user + " cleared " + e.map + " in " + gl.mmss(e.secs);
		case "death":
			if (e.cause == "player")  return null;
			if (e.cause == "suicide") return e.user + " blew themselves up" + on;
			if (e.cause == "monster") return e.user + " was killed" + on;
			return e.user + " died" + on;     // environment
	}
	return null;
}

// Up to `max` recent *displayable* event objects (most recent first) -- i.e. the
// ones sd_event_text() renders (frags / level clears / non-player deaths). Reads an
// oversampled window from the shared gl.read_events() so the non-displayable events
// interleaved in the tail don't shrink the result below `max`.
function sd_recent_events(max, max_age)
{
	return gl.recent_events(SD_EVENTS, max, sd_event_text, max_age);
}

// ---------------------------------------------------------------------------
// Live lobby panel (who's online + recent activity)
// ---------------------------------------------------------------------------

// Build the bottom-of-lobby panel's cells via the shared composer: live nodes
// (SyncDOOM players first) then recent activity, padded to a minimum height.
// The lobby.js draw loop bottom-anchors these. Returns { cells, cw }.
function sd_panel_cells(cols, max_age, max_rows)
{
	max_rows = (max_rows > 0) ? max_rows : 6;
	return gl.panel_cells(cols, "SyncDOOM", sd_recent_events(max_rows, max_age), sd_event_text, max_rows);
}
