// lobby.js -- Synchronet lobby frontend for the syncdoom door (optional).
//
// The xtrn entry point: presents the pre-game lobby and spawns the syncdoom C
// binary (located via js.exec_dir, in this same directory) to play. The door
// runs standalone without this lobby; it's the optional menu that adds Browse/
// Create/co-op. The model layer is in syncdoom_lib.js. SpiderMonkey
// 1.8.5-compatible (no modern ES).
//
// Join registry-discovered games, create a multi-player game, single-player,
// or (sysop opt-in) join an external server by address.
//
// Copyright(C) 2026 Rob Swindell / syncdoom. GPL-2.0.

load(js.exec_dir + "syncdoom_lib.js");

var cfg = sd_load_config();

// Lightbar over the @BAR regions of lobby.msg (art without them: plain hot-keys)
var sd_bar = new (load({}, "menubar.js").MenuBar)();

var sd_music = gl.lobby_music(SD_DIR, cfg, function () { return sd_auto_music(cfg); });

// ---------------------------------------------------------------------------
// Launch helpers
// ---------------------------------------------------------------------------

// EX_NODISPLAY is the bbs.exec() spelling of the door's own XTRN_NODISPLAY xtrn
// setting: CREATE_NO_WINDOW on Windows, so a lobby-launched session pops up no
// console window on the BBS machine (no-op on *nix). Default on -- the door's
// diagnostics go to data/syncdoom/syncdoom_n<node>.log, not that console.
function sd_display_flags()
{
	return (cfg.lobby.nodisplay === false || cfg.lobby.nodisplay === "false")
	    ? 0 : EX_NODISPLAY;
}

// Build and run the door for a play session. 'connect' is "host:port" to join
// (or null for single-player); extra is an array of extra flags and ws is the
// picked WAD set. bbs.cmdstr() expands the % specifiers before exec.
function sd_play(connect, extra, ws)
{
	var wsargs = sd_wadset_args(cfg, ws);

	// The Terminal Server logs "Executing external program: SyncDOOM" when it
	// spawns the lobby, but the WAD set is picked in here -- so the node log
	// would otherwise never say what was actually played. Same "X-" code as the
	// server's own line, so one grep finds both.
	bbs.logline("X-", "Playing DOOM WAD set: " + ws.name);

	// %H/%T = socket/time; %a = the alias, *lowercase* so cmdstr quotes
	// it when it contains a space -- which routes external() through the shell
	// (it sees the quote) so a multi-word alias survives as one argument. No -l:
	// the door auto-detects the screen size (live probe, then terminal.ini, which
	// it locates via the $SBBSNODE env var Synchronet sets -- no drop file needed).
	// -home gives the door a per-user writable sandbox for its config + saved
	// games (the door mkpath()s and chdir()s into it, so saves land in
	// <home>/.savegame/). Synchronet auto-cleans data/user/####/ when a user is
	// removed, so per-user door data belongs there -- data/user/####/doom/.
	// Without -home the door falls back to its launch cwd (the read-only install
	// dir) and the first save aborts the door with an I_Error.
	var home = system.data_dir + "user/" + format("%04u", user.number) + "/doom/";
	var cmd = SD_BINARY + " -s%H -t%T -name %a -home " + home
	        + ' -eventlog "' + system.data_dir + 'syncdoom/events.jsonl"';
	if (connect)
		cmd += " -connect " + connect;
	var i;
	for (i = 0; i < extra.length; i++)
		cmd += " " + extra[i];
	for (i = 0; i < wsargs.length; i++)
		cmd += " " + wsargs[i];

	sd_music.stop();
	bbs.exec(bbs.cmdstr(cmd), EX_NATIVE | EX_BIN | sd_display_flags(), SD_DIR);

	// The door writes frames straight to the socket, bypassing Synchronet's
	// console line counter. That leaves the counter stale, so the next screen
	// (the menu redraw) thinks the page is full and fires an errant [Hit a key]
	// pause -- invisible under JXL (the full-screen image covers it) but plainly
	// visible in sixel mode. Reset the counter so the menu paints cleanly.
	console.line_counter = 0;
}

// Address resolution is shared with SyncDuke via game_lobby.js -- all take cfg.net:
//   gl.advertise_addr(net)        -- the address peers on other hosts dial ("" = none)
//   gl.bind_addr(net)             -- the local interface the server listens on
//   gl.creator_connect_host(net)  -- the address the creator dials its own server at
//                                    (127.0.0.1 for a wildcard/unset bind)

// Spawn a detached dedicated server for a match on the given port (returns
// immediately; runs headless until the match empties). Uses -spawnserver so it
// survives this session. The server owns the match size (connect order doesn't
// matter) and writes the registry entry the lobby discovers -- so we hand it the
// games dir (the C door isn't Synchronet-aware) plus the match metadata. %A is
// the auto-quoted alias. When `register === false` (the muster path) the server is
// spawned WITHOUT -gamesdir, so it writes no registry entry -- the lobby owns
// discovery via its own mustering entry instead.
function sd_spawn_server(port, maxplayers, ws, mode, register)
{
	var cmd = SD_BINARY + " -spawnserver -port " + port
	    + " -maxplayers " + maxplayers
	    + " -host %a"                     // lowercase: quoted if it has a space
	    + " -wadset " + ws.id
	    + " -gamemode " + mode;
	if (register !== false)               // omit -gamesdir on the muster path
		cmd += " -gamesdir " + SD_GAMES;

	// advertise = the address joiners on OTHER hosts dial (recorded in the shared
	// browse registry); bind = the local interface the server listens on. They're
	// independent. Both blank -> server defaults to loopback (same-host only).
	// For cross-host play set BOTH: bind (0.0.0.0, or this host's LAN IP) so the
	// socket accepts off-box, and advertise (LAN IP / public name) so the registry
	// tells joiners where to dial. Per-host [net:<hostname>] overlays apply to each.
	var adv = gl.advertise_addr(cfg.net);
	if (adv)
		cmd += " -advertise " + adv;
	// bind defaults to the advertise address: if the sysop said "peers reach me at
	// X" (advertise) but didn't say where to listen (bind), listen on X. An explicit
	// [net] bind always wins -- needed when advertise is a public/NAT name this host
	// can't bind directly (set bind to 0.0.0.0 or the local LAN IP), or to widen to
	// all interfaces. Both blank -> the server's own 127.0.0.1 (same-host) default.
	var bind = gl.bind_addr(cfg.net) || adv;
	if (bind)
		cmd += " -bindaddr " + bind;

	bbs.exec(bbs.cmdstr(cmd), EX_NATIVE | sd_display_flags(), SD_DIR);
}

// ---------------------------------------------------------------------------
// Pickers
// ---------------------------------------------------------------------------

// Show a WAD set's pre-launch caveat (the [wadset:*] `note`), if any, and wait
// for a keypress so the player sees it before the door launches.
function sd_show_note(ws)
{
	if (!ws || !ws.note)
		return;
	console.print("\r\n\1h\1y" + ws.name + ":\1n \1w" + ws.note + "\1n\r\n");
	console.pause();
}

// Display any "<wadname>.msg" file sitting beside a WAD in the set (a long-form
// companion to a `note` -- e.g. a map pack's readme/intro). Shown a page at a
// time, with a pause, before the door launches. Checks the set's IWAD, PWADs,
// and merge WADs (each "foo.wad" -> "foo.msg" in the WAD dir), each at most once.
function sd_show_wad_msgs(cfg, ws)
{
	if (!ws)
		return;
	var dir = sd_wad_dir(cfg);
	var wads = [];
	if (ws.iwad)
		wads.push(ws.iwad);
	var fields = [ws.pwad, ws.merge];
	var f, i;
	for (f = 0; f < fields.length; f++) {
		if (!fields[f])
			continue;
		var list = String(fields[f]).split(",");
		for (i = 0; i < list.length; i++) {
			var n = gl.trim(list[i]);
			if (n.length)
				wads.push(n);
		}
	}

	var seen = {};
	for (i = 0; i < wads.length; i++) {
		var dot = wads[i].lastIndexOf(".");
		var base = (dot > 0) ? wads[i].substr(0, dot) : wads[i];
		var path = dir + base + ".msg";
		var key = path.toLowerCase();
		if (seen[key])
			continue;
		seen[key] = true;
		if (file_exists(path)) {
			console.clear();
			console.printfile(path);      // auto-pause when a page fills
			console.pause();
		}
	}
}

// Present the WAD-set picker for 'mode' (or all). Returns a wadset or null.
function sd_pick_wadset(mode)
{
	var list = sd_list_wadsets(cfg, mode);
	if (!list.length) {
		console.print("\r\nNo WAD sets are configured.\r\n");
		console.pause();
		return null;
	}
	var ws;
	if (list.length == 1) {
		ws = list[0];                 // only one choice -- don't prompt
	} else {
		// uselect(): arrow/number-navigable picker. Items are 0-based; the final
		// uselect(n) call displays the menu, pre-selecting item n -- the [wads]
		// `default` set when configured -- and returns the chosen index, or <0 if
		// the user backs out. The list only holds sets whose files are installed
		// (sd_list_wadsets filters on ws.present), so no per-pick presence check.
		var i;
		var def = 0;
		// Fit each item to the real terminal width. uselect frames a line as
		// "->(N) <label> <-", so reserve ~10 cols for that decoration. Show
		// "name -- desc" only when the whole thing fits; otherwise just the name
		// (a half-truncated description reads worse than none). Hard-trim only if
		// even the name alone overflows.
		var avail = (console.screen_columns || 80) - 10;
		for (i = 0; i < list.length; i++) {
			var label = list[i].name;
			if (list[i].desc) {
				var full = label + " - " + list[i].desc;
				if (full.length <= avail)
					label = full;
			}
			if (label.length > avail)
				label = gl.trim(label.substr(0, avail - 3)) + "...";
			console.uselect(i, "WAD set", label);
			if (cfg.wads.default && list[i].id == cfg.wads.default)
				def = i;
		}
		var sel = console.uselect(def);
		if (sel < 0)
			return null;
		ws = list[sel];
	}
	sd_show_note(ws);
	sd_show_wad_msgs(cfg, ws);
	return ws;
}

// Present the game-mode picker. Returns the mode id ("coop"/"deathmatch"/
// "altdeath") or null. Deathmatch & altdeath reach Doom as -deathmatch /
// -altdeath on the *controller's* (creator's) command line; joiners inherit the
// mode from the server, and the dedicated server records it for the browse list.
function sd_pick_gamemode()
{
	var modes = [
		{ id: "coop",       name: "Co-op  (team vs. monsters)" },
		{ id: "deathmatch", name: "Deathmatch" },
		{ id: "altdeath",   name: "Deathmatch 2.0  (weapons & items respawn)" }
	];
	var i;
	for (i = 0; i < modes.length; i++)
		console.uselect(i, "Game mode", modes[i].name);
	var sel = console.uselect();
	if (sel < 0)
		return null;
	return modes[sel].id;
}

// Resolve the default skill (1-5) the Create prompt should start on: the wadset's
// own [wadset:*] skill if set, else the [net] skill house default, else 3 (Hurt
// Me Plenty -- Doom's own default). Clamped to the valid 1-5 range.
function sd_default_skill(ws)
{
	var s = (ws && ws.skill !== undefined && ws.skill !== "") ? parseInt(ws.skill, 10)
	      : parseInt(cfg.net.skill, 10);
	if (isNaN(s) || s < 1) s = 3;
	if (s > 5)             s = 5;
	return s;
}

// Prompt for the match skill level. Returns 1-5, or null to abort. Each item's
// uselect value is the Doom skill number, and the execute call's argument is the
// default-highlighted value (Enter selects it) -- so `def` (wadset/[net]) is the
// initial choice. Doom takes the skill on the *controller's* (creator's) command
// line as -skill N; joiners inherit it through the netgame, like the DM flags.
function sd_pick_skill(def)
{
	var names = [
		"I'm Too Young To Die",
		"Hey, Not Too Rough",
		"Hurt Me Plenty",
		"Ultra-Violence",
		"Nightmare!"
	];
	var i;
	for (i = 0; i < names.length; i++)
		console.uselect(i + 1, "Skill level", names[i]);
	var sel = console.uselect(def);       // execute, default-highlighting `def`
	if (sel < 0)                          // Q / Ctrl-C -> abort the create
		return null;
	return sel;
}

// ---------------------------------------------------------------------------
// Menu actions
// ---------------------------------------------------------------------------

function sd_solo()
{
	var ws = sd_pick_wadset("solo");
	if (ws)
		sd_play(null, [], ws);
}

function sd_mode_label(mode)
{
	if (mode == "deathmatch") return "deathmatch";
	if (mode == "altdeath")   return "deathmatch (altdeath)";
	return "co-op";
}

// Ask (up front, BEFORE the server is spawned) whether to page the available
// players. Returns the node list to page, or [] if none/declined. The prompt is
// deliberately kept out of the spawn->connect window: a blocking prompt there
// would let a Browse-joiner connect first and steal the host (controller) slot.
function sd_prompt_page_players()
{
	var targets = gl.page_targets(gl.door_ars(SD_DIR));
	if (!targets.length)
		return [];
	if (!console.yesno("\r\nPage " + targets.length + " active node"
	    + (targets.length == 1 ? "" : "s") + " to join"))
		return [];
	return targets;
}

// Deliver the join invitation to the chosen nodes -- fast and non-interactive,
// so it's safe to call in the spawn->connect window. Uses the sysop-configurable
// NodeMsgFmt header (text.dat) so it looks like any other inter-node message.
function sd_send_pages(targets, mode)
{
	if (!targets || !targets.length)
		return;
	var who = (typeof user != "undefined" && user.alias) ? user.alias : "Someone";
	var body = "started a SyncDOOM " + sd_mode_label(mode)
	    + " game; run SyncDOOM to join.";
	var paged = gl.send_pages(targets, who, body);   // shared NodeMsgFmt delivery
	console.print("\r\n\1n\1cPaged \1h" + paged + "\1n\1c node"
	    + (paged == 1 ? "" : "s") + ".\1n\r\n");
}

// Fire the match: spawn the (unregistered) server sized to the assembled count K,
// signal go, and launch the creator's own client FIRST so it's the netgame controller
// (its -skill/-deathmatch define the match). `entry` is the mustering-entry path.
function sd_muster_go(entry, port, ws, mode, skill, K) {
	sd_spawn_server(port, K, ws, mode, false);   // no -gamesdir: lobby owns discovery
	mswait(500);                                 // let it bind before we connect
	// The address JOINERS dial: the advertised (cross-host) address, else loopback.
	// NOT creator_connect_host -- that's the creator's OWN loopback (used for our own
	// client below); a joiner on another host must dial the advertised address.
	var pubaddr = (gl.advertise_addr(cfg.net) ? gl.advertise_addr(cfg.net) : "127.0.0.1") + ":" + port;
	gl.write_go(entry, pubaddr);
	gl.remove_game(entry);                       // no longer joinable via Browse
	console.beep();
	var extra = ["-players", String(K), "-skill", String(skill), "-mustered"];
	if (mode == "deathmatch")
		extra.push("-deathmatch");
	else if (mode == "altdeath")
		extra.push("-altdeath");
	try {
		sd_play(gl.creator_connect_host(cfg.net) + ":" + port, extra, ws);
	} finally {
		gl.clear_muster(entry);                  // sweep .go + any leftover .wait.*
	}
}

// The host's JS waiting room: heartbeat the mustering entry, show who's assembled,
// and wait for the target (auto) or a manual Start (S, >=2). Returns "started" (a
// match was launched via sd_muster_go) or "cancel" (Q / hangup). Mirrors SyncDuke's
// sd_wait_room machinery (nodesync / Ctrl-P / panel / beep).
function sd_muster_host(entry, port, ws, mode, skill, target) {
	var mynode = bbs.node_num;
	var lastbeat = time();
	var lastcount = 1;                           // host alone
	var oldctrl = console.ctrlkey_passthru;
	console.ctrlkey_passthru = -1;
	console.ctrlkey_passthru = "-P";
	console.ctrlkey_passthru &= ~(1 << 27);      // ...and ESC, so arrow keys are translated
	var bar = new (load({}, "menubar.js").MenuBar)();   // lightbar: Start / Page / Cancel
	sd_panel_rows_prev = -1;
	console.line_counter = 0;                    // the create prompts ran up the pager;
	                                             // reset so the room's first draw doesn't
	                                             // fire a gratuitous [Hit a key] pause
	var bg = function () {
		var K = sd_muster_players(entry);
		console.clear();
		console.print("\1n\1h\1cSyncDOOM \1y-\1n\1h\1c Waiting Room\1n\r\n\r\n");
		console.print(" Hosting \1h\1w" + ws.name + "\1n \1c(" + sd_mode_label(mode)
		    + ")\1n -- assembled \1h\1w" + K + " / " + target + "\1n\r\n");
		var wl = gl.list_waiters(entry), i;
		console.print("   \1n\1h\1w" + user.alias + " \1k\1h(host)\1n\r\n");
		for (i = 0; i < wl.length; i++)
			console.print("   \1n\1w" + (wl[i].alias || ("node " + wl[i].node)) + "\1n\r\n");
		var canstart = K >= 2;   // manual Start is only viable with 2+ assembled
		var canpage = gl.page_targets(gl.door_ars(SD_DIR)).length > 0;
		console.print("\r\n");
		bar.cmd = bar.items[bar.current] ? bar.items[bar.current].cmd : undefined;
		if (canstart)
			bar.item("S", "\1n\1c[S] \1wStart the match now\1n ");
		if (canpage)
			bar.item("P", "\1n\1c[P] \1wPage nodes\1n ");
		bar.item("Q", "\1n\1c[Q] \1wCancel\1n ");
		if (!canstart && !canpage)
			bar.cmd = false;     // Cancel alone: don't make a stray Enter cancel
		bar.show();
	};
	// Reflect the wait in the whole-BBS node list ("waiting for N more players").
	var update_status = function (n) {
		var rem = target - n;
		if (rem < 1) rem = 1;
		presence.set_node_ext_status("waiting for " + rem + " more player" + (rem == 1 ? "" : "s") + " (SyncDOOM)");
	};
	bg();
	update_status(1);
	try {
		while (!js.terminated && bbs.online) {
			var pending = (system.node_list[mynode - 1].misc & (NODE_NMSG | NODE_MSGW)) != 0;
			if (pending) {
				console.clear();
				bbs.nodesync();
				sd_write_muster(cfg, port, ws, mode, target, sd_muster_players(entry));
				lastbeat = time();
				console.pause();
				bg();
				sd_panel_rows_prev = -1;
			} else
				bbs.nodesync();
			if (js.terminated || !bbs.online)
				return "cancel";

			var K = sd_muster_players(entry);
			if (K != lastcount) {                // someone joined/left -> beep on arrival, redraw
				if (K > lastcount)
					console.beep();
				lastcount = K;
				update_status(K);
				bg();
				sd_panel_rows_prev = -1;
			}
			if (K >= target) {                   // target met -> auto start
				sd_muster_go(entry, port, ws, mode, skill, K);
				return "started";
			}
			if (time() - lastbeat >= SD_MUSTER_HEARTBEAT) {
				sd_write_muster(cfg, port, ws, mode, target, K);
				lastbeat = time();
			}
			sd_draw_panel(bg);
			var c = console.inkey(K_UPPER | K_NOECHO, 1000);
			if (!c)
				continue;
			c = bar.handle(c);               // arrows move the lightbar, Enter picks its item
			if (!c)
				continue;
			if (c == "Q")
				return "cancel";
			if (c == "S") {
				var sk = sd_muster_players(entry);
				if (sk >= 2) {
					sd_muster_go(entry, port, ws, mode, skill, sk);
					return "started";
				}
				// else ignore -- need at least 2
			}
			if (c == "P") {
				sd_write_muster(cfg, port, ws, mode, target, sd_muster_players(entry));
				lastbeat = time();
				var targets = sd_prompt_page_players();
				if (targets.length) {           // no pageable nodes / declined -> no empty [Hit a key]
					sd_send_pages(targets, mode);
					console.pause();
				}
				bg();
				sd_panel_rows_prev = -1;
			}
		}
		return "cancel";
	} finally {
		presence.set_node_ext_status("");
		console.ctrlkey_passthru = oldctrl;
	}
}

function sd_create()
{
	var mode = sd_pick_gamemode();
	if (!mode)
		return;
	var ws = sd_pick_wadset(mode);
	if (!ws)
		return;

	// Match size: how many players the game waits for before starting. 1 means
	// start immediately (a solo run, useful for testing); higher waits for that
	// many to join. (A proper waiting room is still TODO -- until then a game
	// of >1 shows a blank screen while it waits for the others.)
	// Player cap: the wadset's maxplayers if set, else [net] max_players, never
	// above Doom's MAXPLAYERS (4) -- the game has only 4 player slots/colors/starts.
	// (NET_MAXPLAYERS is 8, but that's the protocol envelope incl. observers, not
	// the Doom player limit; a 5th player would overrun players[]/playeringame[].)
	var maxp = parseInt(ws.maxplayers || cfg.net.max_players, 10) || 4;
	if (maxp > 4) maxp = 4;
	if (maxp < 1) maxp = 1;
	console.print("\r\nNumber of players (\1h1\1n=start now, up to " + maxp
	    + ", \1hQ\1n=abort) [\1h2\1n]: ");
	var n = console.getnum(maxp);
	if (n < 0)                            // Q / Ctrl-C -> abort the create
		return;
	if (n < 1)                            // bare Enter -> default to 2 players
		n = (maxp >= 2) ? 2 : maxp;

	// Skill level. Like the player count, this is a blocking prompt that MUST be
	// resolved before we spawn the server and connect, or a Browse-joiner could
	// win the controller race while we sit at the prompt. Default from the wadset
	// (or [net]) ini. Lobby-driven matches autostart (-warp), bypassing Doom's
	// own skill menu, so this is where difficulty gets chosen.
	var skill = sd_pick_skill(sd_default_skill(ws));
	if (skill === null)                   // Q / Ctrl-C -> abort the create
		return;

	var port = gl.alloc_port(cfg.net);
	if (port < 0) {
		console.print("\r\n\1h\1rNo free server port available.\1n\r\n");
		console.pause();
		return;
	}

	// n == 1: a solo run (testing) -- spawn + connect immediately, no muster. Keep the
	// mode flag the pre-muster code sent for all n, so a solo deathmatch stays a
	// deathmatch (don't silently downgrade to co-op).
	if (n <= 1) {
		sd_spawn_server(port, 1, ws, mode);
		mswait(500);
		var soloextra = ["-players", "1", "-skill", String(skill), "-mustered"];
		if (mode == "deathmatch")
			soloextra.push("-deathmatch");
		else if (mode == "altdeath")
			soloextra.push("-altdeath");
		sd_play(gl.creator_connect_host(cfg.net) + ":" + port, soloextra, ws);
		return;
	}

	// n > 1: muster. Write the lobby-owned "mustering" entry, page up front, then host
	// the JS waiting room. The server + our client are launched only at "go"
	// (sd_muster_go), so nobody waits at Doom's blank sync screen.
	var page_targets = sd_prompt_page_players();
	var entry = sd_write_muster(cfg, port, ws, mode, n, 1);
	if (!entry) {
		console.print("\r\n\1h\1rCould not create the game (registry write failed).\1n\r\n");
		console.pause();
		return;
	}
	gl.release_create_lock(SD_GAMES);   // game registered/joinable -> free the setup lock
	                                     // (mp_create's finally is the safety net for aborts)
	console.print("\r\n\1h\1gGame created.\1n Entering the waiting room; others use \1hM\1nultiplayer to join.\r\n");
	sd_send_pages(page_targets, mode);

	// clear_muster is idempotent: on "started" sd_muster_go already cleared it; on
	// cancel/hangup or any unexpected throw out of the room, the finally clears it here.
	try {
		sd_muster_host(entry, port, ws, mode, skill, n);
	} finally {
		gl.clear_muster(entry);
	}
}

// Join a muster: drop our waiter marker, then wait in a JS room for the host's "go"
// (we launch our client only then -- deferred connect). `sel` is the chosen mustering
// entry (from sd_list_games). `ws` is the already-resolved/validated wad set. Returns
// after the client exits, or when we leave (Q) / the host cancels.
function sd_muster_join(sel, ws) {
	// Host-qualify our waiter-marker id: node numbers collide across hosts sharing the
	// games dir, so key the marker on <ourhost>-<node>, not the bare node number.
	var joinid = String(system.local_host_name || "host").replace(/[^A-Za-z0-9]+/g, "") + "-" + bbs.node_num;
	if (!gl.write_waiter(sel.file, joinid, (typeof user != "undefined" && user.alias) ? user.alias : "")) {
		console.print("\r\n\1h\1wCouldn't register for that game (already joining?).\1n\r\n");
		console.pause();
		return;
	}
	var mynode = bbs.node_num;
	var oldctrl = console.ctrlkey_passthru;
	console.ctrlkey_passthru = -1;
	console.ctrlkey_passthru = "-P";
	sd_panel_rows_prev = -1;
	console.line_counter = 0;                // the browse prompts ran up the pager;
	                                         // reset so the room's first draw doesn't
	                                         // fire a gratuitous [Hit a key] pause
	var bg = function () {
		console.clear();
		console.print("\1n\1h\1cSyncDOOM \1y-\1n\1h\1c Waiting Room\1n\r\n\r\n");
		console.print(" Joined \1h\1w" + sel.host + "\1n\1c's " + sel.wadset + " ("
		    + sd_mode_label(sel.mode) + ")\1n game.\r\n");
		console.print(" \1h\1yWaiting for the host to start...\1n\r\n");
		console.print("\r\n \1hQ\1n leave\r\n");
	};
	bg();
	presence.set_node_ext_status("waiting for the SyncDOOM host to start");
	try {
		while (!js.terminated && bbs.online) {
			var pending = (system.node_list[mynode - 1].misc & (NODE_NMSG | NODE_MSGW)) != 0;
			if (pending) {
				console.clear();
				bbs.nodesync();
				console.pause();
				bg();
				sd_panel_rows_prev = -1;
			} else
				bbs.nodesync();
			if (js.terminated || !bbs.online) {
				gl.remove_waiter(sel.file, joinid);
				return;
			}
			var addr = gl.read_go(sel.file);
			if (addr !== null) {              // host fired -> launch our client
				console.beep();
				gl.remove_waiter(sel.file, joinid);
				console.ctrlkey_passthru = oldctrl;
				var dial = (addr && addr.length) ? addr : (sel.addr + ":" + sel.port);
				sd_play(dial, ["-mustered"], ws);
				return;
			}
			if (!file_exists(sel.file) && gl.read_go(sel.file) === null) {
				// Entry gone AND still no go -> the host really cancelled. (The re-read
				// of read_go guards a cross-host cache window where the .ini removal is
				// seen before the .go creation; if go appeared, we fall through and the
				// next tick launches.)
				console.print("\r\n\1h\1wThe host cancelled the game.\1n\r\n");
				gl.remove_waiter(sel.file, joinid);
				console.pause();
				return;
			}
			sd_draw_panel(bg);
			var c = console.inkey(K_UPPER | K_NOECHO, 1000);
			if (c == "Q") {
				gl.remove_waiter(sel.file, joinid);
				return;
			}
		}
		gl.remove_waiter(sel.file, joinid);
	} finally {
		presence.set_node_ext_status("");
		console.ctrlkey_passthru = oldctrl;
	}
}

// [M]ultiplayer: run the shared lobby flow (gl.multiplayer_flow) with SyncDOOM's
// callbacks -- list/label the registry, create, join a picked entry, or (sysop
// opt-in) offer an external-by-address join. Replaces the old separate
// [J]oin/[C]reate/[E]xternal menu keys.
function sd_multiplayer()
{
	gl.multiplayer_flow({
		games_dir: SD_GAMES,
		list: function () { return sd_list_games(cfg); },
		label: function (g) {
			return g.host + "'s game (" + g.wadset + ", " + g.mode + ", "
			    + g.players + "/" + g.maxplayers + ")";
		},
		create: sd_create,
		join: sd_join_selected,
		external: sd_mp_external_allowed() ? sd_join_external : null,
		external_label: "Join an external server by address"
	});
}

// Join an already-selected mustering entry (the shared flow's join callback):
// validate its WAD set, show the pre-join note/.msg, then hand off to the
// muster joiner.
function sd_join_selected(sel)
{
	var ws = sd_resolve_wadset(sel);
	if (!ws)
		return;
	sd_show_note(ws);
	sd_show_wad_msgs(cfg, ws);
	sd_muster_join(sel, ws);
}

// External-by-address join is a sysop opt-in ([net] allow_external); the
// [M]ultiplayer menu lists it only when enabled.
function sd_mp_external_allowed()
{
	return cfg.net.allow_external === true || cfg.net.allow_external === "true";
}

// Validate a selected mustering entry before joining: the game must still be
// mustering (not already in progress/gone), and the host's WAD set must
// resolve to an installed set here. Returns the wadset object, or null (having
// already messaged the user) if the selection isn't joinable. Used by
// sd_join_selected (the [M]ultiplayer flow's join callback).
function sd_resolve_wadset(sel)
{
	// A lobby muster is joinable while assembling.
	if (sel.status != "mustering") {
		console.print("\r\n\1h\1rThat game is already in progress; you can't join it.\1n\r\n");
		console.pause();
		return null;
	}

	// Inherit the host's WAD set (look it up by id, then verify it's installed).
	var ws = sd_find_wadset(cfg, sel.wadset);
	if (!ws) {
		console.print("\r\n\1h\1rThis system has no WAD set '" + sel.wadset
		    + "'; can't join.\1n\r\n");
		console.pause();
		return null;
	}
	if (!sd_wadset_files_present(cfg, ws)) {
		console.print("\r\n\1h\1rThe WAD files for '" + ws.name
		    + "' are not installed here.\1n\r\n");
		console.pause();
		return null;
	}
	return ws;
}

// Join an arbitrary server by address (external / cross-system). Manual because
// there's no registry entry to inherit the WAD set from.
function sd_join_external()
{
	console.print("\r\nServer address (\1hhost:port\1n), blank to cancel: ");
	var addr = console.getstr("", 60, K_LINE);
	if (!addr || !gl.trim(addr).length)
		return;
	addr = gl.trim(addr);

	console.print("Select the WAD set this game is using (must match the host):\r\n");
	var ws = sd_pick_wadset();
	if (ws)
		sd_play(addr, [], ws);
}

// Controls reference -- an external, sysop-editable display file (Ctrl-A codes)
// beside the door: edit/translate/retheme controls.msg without touching JS.
// Mirrors the in-game F1 help (m_menu.c M_DrawReadThis1), which has to stay
// C-drawn since it renders into the Doom frame. Shown on demand from the menu --
// NOT auto-printed before a launch, which would delay the co-op creator's
// connect and lose the host/controller race.
function sd_controls()
{
	console.clear();
	// printfile auto-pauses when the page fills -- that IS the "press a key"
	// before we return and the menu redraws over it, so no explicit pause here
	// (which would double up). controls.msg is sized to ~one screen so the pause
	// lands after the last line rather than mid-list.
	console.printfile(SD_DIR + "controls.msg");
}

// ---------------------------------------------------------------------------
// Main menu
// ---------------------------------------------------------------------------

// Full-screen DOOM ANSI attract, shown once on lobby entry. The art is sysop-
// provided (drop *.ans in the [lobby] art_dir); a random one is paged, then any
// key drops into the menu. Silent (and skipped) when no art is installed, or when
// [lobby] attract = false. Tall art (the classic 48-row portraits) pages normally.
function sd_attract()
{
	if (cfg.lobby.attract === false || cfg.lobby.attract === "false")
		return;
	var files = sd_attract_files(cfg);
	if (!files.length)
		return;
	console.clear();
	console.printfile(files[random(files.length)]);   // pages + pauses at EOF
	console.line_counter = 0;                          // clean slate for the menu draw
}

// Recent-activity view: frags, level clears and deaths from the door event log.
function sd_show_activity()
{
	console.clear();
	console.print("\1h\1wSyncDOOM \1y- \1wrecent activity\1n\r\n\r\n");
	var feed = gl.event_feed(SD_EVENTS, gl.activity_max(cfg), sd_event_text, gl.activity_max_age(cfg));
	if (!feed.length)
		console.print("  \1k\1h(nothing yet -- go play a game!)\1n\r\n");
	else {
		var i;
		for (i = 0; i < feed.length; i++)
			console.print("  " + feed[i] + "\r\n");
	}
	console.print("\r\n");
	console.pause();
}

// --- live lobby panel ------------------------------------------------------
// Draw the full lobby art (its bottom rows are left blank for the panel).
function sd_draw_art()
{
	console.clear();
	console.printfile(SD_DIR + "lobby.msg", P_NOPAUSE);
	sd_bar.refresh();
}

// Repaint the live who's-online/activity panel, bottom-anchored and growing
// upward over the art as more nodes appear. Only the panel rows are rewritten
// each tick (no art redraw -> no flicker); when the panel's height changes the
// art is redrawn first so rows it vacated don't keep a stale panel.
var sd_panel_rows_prev = -1;
function sd_draw_panel(bgfn)
{
	var cols = console.screen_columns, rows = console.screen_rows;
	var p = sd_panel_cells(cols, gl.activity_max_age(cfg), gl.panel_rows(cfg));
	var cells = p.cells, nrows = cells.length;   // one full-width cell per row
	if (sd_panel_rows_prev >= 0 && nrows != sd_panel_rows_prev)
		(bgfn || sd_draw_art)();             // height changed -> restore art (or caller's bg) under it
	sd_panel_rows_prev = nrows;
	var top = rows - nrows + 1, r;
	for (r = 0; r < nrows; r++) {
		console.gotoxy(1, top + r);
		console.print("\1n");
		console.cleartoeol();
		console.print(cells[r]);
	}
	console.gotoxy(cols, rows);               // park the cursor in the lower-right corner
}

// Live lobby: refresh the panel ~1/s and return the first valid menu key. The
// blocking getkeys() used in the static menu calls nodesync() for us (telegrams,
// sysop interrupt, forced chat); the poll loop must do it explicitly.
function sd_lobby_wait()
{
	var allowed = "MSLHQ";                    // '?'/Enter -> redraw (handled below)
	var mynode = bbs.node_num;
	// Pass control keys to us so the BBS's built-in Ctrl-T/Ctrl-U/etc. don't draw
	// over the live panel (the poll loop ignores them) -- but keep Ctrl-P with the
	// BBS so node paging still works from the lobby. Restored on exit.
	var oldctrl = console.ctrlkey_passthru;
	console.ctrlkey_passthru = -1;
	console.ctrlkey_passthru = "-P";
	console.ctrlkey_passthru &= ~(1 << 27);   // ...and ESC, so arrow keys are translated
	sd_panel_rows_prev = -1;                  // first draw shouldn't trigger an art redraw
	try {
		while (!js.terminated && bbs.online) {
			// A waiting telegram/short-message prints to the screen, so show it on a
			// cleared screen and pause, then restore the lobby. nodesync() also handles
			// sysop interrupt (-> hangup) and forced local chat.
			var pending = (system.node_list[mynode - 1].misc & (NODE_NMSG | NODE_MSGW)) != 0;
			if (pending) {
				console.clear();
				bbs.nodesync();              // displays the waiting message(s)
				console.pause();
				sd_draw_art();
				sd_panel_rows_prev = -1;
			} else
				bbs.nodesync();              // sync node record / handle interrupt
			if (js.terminated || !bbs.online)
				break;                       // nodesync() may have hung us up
			sd_draw_panel();
			var c = console.inkey(K_UPPER | K_NOECHO, 1000);
			if (!c)
				continue;                    // timeout -> refresh
			c = sd_bar.handle(c);            // arrows move the lightbar, Enter picks its item
			if (!c)
				continue;
			if (c == "\r" || c == "\n" || c == "?") {   // redraw the lobby menu art
				sd_draw_art();
				sd_panel_rows_prev = -1;
				continue;
			}
			if (allowed.indexOf(c) >= 0)
				return c;
			// unmapped key (incl. passed-through Ctrl-keys) -> ignore, keep refreshing
		}
		return "Q";
	} finally {
		console.ctrlkey_passthru = oldctrl;
	}
}

function sd_main()
{
	mkpath(system.data_dir + "syncdoom/");   // door's -eventlog append won't create it
	gl.prune_events(SD_EVENTS, 2000, 1000);   // bound the activity log on entry (rare rewrite)

	// The live who's-online/activity panel is opt-in ([lobby] live = true): it
	// repaints the bottom rows ~1/s, so it suits ANSI terminals only.
	var live = (cfg.lobby
	            && (cfg.lobby.live === true || cfg.lobby.live === "true"));

	gl.enter_sound(SD_DIR, cfg);     // optional one-shot sound on entry (SyncTERM audio)
	sd_attract();                    // optional one-shot DOOM ANSI splash on entry

	while (!js.terminated && bbs.online) {
		var k;
		// The lobby menu is lobby.msg -- DOOM ANSI art (by "cool t" / tdd, converted
		// to Ctrl-A with PabloDraw), its M/P/L/H/Q options remapped to our actions.
		if (live) {
			// The art's bottom blank lines (and rows above, as needed) host the live
			// panel; the panel loop draws the art and polls for a key.
			sd_draw_art();
			sd_music.play();
			k = sd_lobby_wait();
		} else {
			console.clear();
			// The art IS the menu: its option keys are baked into the themeable
			// lobby.msg (M/P/L/H/Q). No hardcoded hint strings here.
			console.printfile(SD_DIR + "lobby.msg", P_NOPAUSE);
			sd_bar.refresh();
			sd_music.play();
			// Pass control keys to us so Ctrl-T/Ctrl-U/etc. don't draw over the art,
			// but keep Ctrl-P with the BBS for node paging. Restore after.
			var oldctrl = console.ctrlkey_passthru;
			console.ctrlkey_passthru = -1;
			console.ctrlkey_passthru = "-P";
			console.ctrlkey_passthru &= ~(1 << 27);   // ...and ESC, so arrow keys are translated
			// CR is in the set so Enter returns (-> no action -> the loop redraws);
			// '?' likewise falls through to a redraw.
			k = sd_bar.getkey("\rMSLH?Q");
			console.ctrlkey_passthru = oldctrl;
		}
		console.clear();                 // wipe the art before the chosen action draws
		if (k == "Q")
			break;
		else if (k == "M")
			sd_multiplayer();
		else if (k == "S")
			sd_solo();
		else if (k == "L")
			sd_show_activity();
		else if (k == "H")
			sd_controls();
		// '?' or Enter: no action -> the loop top redraws lobby.msg
	}
}

try {
	sd_main();
} finally {
	sd_music.done();
}
