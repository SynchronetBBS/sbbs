// Synchronet UTOPIA
// Inspired by the Intellivision game of the same name
// Original code and basic design by Google Gemini

"use strict";

const VERSION = "0.07";

require("sbbsdefs.js", "K_EXTKEYS");

var json_lines = (bbs.mods.json_lines || load(bbs.mods.json_lines = {}, "json_lines.js"));

// --- CONFIG & FILES ---
var settings = {
	intro_msg: js.exec_dir + "intro.msg",
	tick_interval: 0.5,
	font_slot: 250,
	music: "utopia_pirate.ogg",
	music_unrest: "utopia_uprising.ogg",
	music_finale: "utopia_finale.ogg",
	music_unrest_rebels: undefined, // rebel level that starts music_unrest (default: attack threshold)
	music_volume: "-6dB",
	rules_list: []
}

const HELP_FILE = js.exec_dir + "help.msg";
const SYSOP_HELP_FILE = js.exec_dir + "sysop.msg";
// 8x16 CP437 font with the merchant (F1 F2) and pirate (F3 F0) ship glyphs
const FONT_FILE = js.exec_dir + "utopia.f16";
const SAVE_FILE = system.data_dir + format("user/%04u.utopia", user.number);
const MAP_FILE = js.exec_dir + "map.json";
const DEBUG_FILE = js.exec_dir + "debug.json";
const SCORE_FILE = js.exec_dir + "scores.jsonl";

const ITEM_VILLAS   = "V";
const ITEM_HOSPITAL = "H";
const ITEM_FORT     = "F";
const ITEM_CROPS    = "C";
const ITEM_ANIMALS  = "A";
const ITEM_DOCK     = "D";
const ITEM_INDUSTRY = "I";
const ITEM_PTBOAT   = "P";
const ITEM_SCHOOL   = "S";
const ITEM_BRIDGE   = "B";
const ITEM_TRAWLER  = "T";

var rules = {
	name: "Challenging",
	max_turns: 500,
	turn_interval: 4.0,
	round_interval: 10,
	pirate_speed: 0.6,
	merchant_speed: 0.5,
	martial_law_length: 30,

	// Economics
	initial_pop: 5,
	initial_gold: 150,
	initial_food: 100,
	min_pop: 5,
	pop_change_interval: 5,
	pop_max_pct_increase: 3,
	pop_food_consumption_multiplier: 0.20,
	famine_pop_max_pct_decrease: 2,
	industry_pollution_multiple: 0.25,
	animals_pollution_multiple: 0.25,
	boat_pollution_multiple: 0.05,
	crops_pollution_reduction: 0.5,
	pollution_pop_decrease_threshold: 0.5,
	pollution_pop_max_pct_decrease: 2,
	hospital_pop_increase_multiplier: 5.0,
	hospital_pop_max_pct_decrease: 3,
	merchant_spawn_potential: 0.03,
	merchant_gold: 250,
	merchant_turn_gold_value: 1,
	merchant_dock_interval: 10,
	merchant_dock_bonus: 25,
	max_pirates: 3,
	pirate_spawn_potential: 0.02,
	pirate_land_attack_interval: 10,
	pirate_land_attack_damage: 50,
	pirate_sea_attack_damage: 50,
	pirate_gold: 125,
	pirate_escape_penalty_multiplier: 0.5,
	pirate_max_pursuit_dist: 20,
	trawler_max_pursuit_dist: 10, // pursuing fish
	fish_pool_min: 6,
	fish_pool_max: 12,
	fish_avg_school: 25,
	fish_food_value: 6,
	fish_gold_value: 1.5,
	fish_move_potential: 0.4,
	fish_catch_potential: 0.2,
	fish_catch_max: 5,
	fish_spawn_potential: 0.5,
	fish_respawn_potential: 0.02,
	fish_school_potential: 0.3,
	fish_birth_potential: 0.03,
	fish_death_potential: 0.02,
	rain_gold_value: 1,
	demo_base_cost: 5,
	demo_rebel_multiplier: 0.5,
	demo_item_cost_multiplier: 0.5,
	ptboat_max_pursuit_dist: 20,
	ptboat_sink_pirate_potential: 0.9,
	pirate_merchant_plunder_multiplier: 0.5,
	sunk_pirate_reward_multiplier: 0.5,
	// (per-round)
	industry_income_multiple: 4,
	pop_tax_multiple: 0.10,
	land_tax_multiple: 0.15,
	rebel_education_multiplier: 2,
	rebel_starvation_increase: 10,
	rebel_underhoused_increase: 10,
	rebel_undereducated_increase: 7,
	unhealthy_pop_decrease_threshold: 25,
	hospital_support_pop: 300,
	// (per-turn)
	rebel_decrement_potential: 0.1,
	rebel_increase_potential: 0.08,
	rebel_mutiny_threshold: 50,
	rebel_attack_threshold: 40,
	rebel_attack_damage: 50,
	martial_law_rebel_decrease: 2,

	// Weather
	rain_speed: 1.3,
	rain_healing: 20,
	rain_potential: 0.05,
	storm_speed: 1.5,
	storm_potential: 0.005,
	storm_damage: 10,
	wave_potential: 0.10,
	wave_min_width: 7,
	wave_increase_potential: 0.3,
	wave_decrease_potential: 0.3,

	item: {
		"C": { cost:  5, max_damage: 100, tax:  0.10, food_turn: 0.90, food_round: 1,   land: true,  sea: false },
		"A": { cost: 20, max_damage: 500, tax:  0.10, food_turn: 0.10, food_round: 4,   land: true,  sea: false },
		"T": { cost: 25, max_damage: 200, tax:  0.25, food_turn: 0.10, food_round: 4,   land: false, sea: true  },
		"P": { cost:100, max_damage: 300, tax: -0.75,                                   land: false, sea: true  },
		"V": { cost: 50, max_damage: 300, tax:  0.25, cap: 50,                          land: true,  sea: false },
		"D": { cost: 75, max_damage: 350, tax:  1.00, cap: 2,                           land: true,  sea: false },
		"I": { cost: 75, max_damage: 350, tax:  1.00, cap: 1,                           land: true,  sea: false },
		"B": { cost: 50, max_damage: 400, tax: -1.00,                                   land: true,  sea: true  },
		"S": { cost: 75, max_damage: 350, tax: -2.50, edu: 150,                         land: true,  sea: false },
		"H": { cost:100, max_damage: 400, tax: -3.00, cap: 3,                           land: true,  sea: false },
		"F": { cost:150, max_damage: 500, tax: -5.00, cap: 10, edu: 15,                 land: true,  sea: false },
	}
}

// Map glyphs: [CP437 character, utopia.f16 character]
// utopia.f16 redraws codes that only the game screen's map uses, so the font
// is active only while the game screen is displayed. Codes that more than one
// map glyph shares in CP437 get a code of their own in the font.
const GLYPHS = {
	crops:         ["\xB1", "\xB1"],
	crops_dying:   ["\xB0", "\xA0"],
	animals:       ["\xB1", "\xE0"],
	trawler:       ["\x1E", "\x1E"],
	ptboat:        ["\x1E", "\xE2"],
	villas:        ["\xF6", "\xF6"],
	dock:          ["\xDB", "\xDB"],
	bridge:        ["\xCE", "\xCE"],
	industry:      ["\xDB", "\xE1"],
	school:        ["\x15", "\x15"],
	hospital:      ["\xD8", "\xD8"],
	fort:          ["\xE3", "\xE3"],
	water:         [" ",    " "   ],
	wave:          ["~",    "\xEA"],
	land:          [" ",    " "   ],
	land_n:        ["\xDF", "\xDF"],
	land_s:        ["\xDC", "\xDC"],
	land_e:        ["\xDE", "\xDE"],
	land_w:        ["\xDD", "\xDD"],
	// Rounded coast, chosen by which neighbors are water (see landChar())
	land_ne:       [" ",    "\xB3"],
	land_nw:       [" ",    "\xB4"],
	land_se:       [" ",    "\xB5"],
	land_sw:       [" ",    "\xB6"],
	land_cap_n:    [" ",    "\xB7"],
	land_cap_s:    [" ",    "\xB8"],
	land_cap_e:    [" ",    "\xBD"],
	land_cap_w:    [" ",    "\xBE"],
	land_islet:    [" ",    "\xBF"],
	land_n_e:      ["\xDF", "\xC0"],
	land_n_w:      ["\xDF", "\xC1"],
	land_n_ew:     ["\xDF", "\xC2"],
	land_s_e:      ["\xDC", "\xC3"],
	land_s_w:      ["\xDC", "\xC4"],
	land_s_ew:     ["\xDC", "\xC5"],
	land_e_n:      ["\xDE", "\xC6"],
	land_e_s:      ["\xDE", "\xC7"],
	land_e_ns:     ["\xDE", "\xCF"],
	land_w_n:      ["\xDD", "\xD0"],
	land_w_s:      ["\xDD", "\xD1"],
	land_w_ns:     ["\xDD", "\xD2"],
	land_shore_n:  [" ",    "\xB2"],
	land_shore_s:  [" ",    "\xD3"],
	land_shore_e:  [" ",    "\xD4"],
	land_shore_w:  [" ",    "\xD5"],
	land_shore_ns: [" ",    "\xD6"],
	land_shore_ew: [" ",    "\xD7"],
	land_inner_ne: [" ",    "\xD9"],
	land_inner_nw: [" ",    "\xDA"],
	land_inner_se: [" ",    "\xEB"],
	land_inner_sw: [" ",    "\xEC"],
	land_step_n_e: [" ",    "\xED"],
	land_step_n_w: [" ",    "\xEE"],
	land_step_s_e: [" ",    "\xEF"],
	land_step_s_w: [" ",    "\xF4"],
	land_step_e_n: [" ",    "\xF5"],
	land_step_e_s: [" ",    "\xF7"],
	land_step_w_n: [" ",    "\xF8"],
	land_step_w_s: [" ",    "\xFB"],
	rocks:         ["\xB0", "\xB0"],
	pirate:        ["\xF3", "\xF3"],
	pirate_tail:   ["\xF0", "\xF0"],
	merchant:      ["\xF2", "\xF2"],
	merchant_tail: ["\xF1", "\xF1"],
	fish:          ["\xFA", "\xFA"],
	fish_school:   ["\xF9", "\xF9"],
	fish_e:        ["\xFA", "\x1D"],	// facing east
	fish_school_e: ["\xF9", "\x1F"],
	cloud:         ["\xB1", "\xE4"],
	cloud_w:       ["\xB1", "\x17"],	// the font's cloud has rounded ends
	cloud_e:       ["\xB1", "\x1C"],
	rain1:         ["\xB0", "\xE5"],
	rain2:         ["\xB2", "\xE6"],
	storm:         ["\xDB", "\xDB"],
	storm_light:   ["\xB1", "\xB1"],
	storm_dense:   ["\xB2", "\xB2"],
	// The font's storm: a spiral over the 3x3 cells around its center, in
	// two frames a quarter turn apart
	storm_1_nw:    [" ",    "\xA6"],
	storm_1_n:     [" ",    "\xA7"],
	storm_1_ne:    [" ",    "\xA8"],
	storm_1_w:     [" ",    "\xA9"],
	storm_1_c:     [" ",    "\xAA"],
	storm_1_e:     [" ",    "\xAB"],
	storm_1_sw:    [" ",    "\xAC"],
	storm_1_s:     [" ",    "\xAD"],
	storm_1_se:    [" ",    "\xAE"],
	storm_2_nw:    [" ",    "\xE7"],
	storm_2_n:     [" ",    "\xE8"],
	storm_2_ne:    [" ",    "\xE9"],
	storm_2_w:     [" ",    "\xFC"],
	storm_2_c:     [" ",    "\xFD"],
	storm_2_e:     [" ",    "\x10"],
	storm_2_sw:    [" ",    "\x12"],
	storm_2_s:     [" ",    "\x14"],
	storm_2_se:    [" ",    "\x16"],
};
var glyph = {};

var item_list = {};
item_list[ITEM_CROPS]   ={ name: "Crops"    ,glyph: "crops", shadow: "Food & Materials", attr: LIGHTGREEN };
item_list[ITEM_ANIMALS] ={ name: "Animals"  ,glyph: "animals", shadow: "Meat & Dairy", attr: BROWN };
item_list[ITEM_TRAWLER] ={ name: "Trawler"  ,glyph: "trawler", shadow: "Catch Fish", attr: YELLOW | HIGH };
item_list[ITEM_PTBOAT]  ={ name: "PT Boat"  ,glyph: "ptboat", shadow: "Patrol & Protect", attr: MAGENTA | HIGH };
item_list[ITEM_VILLAS]  ={ name: "Villas"   ,glyph: "villas", shadow: "Increase Population Cap" };
item_list[ITEM_DOCK]    ={ name: "Dock"     ,glyph: "dock", shadow: "Build Boats & Trade", attr: CYAN | HIGH };
item_list[ITEM_BRIDGE]  ={ name: "Bridge"   ,glyph: "bridge", shadow: "Expand Land & Docks" };
item_list[ITEM_INDUSTRY]={ name: "Industry" ,glyph: "industry", shadow: "Generate Income", attr: LIGHTGRAY };
item_list[ITEM_SCHOOL]  ={ name: "School"   ,glyph: "school", shadow: "Reduce Rebels" };
item_list[ITEM_HOSPITAL]={ name: "Hospital" ,glyph: "hospital", shadow: "Promote Health & Births", attr: RED | BG_LIGHTGRAY };
item_list[ITEM_FORT]    ={ name: "Fortress" ,glyph: "fort", shadow: "Defend Properties", attr: BLACK | HIGH };

function selectGlyphs(use_font) {
	for (var i in GLYPHS)
		glyph[i] = GLYPHS[i][use_font ? 1 : 0];
	glyph.font = use_font;
	for (var i in item_list)
		item_list[i].char = glyph[item_list[i].glyph];
}
selectGlyphs(false);
var MAP_WIDTH = 60;
var MAP_HEIGHT = 20;
var MAP_LEFT_COL = 0;
var MAP_TOP_ROW = 0;
var MAX_ALERTS  = 5;
var MAP_MID_COL = (MAP_WIDTH / 2);
var MAP_MID_ROW = (MAP_HEIGHT / 2);
var MAP_RIGHT_COL = (MAP_WIDTH - 1);
var MAP_BOTTOM_ROW = (MAP_HEIGHT - 1);
var MAX_MSGS = 3;
var LEGEND_COL = 62;
var WATER  = 0;
var LAND   = 1;
var LAND_N = 2;
var LAND_S = 3;
var LAND_E = 4;
var LAND_W = 5;
var ROCKS  = 6;

var tick = 0;
var state = {
	started: false,
	in_progress: false,
	mute: false,
	speed: 0, // tick_interval is halved for each step above 0, doubled below
	turn: 0,
	gold: 0,
	food: 0,
	pop: 0,
	popCap: 0,
	rebels: 0,
	martialLaw: 0,
	cursor: { x: MAP_MID_COL, y: MAP_MID_ROW },
	log: [],
	msg: [],
	fishPool: [],
	merchant: { x: -1, y: 0, active: false, gold: 0 },
	pirate: [],
	storm: { x: -1, y: 0, active: false },
	rain: { x: -1, y: 0, active: false },
	waves: [],
};
var map = [];
var itemMap = [];
var anchorMap = [];
var damageMap = [];
var homelandMap = [];
var pendingUpdate = [];

function xy_str(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return x + " x " + y;
}

function xy_pair(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return Math.floor(x) + "," + Math.floor(y);
}

// --- CORE UTILITIES ---

var debug_enabled = argv.indexOf("-debug") >= 0;

function debugLog(msg) {
	if(debug_enabled)
		js.global.log("Utopia: " + msg);
}

function pushMsg(msg) {
	if (state.msg.length > 0 && state.msg[state.msg.length - 1].txt == msg) {
		if (state.msg[state.msg.length - 1].repeat === undefined)
			state.msg[state.msg.length - 1].repeat = 1;
		else
			state.msg[state.msg.length - 1].repeat++;
	} else {
		state.msg.push({ txt: msg });
		while(state.msg.length > MAX_MSGS)
			state.msg.shift();
	}
}

var font = { cterm: null, slot: 0, saved: [0, 0, 0, 0], modes: false, active: false };
// CTerm modes fontOn() sets and fontOff() restores: bright attribute selects
// a font (31), blink attribute selects a font (34), blink disabled (35)
const FONT_MODES = [31, 34, 35];

// Send utopia.f16 to a SyncTERM/CTerm font slot. Other terminals, and
// SyncTERM screen modes without 16-pixel characters, get the CP437 glyphs.
function loadFont() {
	var cterm = bbs.mods.cterm_lib || (bbs.mods.cterm_lib = load({}, "cterm_lib.js"));
	if (cterm.supports_fonts() === false)
		return false;
	if (cterm.charheight(console.screen_rows) != 16)
		return false;
	var f = new File(FONT_FILE);
	if (!f.open("rb"))
		return false;
	var data = f.read();
	f.close();
	cterm.query_fontstate();
	var active = console.cterm_fonts_active;
	if (active) {
		for (var i = cterm.font_styles.normal; i <= cterm.font_styles.highblink; ++i)
			font.saved[i] = parseInt(active[i], 10) || 0;
	}
	font.modes = cterm.query_mode();
	if (!cterm.load_font(settings.font_slot, data, /* force: */true))
		return false;
	font.cterm = cterm;
	font.slot = settings.font_slot;
	js.on_exit("restoreFont()");
	return true;
}

// Use the game font for all four attribute styles while the game screen is
// displayed (ships are drawn bright, the cursor bright and blinking), with
// blinking enabled
function fontOn() {
	if (!font.slot)
		return false;
	if (font.active)
		return true;
	var styles = font.cterm.font_styles;
	var result = font.cterm.activate_font(styles.normal, font.slot, /* wantblink: */true);
	if (result === false || typeof result == "number") {
		log(LOG_WARNING, "UTOPIA: font activation failed (" + result + "), using CP437");
		restoreFont();
		return false;
	}
	for (var i = styles.high; i <= styles.highblink; ++i)
		font.cterm.activate_font(i, font.slot, /* wantblink: */true);
	// activate_font() only sets these modes when its record of which styles
	// have fonts changes, which it doesn't when fonts.ini already set them
	console.write("\x1b[?31h\x1b[?34h\x1b[?35l");
	font.active = true;
	return true;
}

// Return to the fonts and modes that were in use before the game screen
function fontOff() {
	if (!font.active)
		return;
	font.active = false;
	if (!bbs.online)
		return;
	var styles = font.cterm.font_styles;
	var blink = !(font.modes && font.modes.indexOf("35") >= 0);
	for (var i = styles.highblink; i >= styles.normal; --i)
		font.cterm.activate_font(i, font.saved[i], blink);
	if (font.modes) {
		var seq = "";
		for (var i = 0; i < FONT_MODES.length; ++i)
			seq += "\x1b[?" + FONT_MODES[i] + (font.modes.indexOf(String(FONT_MODES[i])) >= 0 ? "h" : "l");
		console.write(seq);
	}
}

function restoreFont() {
	if (!font.slot)
		return;
	fontOff();
	// The slot may be one ctrl/fonts.ini assigns another font to: make fonts.js reload it
	console.cterm_fonts_loaded[font.slot] = false;
	font.slot = 0;
}

// Sound effects, synthesized by SyncTERM (cterm_lib.js audio APC): no sound
// files. Each effect is a run of notes, [waveform, Hz, ms], played in order.
const SOUNDS = {
	build:    [["SQ", 523, 40], ["SQ", 784, 60]],
	demolish: [["SAW", 330, 60], ["SAW", 247, 60], ["SAW", 165, 90]],
	error:    [["SQ", 147, 90], ["SILENCE", 0, 40], ["SQ", 147, 120]],
	merchant: [["SQ", 523, 90], ["SQ", 659, 90], ["SQ", 784, 160]],
	trade:    [["SQ", 1568, 40], ["SQ", 2093, 110]],
	pirates:  [["SAW", 220, 180], ["SAW", 262, 180], ["SAW", 208, 320]],
	sunk:     [["SAW", 196, 60], ["SAW", 147, 70], ["SAW", 110, 80], ["SAW", 82, 100], ["SAW", 62, 160]],
	cannon:   [["SAW", 110, 50], ["SAW", 73, 120]],
	plunder:  [["SQ", 392, 160], ["SQ", 370, 160], ["SQ", 349, 160], ["SQ", 330, 320]],
	fish:     [["SIN", 1760, 40], ["SIN", 2349, 50]],
	rain:     [["SIN", 2400, 15], ["SILENCE", 0, 50], ["SIN", 2700, 15], ["SILENCE", 0, 30], ["SIN", 1800, 15], ["SILENCE", 0, 30], ["SIN", 2400, 15], ["SILENCE", 0, 30], ["SIN", 3000, 15], ["SILENCE", 0, 50], ["SIN", 1800, 15], ["SILENCE", 0, 30], ["SIN", 2700, 15], ["SILENCE", 0, 90], ["SIN", 1800, 15], ["SILENCE", 0, 50], ["SIN", 1800, 15], ["SILENCE", 0, 90], ["SIN", 1800, 15], ["SILENCE", 0, 30]],
	// Ambient, repeated while rain or a storm is on the map (weatherSounds())
	patter:   [["SIN", 2400, 15], ["SILENCE", 0, 60], ["SIN", 1800, 15], ["SILENCE", 0, 90], ["SIN", 2700, 15],
	           ["SILENCE", 0, 50], ["SIN", 2100, 15], ["SILENCE", 0, 70], ["SIN", 3000, 15]],
	thunder:  [["SAW", 55, 120], ["SAW", 49, 200], ["SAW", 44, 250], ["SAW", 41, 300]],
	storm:    [["SINE_HARM", 600, 150], ["SINE_HARM", 800, 150], ["SINE_HARM", 600, 150], ["SINE_HARM", 800, 150]],
	lost:     [["SAW", 98, 140], ["SIN", 65, 160]],
	surplus:  [["SINE_HARM", 523, 100], ["SINE_HARM", 659, 100], ["SINE_HARM", 784, 200]],
	deficit:  [["SINE_HARM", 784, 100], ["SINE_HARM", 659, 100], ["SINE_HARM", 523, 200]],
	rebels:   [["SQ", 80, 30], ["SILENCE", 0, 20], ["SQ", 80, 30], ["SILENCE", 0, 20], ["SQ", 80, 30],
	           ["SILENCE", 0, 20], ["SQ", 80, 30], ["SILENCE", 0, 20], ["SQ", 70, 120]],
	martial:  [["SQ", 392, 120], ["SQ", 523, 250]],
	fanfare:  [["SQ", 392, 120], ["SQ", 523, 120], ["SQ", 659, 120], ["SQ", 784, 300], ["SILENCE", 0, 60],
	           ["SQ", 659, 120], ["SQ", 784, 400]],
};
const SOUND_VOLUME = 40;
const AMBIENT_VOLUME = 20;

var audio = { cterm: null, why_not: "" };

function initAudio() {
	var cterm = bbs.mods.cterm_lib || (bbs.mods.cterm_lib = load({}, "cterm_lib.js"));
	if (cterm.supports_audio())
		audio.cterm = cterm;
	else if (user.settings & USER_NO_SOUND)
		audio.why_not = "sound is disabled in your user settings";
	else
		audio.why_not = "your terminal didn't report audio support";
	log(LOG_DEBUG, "UTOPIA: audio " + (audio.cterm ? "available" : "unavailable: " + audio.why_not));
}

// Play a sound effect: its notes queued on one channel
function sfx(name, vol) {
	if (state.mute || !audio.cterm)
		return;
	var notes = SOUNDS[name];
	var ch;
	for (var i = 0; i < notes.length; ++i) {
		var played = audio.cterm.play_tone(notes[i][1], notes[i][2]
			, { shape: notes[i][0], vol: vol || SOUND_VOLUME, ch: ch });
		ch = played.ch;
	}
}

// Background music has a mood: "finale" in the last tenth of the term,
// "unrest" while the rebels reach music_unrest_rebels (by default, the level
// at which they attack) or martial law is in force, and
// otherwise "normal". Each mood has its own music setting (music_unrest,
// music_finale), blank for the normal music, which a map's settings
// override.
var MUSIC_MIN_SECONDS = 20;	// least time a mood plays before unrest changes
var MUSIC_UNREST_EASE = 15;	// rebel level below music_unrest_rebels that ends unrest
var music = { mood: "normal", file: "", since: 0, pending: false };

// The music setting (e.g. "music_unrest") for the map being played
function musicSetting(key) {
	var maps = settings.map_list || [];
	for (var i = 0; i < maps.length; ++i) {
		if (state.map_file ? maps[i].filename == state.map_file
			: (maps[i].name || maps[i].filename) == state.map_name) {
			if (maps[i][key] !== undefined)
				return maps[i][key];
			break;
		}
	}
	return settings[key];
}

// A music file setting: a path, relative to this directory, or a bare
// filename found here or else in text/sound
function musicPath(m) {
	if (/^([A-Za-z]:)?[\/\\]/.test(m))
		return m;
	if (file_getname(m) != m || file_exists(js.exec_dir + m))
		return js.exec_dir + m;
	return m;
}

// The music file for mood, falling back to the normal music; blank for none
function musicFile(mood) {
	var m = mood != "normal" ? musicSetting("music_" + mood) : "";
	if (!m)
		m = musicSetting("music");
	return m ? musicPath(m) : "";
}

function musicMood() {
	if (state.started && state.turn >= rules.max_turns * 0.9)
		return "finale";
	if (!state.in_progress)
		return music.mood == "finale" ? "normal" : music.mood;
	var unrest = parseInt(musicSetting("music_unrest_rebels"), 10);
	if (isNaN(unrest))
		unrest = rules.rebel_attack_threshold;
	if (state.martialLaw > 0 || state.rebels >= unrest)
		return "unrest";
	if (music.mood == "unrest" && state.rebels >= unrest - MUSIC_UNREST_EASE)
		return "unrest";
	return "normal";
}

// Looping background music, on terminals that can play audio files. Files
// are sent ahead (cache_sound() allows a larger file than play_music()
// sends) and kept there, so later games start them at once.
function startMusic() {
	if (state.mute || typeof console.play_music != "function")
		return;
	music.mood = musicMood();
	music.file = musicFile(music.mood);
	music.since = system.timer;
	music.pending = false;
	if (music.file && console.cache_sound(music.file))
		console.play_music(music.file, musicSetting("music_volume"));
	else
		music.file = "";
	// The other moods' music, sent now rather than in mid-game
	var moods = ["normal", "unrest", "finale"];
	for (var i in moods) {
		var file = musicFile(moods[i]);
		if (file && file != music.file)
			console.cache_sound(file);
	}
}

function stopMusic(fade_ms) {
	if (music.file && typeof console.stop_music == "function")
		console.stop_music(fade_ms);
	music.file = "";
}

// Change the music when the mood of the game changes: the old music fades
// out, and the new music starts when this is next called (each turn)
function updateMusic() {
	if (state.mute || typeof console.play_music != "function")
		return;
	if (music.pending) {
		startMusic();
		return;
	}
	var mood = musicMood();
	if (mood == music.mood)
		return;
	if (mood != "finale" && system.timer - music.since < MUSIC_MIN_SECONDS)
		return;
	music.mood = mood;
	if (musicFile(mood) == music.file)
		return;
	stopMusic(1500);
	music.pending = true;
}

// Quiet rain patter and distant thunder while the weather is on the map
// (called every tick)
function weatherSounds() {
	if (state.rain.active && tick % 4 == 0)
		sfx("patter", AMBIENT_VOLUME);
	if (state.storm.active && tick % 2 == 0 && random(3) == 0)
		sfx("thunder", AMBIENT_VOLUME);
}

// The rest of a terminal key sequence (e.g. a function key) after an ESC,
// which Synchronet passes through untranslated; "" for a lone ESC
function readEscSequence() {
	var seq = console.inkey(K_NOSPIN | K_NOECHO, 100);
	if (seq === '[') {
		var ch;
		while ((ch = console.inkey(K_NOSPIN | K_NOECHO, 100)) !== "") {
			seq += ch;
			if (ch >= '@' && ch <= '~')
				break;
		}
	} else if (seq === 'O')
		seq += console.inkey(K_NOSPIN | K_NOECHO, 100);
	return seq;
}

// Help in the user's own font, with the item legend's glyphs and the ships
// (drawn with the blink attribute) in the game font, as the map draws them
function showHelp() {
	var f = new File(HELP_FILE);
	if (!f.open("rb"))
		return;
	var text = f.read();
	f.close();
	f = new File(SYSOP_HELP_FILE);
	if (user.is_sysop && f.open("rb")) {
		text += f.read();
		f.close();
	}
	var game_font = glyph.font;
	fontOff();
	if (game_font) {
		var styles = font.cterm.font_styles;
		font.cterm.activate_font(styles.blink, font.slot, /* wantblink: */false);
		font.cterm.activate_font(styles.highblink, font.slot, /* wantblink: */false);
		console.write("\x1b[?34h\x1b[?35h");
		font.active = true; // for fontOff() on exit, should the user hang up here
		for (var i in item_list)
			text = text.replace(new RegExp("@X([0-7])([0-9A-F]).(@X1F " + item_list[i].name + ")")
				, function (m, bg, fg, rest) {
					return "@X" + (parseInt(bg, 16) | 8).toString(16).toUpperCase() + fg
						+ item_list[i].char + rest;
				});
		text = text.replace(/@X([0-7])([0-9A-F])([\xF0-\xF3]+)/g, function (m, bg, fg, ship) {
			return "@X" + (parseInt(bg, 16) | 8).toString(16).toUpperCase() + fg + ship;
		});
	}
	// Through a file, for printfile()'s seekable viewer
	f = new File(system.temp_dir + "utopia_help.msg");
	if (f.open("wb")) {
		f.write(text);
		f.close();
		console.clear();
		console.printfile(f.name, P_SEEK | P_PCBOARD | P_MARKUP | P_HIDEMARKS);
		file_remove(f.name);
		console.attributes = LIGHTGRAY;
		console.pause();
	}
	font.active = false; // fontOn() sets every style and mode again
}

function alarm() {
	if (state.mute)
		return;
	if (audio.cterm)
		sfx("error");
	else
		console.beep();
}

// Double or halve the game speed (step +1 or -1), up to 8 times faster or
// slower than the configured tick_interval
function adjustSpeed(step) {
	var speed = state.speed + step;
	if (speed > 3 || speed < -3) {
		alarm();
		alert("\x01n\x01cGame speed is already at its " + (step > 0 ? "fastest" : "slowest")
			+ ": \x01h" + speedText());
		return;
	}
	state.speed = speed;
	state.tick_interval = settings.tick_interval / Math.pow(2, speed);
	alert("\x01n\x01cGame speed is now: \x01h" + speedText());
}

function speedText() {
	if (state.speed > 0)
		return Math.pow(2, state.speed) + "x faster";
	if (state.speed < 0)
		return Math.pow(2, -state.speed) + "x slower";
	return "Normal";
}

function alert(msg) {
	debugLog(msg);
	pushMsg("\x01n\x01h\x01cAlert\x01k: \x01w" + msg);
}

function announce(msg) {
	debugLog(msg);
	pushMsg("\x01n\x01h\x01yNews\x01k: \x01w" + msg);
	state.log.push({ turn: state.turn, msg: msg });
}

function cellIsWater(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return cellOnMap(x, y) && map[y][x] === WATER;
};

function cellIsLand(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return map[y][x] !== WATER;
};

function cellOnMap(x, y) {
	return x >= MAP_LEFT_COL && x <= MAP_RIGHT_COL && y >= MAP_TOP_ROW && y <= MAP_BOTTOM_ROW;
}

function itemIsBoat(item) {
	return item  == ITEM_TRAWLER || item == ITEM_PTBOAT;
}

function cellIsSame(a, b) {
	return Math.floor(a.x) == Math.floor(b.x) && Math.floor(a.y) == Math.floor(b.y);
}

function cellPirateIndex(coord) {
	for (var i = 0; i < state.pirate.length; ++i)
		if (cellIsSame(coord, state.pirate[i]))
			return i;
	return -1;
}

function cellIsPirate(coord) {
	return cellPirateIndex(coord) >= 0;
}

function cellIsAdjacent(a, b) {
	for (var dx = -1; dx <= 1; dx++)
		for (var dy = -1; dy <= 1; dy++)
			if (Math.floor(a.x) + dx == Math.floor(b.x)
				&& Math.floor(a.y) + dy == Math.floor(b.y))
				return true;
	return false;
}

function itemIsAdjacent(obj, item) {
	for (var dx = -1; dx <= 1; dx++) {
		for (var dy = -1; dy <= 1; dy++) {
			var x = Math.floor(obj.x) + dx;
			var y = Math.floor(obj.y) + dy;
			if (cellOnMap(x,y ) && itemAt(x, y) == item)
				return true;
		}
	}
	return false;
}

function terIsAdjacent(x, y, ter) {
	for (var dx = -1; dx <= 1; dx++)
		for (var dy = -1; dy <= 1; dy++)
			if (map[y + dy][x + dx] === ter)
				return true;
	return false;
}

function itemDemoCost(item) {
	return Math.floor(rules.demo_base_cost
		+ Math.floor(state.rebels * rules.demo_rebel_multiplier)
		+ Math.floor(rules.item[item].cost * rules.demo_item_cost_multiplier));
}

function spawnFish() {
	var tries = 0;
	while (++tries < 1000 && state.fishPool.length < rules.fish_pool_max
		&& (state.fishPool.length < rules.fish_pool_min || Math.random() < rules.fish_spawn_potential)) {
		var x, y;
		if (state.fishPool.length && Math.random() < rules.fish_school_potential) {
			var f = state.fishPool[random(state.fishPool.length)];
			x = f.x;
			y = f.y;
		} else {
			x = Math.floor(Math.random() * MAP_WIDTH);
			y = Math.floor(Math.random() * MAP_HEIGHT);
		}
//		debugLog("trying to spawn fish at " + xy_str(x, y));
		if (cellIsWater(x, y)
			&& !cellIsOccupied(x, y)
			&& pathBetween({x:x, y:y}, {x:0, y:0}, WATER))
			state.fishPool.push({ x: x, y: y, count: 1 + random(rules.fish_avg_school * 2), east: random(2) === 1 });
	}
};

function assessItems(add_damage) {
	for (var i in item_list) {
		item_list[i].count = 0;
		item_list[i].total_damage = 0;
	}
	var count = 0;
	for (var y = 0; y < MAP_HEIGHT; y++) {
		for (var x = 0; x < MAP_WIDTH; x++) {
			var item = itemMap[y][x];
			if (!item)
				continue;
			if (add_damage) {
				setDamage(x, y, damageMap[y][x] + 1 // age/drought
					+ (item == ITEM_TRAWLER && onWave(x, y) ? 1 : 0));
				if (damageMap[y][x] > rules.item[item].max_damage) {
					var cause = "Age";
					if (item == ITEM_CROPS)
						cause = "Drought";
					sfx("lost");
					alert(item_list[item].name + " Lost to Damage/" + cause);
					drawCell(x, y, BLINK);
					pendingUpdate.push({ x: x, y: y});
					destroyItem(x, y);
					continue;
				}
			}
			if (!cellIsLand(x, y) || pathToHomeland(x, y)) {
				item_list[item].total_damage += damageMap[y][x];
				item_list[item].count++;
			}
		}
	}
}

function assessHomeland() {
	for (var y = 0; y < MAP_HEIGHT; y++) {
		homelandMap[y] = [];
		for (var x = 0; x < MAP_WIDTH; x++)
			homelandMap[y][x] = state.homeland && cellIsLand(x, y)
				&& ((x > 0 && homelandMap[y][x - 1]) || (y > 0 && homelandMap[y - 1][x]) || findPathToHomeland(x, y));
	}
}

function assessLand() {
	var count = 0;
	for (var y = 0; y < MAP_HEIGHT; y++) {
		for (var x = 0; x < MAP_WIDTH; x++) {
			if (cellIsLand(x, y) && pathToHomeland(x, y))
				++count;
		}
	}
	return count;
}

function hideCursor()
{
	console.attributes = 0;
	console.gotoxy(console.screen_columns, console.screen_rows);
}

function refreshMap()
{
	for (var y = 0; y < MAP_HEIGHT; y++)
		drawRow(/* starting at x */0, y);
}

function refreshScreen(cls) {
	if (cls === true) {
		if (glyph.font && !fontOn())
			selectGlyphs(false);
		console.clear(LIGHTGRAY);
	}
	refreshMap();
	drawUI(/* verbosity: */2);
}

// Whether the (first) school of fish in a cell faces east
function cellFishEast(x, y) {
	for (var i = 0; i < state.fishPool.length; i++) {
		if (state.fishPool[i].x === x && state.fishPool[i].y === y)
			return Boolean(state.fishPool[i].east);
	}
	return false;
}

function cellFishCount(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	if (!cellIsWater(x, y))
		return 0;
	var count = 0;
	for (var i = 0; i < state.fishPool.length; i++) {
		if (state.fishPool[i].x === x && state.fishPool[i].y === y)
			count += state.fishPool[i].count;
	}
	return count;
}

// Water, or the edge of the map, at x,y
function waterAt(x, y)
{
	return !cellOnMap(x, y) || map[y][x] === WATER;
}

// Land with water on side d (n, s, e or w) only: a rough shore, stepping
// down to a neighboring half-water cell on the same shore
function shoreChar(d, x, y)
{
	const half = { n: LAND_N, s: LAND_S, e: LAND_E, w: LAND_W }[d];
	const ends = (d === "n" || d === "s")
		? [["e", x + 1, y], ["w", x - 1, y]]
		: [["n", x, y - 1], ["s", x, y + 1]];
	for (var i = 0; i < ends.length; ++i) {
		var ex = ends[i][1], ey = ends[i][2];
		if (cellOnMap(ex, ey) && map[ey][ex] === half)
			return glyph["land_step_" + d + "_" + ends[i][0]];
	}
	return glyph["land_shore_" + d];
}

// Water, or the edge of the map, within r cells (in any direction) of x,y
function waterWithin(x, y, r)
{
	for (var dy = -r; dy <= r; ++dy)
		for (var dx = -r; dx <= r; ++dx)
			if (waterAt(x + dx, y + dy))
				return true;
	return false;
}

// The land at x,y, with its corners rounded where it meets water on two or
// more sides (the rounded glyphs are the plain ones in CP437)
function landChar(ter, x, y)
{
	var n = waterAt(x, y - 1);
	var s = waterAt(x, y + 1);
	var e = waterAt(x + 1, y);
	var w = waterAt(x - 1, y);
	// The font's rocks have flat edges, so rocks at the water's edge (in a
	// map file) are drawn as coast instead
	if (ter === ROCKS && glyph.font && waterWithin(x, y, 1))
		ter = LAND;
	switch (ter) {
		default:
		case ROCKS:
			return glyph.rocks;
		case LAND:
			switch (n + s + e + w) {
				case 4:
					return glyph.land_islet;
				case 3:
					return glyph["land_cap_" + (!s ? "n" : !n ? "s" : !w ? "e" : "w")];
				case 2:
					if (n != s)
						return glyph["land_" + (n ? "n" : "s") + (e ? "e" : "w")];
					return glyph[n ? "land_shore_ns" : "land_shore_ew"];
				case 1:
					return shoreChar(n ? "n" : s ? "s" : e ? "e" : "w", x, y);
			}
			// Water only diagonally: an inner corner of the coast
			if (waterAt(x + 1, y - 1))
				return glyph.land_inner_ne;
			if (waterAt(x - 1, y - 1))
				return glyph.land_inner_nw;
			if (waterAt(x + 1, y + 1))
				return glyph.land_inner_se;
			if (waterAt(x - 1, y + 1))
				return glyph.land_inner_sw;
			return glyph.land;
		case LAND_N:
			return glyph["land_n" + (e && w ? "_ew" : e ? "_e" : w ? "_w" : "")];
		case LAND_S:
			return glyph["land_s" + (e && w ? "_ew" : e ? "_e" : w ? "_w" : "")];
		case LAND_E:
			return glyph["land_e" + (n && s ? "_ns" : n ? "_n" : s ? "_s" : "")];
		case LAND_W:
			return glyph["land_w" + (n && s ? "_ns" : n ? "_n" : s ? "_s" : "")];
	}
}

// The storm's 3x3 cells, by row then column, for its glyph names
const STORM_CELLS = ["nw", "n", "ne", "w", "c", "e", "sw", "s", "se"];

function drawCell(x, y, more_attr, move_cursor) {
	x = Math.floor(x);
	y = Math.floor(y);
	if (!cellOnMap(x, y))
		return false;
	if (map[y] === undefined)
		return false;
	var isLand = cellIsLand(x, y);
	var homeland = isLand ? state.homeland && pathToHomeland(x, y) : true;
	var bg_attr = isLand ? (homeland ? BG_GREEN : BG_CYAN) : BG_BLUE;
	var attr = isLand ? (BLUE | bg_attr) : (LIGHTBLUE | bg_attr);
	var char = isLand ? landChar(map[y][x], x, y) : glyph.water;
	// The font's rocks are boulders, not a water-colored shade
	if (glyph.font && char === glyph.rocks)
		attr = LIGHTGRAY | bg_attr;
	if (!isLand && onWave(x, y))
		char = glyph.wave;
	// Check Fish Pool
	var fish_count = cellFishCount(x, y);
	if (fish_count > 0) {
		if (cellFishEast(x, y))
			char = fish_count <= rules.fish_avg_school ? glyph.fish_e : glyph.fish_school_e;
		else
			char = fish_count <= rules.fish_avg_school ? glyph.fish : glyph.fish_school;
		if ((x ^ state.turn) & 1)
			attr = HIGH | BLACK | bg_attr;
	}
	if (state.merchant.active) {
		var front = Math.floor(state.merchant.x) === x && Math.floor(state.merchant.y) === y;
		var tail = Math.floor(state.merchant.x) - 1 === x && Math.floor(state.merchant.y) === y && !isLand;
		if (front || tail) {
			char = front ? glyph.merchant : glyph.merchant_tail;
			attr = BG_BLUE | YELLOW | HIGH;
		}
	}
	for (var i = 0 ; i < state.pirate.length; ++i) {
		var pirate = state.pirate[i];
		var front = Math.floor(pirate.x) === x && Math.floor(pirate.y) === y;
		var tail = Math.floor(pirate.x) + 1 === x && Math.floor(pirate.y) === y && !isLand;
		if (front || tail) {
			char = front ? glyph.pirate : glyph.pirate_tail;
			attr = BG_BLUE | RED | HIGH;
		}
	}
	if (itemMap[y][x]) {
		var item = item_list[itemMap[y][x]];
		var dying = itemDying(x, y);
		if ((itemMap[y][x] == ITEM_INDUSTRY) && map[y][x] !== LAND) {
			attr = (item.attr << 4) | (dying ? RED : BLUE);
		} else {
			char = item.char;
			if (item.attr)
				attr = item.attr;
			else
				attr = WHITE | HIGH;
			attr |= bg_attr;
			if (dying) {
				switch (itemMap[y][x]) {
					case ITEM_CROPS:
						char = glyph.crops_dying;
						attr = BROWN | bg_attr;
						break;
					case ITEM_ANIMALS:
						attr = BLACK | HIGH | bg_attr;
						break;
					case ITEM_HOSPITAL:
						attr = WHITE | HIGH | BG_RED;
						break;
					default:
						attr = RED | HIGH | bg_attr;
						break;
				}
			}
		}
		if (itemMap[y][x] == ITEM_BRIDGE) {
			var BIT_NORTH = (1<<0);
			var BIT_SOUTH = (1<<1);
			var BIT_EAST  = (1<<2);
			var BIT_WEST  = (1<<3);
			var b = 0;
			if (itemMap[y - 1][x] == ITEM_BRIDGE) b |= BIT_NORTH;
			if (itemMap[y + 1][x] == ITEM_BRIDGE) b |= BIT_SOUTH;
			if (itemMap[y][x + 1] == ITEM_BRIDGE) b |= BIT_EAST;
			if (itemMap[y][x - 1] == ITEM_BRIDGE) b |= BIT_WEST;
			if (cellIsWater(x, y)) {
				if (map[y - 1][x] != WATER) b |= BIT_NORTH;
				if (map[y + 1][x] != WATER) b |= BIT_SOUTH;
				if (map[y][x + 1] != WATER) b |= BIT_EAST;
				if (map[y][x - 1] != WATER) b |= BIT_WEST;
			}
//			debugLog(format("bridge at %d/%d = 0x%02X", x, y, b));
			switch (b) {
				case BIT_NORTH | BIT_SOUTH | BIT_WEST:
					char = "\xB9";
					break;
				case BIT_NORTH:
				case BIT_SOUTH:
				case BIT_NORTH | BIT_SOUTH:
					char = "\xBA";
					break;
				case BIT_SOUTH | BIT_WEST:
					char = "\xBB";
					break;
				case BIT_NORTH | BIT_WEST:
					char = "\xBC";
					break;
				case BIT_NORTH | BIT_EAST:
					char = "\xC8";
					break;
				case BIT_SOUTH | BIT_EAST:
					char = "\xC9";
					break;
				case BIT_NORTH | BIT_EAST | BIT_WEST:
					char = "\xCA";
					break;
				case BIT_SOUTH | BIT_EAST | BIT_WEST:
					char = "\xCB";
					break;
				case BIT_NORTH | BIT_SOUTH | BIT_EAST:
					char = "\xCC";
					break;
				case BIT_EAST:
				case BIT_WEST:
				case BIT_EAST | BIT_WEST:
					char = "\xCD";
					break;
			}
		}
	}
	if (state.rain.active) {
		var rx = Math.floor(state.rain.x),
			ry = Math.floor(state.rain.y);
		if (y == ry && Math.abs(x - rx) <= 2) {
			if (glyph.font) { // a white cloud over the cell's own background
				attr = WHITE | HIGH | bg_attr;
				char = (x - rx == -2) ? glyph.cloud_w
					: (x - rx == 2) ? glyph.cloud_e : glyph.cloud;
			} else {
				attr = HIGH | BG_LIGHTGRAY;
				char = glyph.cloud;
			}
		} else if (y == ry + 1 && Math.abs(x - rx) <= 2) {
			char = (tick & 1) ? glyph.rain1 : glyph.rain2;
			attr &= ~(HIGH | BLINK);
			attr |= LIGHTGRAY;
			if ((tick & 1) && !glyph.font) // CP437 rain alternates shades
				attr = (attr >> 4) | ((attr & 0x0f) << 4);
		}
	}
	if (state.storm.active) {
		var sx = Math.floor(state.storm.x),
			sy = Math.floor(state.storm.y);
		if (glyph.font) {
			if (Math.abs(y - sy) <= 1 && Math.abs(x - sx) <= 1) {
				char = glyph["storm_" + ((tick & 1) + 1) + "_"
					+ STORM_CELLS[(y - sy + 1) * 3 + (x - sx + 1)]];
				attr |= WHITE | HIGH;
			}
		} else if (x === sx && y === sy) {
			char = glyph.storm;
			attr |= WHITE | HIGH;
		} else if (Math.abs(y - sy) <= 1 && Math.abs(x - sx) <= 1) {
//			char = "\xB0";
			switch (tick % 4) {
				case 0:
					if (x === sx)
						char = glyph.storm_dense;
					else if ((x === sx + 1 && y < sy)
						|| (x === sx - 1 && y > sy))
						char = glyph.storm_light;
					break;
				case 1:
					if ((x === sx - 1 && y < sy)
						|| (x === sx + 1 && y > sy))
						char = glyph.storm_dense;
					else if (x === sx)
						char = glyph.storm_light;
					break;
				case 2:
					if (y === sy)
						char = glyph.storm_dense;
					else if ((x === sx - 1 && y < sy)
						|| (x === sx + 1 && y > sy))
						char = glyph.storm_light;
					break;
				case 3:
					if ((x === sx + 1 && y < sy)
						|| (x === sx - 1 && y > sy))
						char = glyph.storm_dense;
					else if (y === sy)
						char = glyph.storm_light;
					break;
			}
			attr |= WHITE | HIGH;
		}
	}
	if (x == state.cursor.x && y == state.cursor.y) {
		attr = BG_RED | WHITE | BLINK;
//		if (itemMap[y][x])
//			char = item_list[itemMap[y][x]].char;
	}
	else if (more_attr !== undefined)
		attr |= more_attr;
	if (move_cursor !== false)
		console.gotoxy(x + 1, y + 1);
	console.attributes = attr;
	console.write(char);
	return true;
};

function drawRow(start, y, length) {
	var end = (length === undefined) ? MAP_RIGHT_COL : start + length;
	var x = Math.max(0, start);
	console.gotoxy(x + 1, y + 1);
	for (; x <= end; ++x)
		drawCell(x, y, undefined, /* move cursor */false);
};

function forceScrub(x, y, size) {
	var radius = size || 1;
	for (var dx = -radius; dx <= radius; dx++) {
		for (var dy = -radius; dy <= radius; dy++)
			drawCell(x + dx, y + dy);
	}
};

function handlePendingUpdates() {
	while (pendingUpdate.length) { // Erase the caught fish, sunk boats, etc.
		var cell = pendingUpdate.pop();
		drawCell(cell.x, cell.y);
	}
}

// --- SIMULATION ---
function handleRainfall() {
	if (!state.storm.active && !state.rain.active)
		return;
	var sx = Math.floor(state.storm.x),
		sy = Math.floor(state.storm.y);
	var rx = Math.floor(state.rain.x),
		ry = Math.floor(state.rain.y);
	for (var y = 0; y < MAP_HEIGHT; y++) {
		for (var x = 0; x < MAP_WIDTH; x++) {
			var item = itemMap[y][x];
			if (!item)
				continue;
			if (state.storm.active && Math.abs(sx - x) <= 1 && Math.abs(sy - y) <= 1) {
				var msg = "Storm Damage";
				var dd = rules.storm_damage;
				if (item == ITEM_CROPS || item == ITEM_ANIMALS) {
					msg = "Rainfall";
					dd = -rules.rain_healing;
					if (!state.martialLaw)
						state.gold += rules.rain_gold_value;
				}
				if (dd > 0) {
					damageItem(x, y, "Storm", dd);
					continue;
				}
				setDamage(x, y, Math.max(0, damageMap[y][x] + dd));
				alert(item_list[item].name + " received " + msg);
			} else if (state.rain.active && Math.abs(rx - x) <= 3 && Math.abs(ry - y) <= 1) {
				if (item == ITEM_CROPS || item == ITEM_ANIMALS) {
					setDamage(x, y, Math.max(0, damageMap[y][x] - rules.rain_healing));
					if (!state.martialLaw)
						state.gold += rules.rain_gold_value;
					alert(item_list[item].name + " received Rainfall");
				}
			}
		}
	}
}

// Items this close to their end (to age/drought or damage) look different on
// the map: the item list's health figure blinks below the same level
var DYING_HEALTH = 0.15;

function itemDying(x, y) {
	return Boolean(itemMap[y][x]) && rules.item[itemMap[y][x]].max_damage > 0
		&& itemHealth({ x: x, y: y }) < DYING_HEALTH;
}

// Change the damage of the item at x, y and redraw it if that moves it across
// the DYING_HEALTH level
function setDamage(x, y, damage) {
	var dying = itemDying(x, y);
	damageMap[y][x] = damage;
	if (itemDying(x, y) != dying)
		drawCell(x, y);
}

// Returns the health of item as fraction (1.0 = 100%)
function itemHealth(item) {
	var count = 1;
	var total_damage = 0;
	if (typeof item == "object") {
		var coord = item;
		item = itemMap[coord.y][coord.x];
		total_damage = damageMap[coord.y][coord.x];
	} else {
		count = item_list[item].count;
		if (count == undefined || count < 1)
			return 0;
		total_damage = item_list[item].total_damage;
	}
	var health = (count * rules.item[item].max_damage) - total_damage;
	return health / (count * rules.item[item].max_damage);
}

function handleEconomics() {
	assessItems(/* add damage: */true);
	if (Math.random() < item_list[ITEM_SCHOOL].count * rules.rebel_decrement_potential)
		state.rebels = Math.max(0, state.rebels - 1);

	state.popCap = 0;
	var initial_pop = state.pop;
	// Food, Education adjustments and Population Cap PER TURN
	var edu = 0;
	var add_food = 0;
	for (i in item_list) {
		if (rules.item[i].food_turn)
			add_food += item_list[i].count * rules.item[i].food_turn * (0.5 + (0.5 * itemHealth(i)));
		if (rules.item[i].cap)
			state.popCap += item_list[i].count * rules.item[i].cap;
		if (rules.item[i].edu)
			edu += item_list[i].count * rules.item[i].edu;
	}
	state.food += Math.floor(add_food);
	state.food = Math.max(0, state.food - Math.floor(state.pop * rules.pop_food_consumption_multiplier));
	if (state.turn % rules.pop_change_interval === 0) {
		if (state.food > state.pop && state.pop < state.popCap) {
			var before = state.pop;
			var growth = Math.ceil(state.pop * (Math.floor(Math.random() * rules.pop_max_pct_increase) + 1) * 0.01);
			growth += Math.floor(item_list[ITEM_HOSPITAL].count * rules.hospital_pop_increase_multiplier);
			state.pop = Math.min(state.popCap, state.pop + growth);
			announce("\x01h\x01gPopulation Increase from \x01w" + before + "\x01g to \x01w" + state.pop);
		}
		else if (state.food <= 0 && state.pop > rules.min_pop) {
			var lost = Math.ceil(state.pop * (Math.floor(Math.random() * rules.famine_pop_max_pct_decrease) + 1) * 0.01);
			state.pop -= lost;
			announce("\x01h\x01rFamine causes " + lost + " deaths!");
		}
		if (state.pop > rules.min_pop) {
			if (random(2) == 0) {
				var pollution = (item_list[ITEM_INDUSTRY].count * rules.industry_pollution_multiple)
							  + (item_list[ITEM_ANIMALS].count * rules.animals_pollution_multiple)
							  + (item_list[ITEM_TRAWLER].count * rules.boat_pollution_multiple)
							  + (item_list[ITEM_PTBOAT].count * rules.boat_pollution_multiple);
				pollution -= item_list[ITEM_CROPS].count * rules.crops_pollution_reduction;
				if (pollution > rules.pollution_pop_decrease_threshold) {
					var lost = Math.ceil(state.pop * (Math.floor(Math.random() * rules.pollution_pop_max_pct_decrease) + 1) * 0.01);
					state.pop -= lost;
					announce("\x01h\x01rUnhealthy " + (random(2) ? "air" : "water") + " suspected in " + lost + " premature deaths!");
				}
			} else {
				if (state.pop > rules.unhealthy_pop_decrease_threshold
					&& state.pop > item_list[ITEM_HOSPITAL].count * rules.hospital_support_pop) {
					var lost = Math.ceil(state.pop * (Math.floor(Math.random() * rules.hospital_pop_max_pct_decrease) + 1) * 0.01);
					state.pop -= lost;
					announce("\x01h\x01rUnhealthy conditions lead to " + lost + " fatalities!");
				}
			}
		}
	}

	if (state.turn % rules.round_interval === 0) {
		// Gold adjustments
		var taxes = 0;
		var costs = 0;
		for (var i in item_list) {
			if (rules.item[i].tax >= 0)
				taxes += item_list[i].count * rules.item[i].tax;
			else
				costs += item_list[i].count * -rules.item[i].tax;
		}
		taxes = Math.floor(taxes);
		costs = Math.floor(costs);
		var income = Math.floor(item_list[ITEM_INDUSTRY].count * (0.5 + (0.5 * itemHealth(ITEM_INDUSTRY)))
			* item_list[ITEM_CROPS].count * (0.5 + (0.5 * itemHealth(ITEM_CROPS)))
			* rules.industry_income_multiple);

		var poptax = 0;
		// Food adjustments PER ROUND
		var add_food = 0;
		for (var i in item_list) {
			if (rules.item[i].food_round)
				add_food += item_list[i].count * rules.item[i].food_round;
		}
		add_food = Math.floor(add_food);
		state.food += add_food;
		if (state.food > 0)
			poptax = Math.floor(state.pop * rules.pop_tax_multiple);
        state.rebels = Math.max(0, state.rebels - (item_list[ITEM_SCHOOL].count * rules.rebel_education_multiplier));
		if (state.martialLaw) {
			sfx("deficit");
			announce(format("\x01h\x01rMARTIAL LAW \x01yRound costs: -\x01w$%u\x01y and +\x01w%u\x01y Food"
				, costs, add_food));
			state.gold -= costs;
		} else {
			var landtax = Math.floor(assessLand() * rules.land_tax_multiple);
			debugLog("Income $" + income + " Taxes: $" + taxes + " PopTax: $" +
				poptax + " LandTax: $" + landtax + " and Costs: $" + costs);
			var revenue = (income + taxes + poptax + landtax) - costs;
			// Upkeep (negative tax) can exceed income
			sfx(revenue < 0 ? "deficit" : "surplus");
			announce(format("\x01y\x01hRound %s: %s\x01w$%u\x01y and +\x01w%u\x01y Food"
				, revenue < 0 ? "deficit" : "surplus", revenue < 0 ? "-" : "+"
				, Math.abs(revenue), add_food));
			state.gold += revenue;
		}
        if (state.food < (state.pop / 2)) {
            state.rebels = Math.min(100, state.rebels + rules.rebel_starvation_increase);
            sfx("rebels");
            alert("\x01h\x01rSTARVATION! Rebels rising ...");
        } else if (state.pop > state.popCap) {
            state.rebels = Math.min(100, state.rebels + rules.rebel_underhoused_increase);
            sfx("rebels");
            alert("\x01h\x01rHOUSING CRISIS! Rebels rising ...");
		} else if (state.pop > edu) {
			sfx("rebels");
			alert("\x01h\x01rUnder-educated youth are getting rebellious!");
			state.rebels = Math.min(100, state.rebels + rules.rebel_undereducated_increase);
		}
	}
	if (state.martialLaw > 0) {
		state.martialLaw--;
		state.rebels = Math.max(0, state.rebels - rules.martial_law_rebel_decrease);
	}
	else if (initial_pop > state.pop || Math.random() < rules.rebel_increase_potential)
		state.rebels = Math.min(100, state.rebels + 1);
};

function onWave(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	x = Math.floor(x);
	y = Math.floor(y);
	for (var i = 0; i < state.waves.length; ++i) {
		var wave = state.waves[i];
		if (y == wave.y && x <= wave.x && wave.x - x < wave.length)
			return true;
	}
	return false;
}

// Does not include fish
function cellIsOccupied(x, y, nonPirate)
{
	if (itemMap[y][x])
		return true;
	if (!nonPirate && cellIsPirate({x:x, y:y}))
		return true;
	if (state.merchant.active && cellIsSame({x:x, y:y}, state.merchant))
		return true;
	return false;
}

function cellContents(x, y)
{
	var things = [];
	if (itemMap[y][x])
		things.push(format("Item:%s", itemMap[y][x]));
	if (cellIsPirate({x:x, y:y}))
		things.push("Pirate");
	if (state.merchant.active && cellIsSame({x:x, y:y}, state.merchant))
		things.push("Merchant");
	return things.toString();
}

function moveItem(ox, oy, nx, ny) {
	if (cellIsOccupied(nx, ny))
		debugLog("ITEM COLLIDING with " + cellContents(nx, ny) + " at " + xy_str(nx, ny));
	debugLog("Moving '" + itemMap[oy][ox] + "' at " + xy_str(ox, oy) + " with " + damageMap[oy][ox] + " damage to " + xy_str(nx, ny));
	itemMap[ny][nx] = itemMap[oy][ox];
	damageMap[ny][nx] = damageMap[oy][ox];
	anchorMap[ny][nx] = anchorMap[oy][ox];
	destroyItem(ox, oy);
	drawCell(ox, oy);
	drawCell(nx, ny);
	return true;
}

/* Randomize array in-place using Durstenfeld shuffle algorithm */
function shuffleArray(array) {
    for (var i = array.length - 1; i > 0; i--) {
        var j = Math.floor(Math.random() * (i + 1));
        var temp = array[i];
        array[i] = array[j];
        array[j] = temp;
    }
}

function itemAt(x, y) {
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return itemMap[y][x];
}

function nonBridgeItemAt(x, y) {
	var item = itemAt(x, y);
	return item && item != ITEM_BRIDGE;
}

function moveItem1rand(x, y, ter, diagonal) {
	var options = [
			{x:x, y:y - 1},
			{x:x, y:y + 1},
			{x:x - 1, y:y},
			{x:x + 1, y:y}];
	if (diagonal)
		options = options.concat([
			{x:x - 1, y:y - 1},
			{x:x - 1, y:y + 1},
			{x:x + 1, y:y + 1},
			{x:x + 1, y:y - 1}]);
	shuffleArray(options);

	for (var i = 0; i < options.length; ++i) {
		var nx = options[i].x;
		var ny = options[i].y;
		if (!cellOnMap(nx, ny))
			continue;
		if (cellIsLand(nx, ny) != ter)
			continue;
		if (cellIsOccupied(nx, ny))
			continue;
		var moved = moveItem(x, y, nx, ny);
		if (moved) {
			debugLog("Moved item " + itemAt(nx, ny) + " randomly from " +
				xy_str(x, y) + " to " + xy_str(nx, ny));
			return true;
		}
	}
	return false;
}

function getArrayOfItems(type) {
	var arr = [];
	for (var y = 0; y < MAP_HEIGHT && (!type || arr.length < item_list[type].count); ++y) {
		for (var x = 0; x < MAP_WIDTH && (!type || arr.length < item_list[type].count); ++x) {
			if ((type && itemMap[y][x] == type) || (!type && itemMap[y][x]))
				arr.push({ x:x, y:y});
		}
	}
	return arr;
}

function objDist(a, b) {
	return Math.sqrt(Math.pow(a.x - b.x, 2) + Math.pow(a.y - b.y, 2));
}

function findItemAtCoord(list, coord) {
	for (var i = 0; i < list.length; ++i)
		if (list[i].x == coord.x && list[i].y == coord.y)
			return i;
	return -1;
}

// Move PT Boats closer to closest target (to attack or protect)
function handlePatrols() {
	var boats = getArrayOfItems(ITEM_PTBOAT);
	if (boats.length < 1)
		return;
	var trawlers = getArrayOfItems(ITEM_TRAWLER);
	if (trawlers.length < 1 && !state.pirate.length && !state.merchant.active)
		return;

	for (var i = 0; i < boats.length; ++i) {
		var boat = boats[i];
		if (anchorMap[boat.y][boat.x])
			continue;
		var target = [];
		for (var t = 0; t < trawlers.length; ++t) {
			var trawler = trawlers[t];
			var dist = objDist(boat, trawler);
			target.push({ x:trawler.x, y:trawler.y, priority: 2, dist: dist });
		}
		if (state.merchant.active) {
			var mx = Math.floor(state.merchant.x);
			var my = Math.floor(state.merchant.y);
			if (my == boat.y && mx > boat.x)
				mx--; // Don't step on the back half of the Merchant ship
			var dist = objDist(boat, {x:mx, y:my});
			target.push({ x:mx, y:my, priority: 1, dist:dist});
		}
		for (var pi = 0; pi < state.pirate.length; ++pi) {
			var pirate = state.pirate[pi];
			var dist = objDist(boat, pirate);
			target.push({ x:pirate.x, y:pirate.y, priority: 0, dist: dist });
		}
		target.sort(function (a, b) { if (a.priority == b.priority) return b.dist - a.dist; return b.priority - a.priority; });
		var moved = false;
		var t;
		while ((t = target.pop()) && !moved) {
			if (t.dist > rules.ptboat_max_pursuit_dist) // too far away
				continue;
			debugLog("PT Boat at " + xy_str(boat) + " next closest target at " + xy_str(t)
				+ " priority " + t.priority
				+ " at distance " + Math.floor(t.dist));
			if (t.dist < 2) {
				moved = true;
				break;
			}
			var nx = boat.x + (t.x > boat.x ? 1 : (t.x < boat.x ? -1 : 0)),
				ny = boat.y + (t.y > boat.y ? 1 : (t.y < boat.y ? -1 : 0));
			if (cellIsWater(nx, ny)) {
				if (itemMap[ny][nx] == ITEM_PTBOAT) { // Another PT boat in the way? Look elsewhere
					debugLog("Giving way to another PT Boat at " + xy_str(nx, ny));
					continue;
				}
				var ti = findItemAtCoord(trawlers, t);
				if (ti >= 0) // Let's not have multiple PT boats chase the same trawler
					trawlers.splice(ti, 1);
				debugLog("PT Boat chasing direct " + xy_str(nx, ny));
				if (!cellIsOccupied(nx, ny, /* non-pirate */true))
					moved = moveItem(boat.x, boat.y, nx, ny);
			}
			if (!moved && t.x != boat.x) {
				nx = boat.x + (t.x > boat.x ? 1 : -1);
				ny = boat.y;
				debugLog("PT Boat chasing horizontal to " + xy_str(nx, ny));
				if (cellIsWater(nx, ny) && !cellIsOccupied(nx, ny, /* non-pirate */true))
					moved = moveItem(boat.x, boat.y, nx, ny);
			}
			if (!moved && t.y != boat.y) {
				nx = boat.x;
				ny = boat.y + (t.y > boat.y ? 1 : -1);
				debugLog("PT Boat chasing vertical to " + xy_str(nx, ny));
				if (cellIsWater(nx, ny) && !cellIsOccupied(nx, ny, /* non-pirate */true))
					moved = moveItem(boat.x, boat.y, nx, ny);
			}
			if (!moved)
				debugLog("No move made :-(");
		}
		if (!moved) {
			debugLog("PT Boat considering random move");
			moveItem1rand(boat.x, boat.y, WATER, /* diagonal */true);
		}
	}
}

function pirateAttack() {

next_pirate:
	for (var pi = state.pirate.length - 1; pi >= 0; --pi) {
		var pirate = state.pirate[pi];
		pirate.attack = false;
		var px = Math.floor(pirate.x),
			py = Math.floor(pirate.y);

		var wave = onWave(px, py);

		// Search surrounding (9 including own) cell
		for (var y = Math.max(py - 1, MAP_TOP_ROW); y <= Math.min(py + 1, MAP_BOTTOM_ROW); y++) {
			for (var x = Math.max(px - 1, MAP_LEFT_COL); x <= Math.min(px + 1, MAP_RIGHT_COL); x++) {
				var fort_protected = itemIsAdjacent({x:x, y:y}, ITEM_FORT);
				var item = itemAt(x, y);
				if (item == ITEM_PTBOAT) { // PT Boat / Pirate conflict
					var health = itemHealth({ x:x, y:y });
					if (Math.random() < rules.ptboat_sink_pirate_potential * (0.5 + (0.5 * health))) {
						drawCell(px, py, BLINK);
						drawCell(px + 1, py, BLINK);
						state.stats.piratesSunk++;
						var reward = 0;
						if (pirate.gold > 0)
							reward = Math.floor(pirate.gold * rules.sunk_pirate_reward_multiplier);
						sfx("sunk");
						announce("\x01h\x01bPirate ship sunk by PT Boat! Reward: \x01w$" + reward);
						state.gold += reward;
						pendingUpdate.push({ x: px, y: py});
						pendingUpdate.push({ x: px + 1, y: py});
						state.pirate.splice(pi, 1);
						continue next_pirate;
					}
					if (!wave && !fort_protected) {
						pirate.attack = true;
						if (damageItem(x, y, "Pirate attack", rules.pirate_sea_attack_damage)) {
							var plunder = Math.floor(rules.item[ITEM_PTBOAT].cost * (0.5 + (0.5 * health)));
							pirate.gold += plunder;
							state.stats[ITEM_PTBOAT].sunk++;
							sfx("plunder");
							announce("\x01h\x01rPirates plundered \x01w$" + plunder + "\x01r from " + item_list[item].name);
						}
					}
					continue next_pirate;
				}
				if (wave)
					continue;
				if (state.merchant.active && cellIsSame(state.merchant, {x:x, y:y})) {
					pirate.attack = true;
					if (fort_protected) {
						sfx("cannon");
						alert("Pirate attack on Merchant ship thwarted by Fort defense!");
					} else {
						state.merchant.active = false;
						var plunder  = Math.floor(state.merchant.gold * rules.pirate_merchant_plunder_multiplier);
						pirate.gold += plunder ;
						sfx("plunder");
						announce("\x01h\x01rMerchant ship sunk by Pirates!  Pirates plundered \x01w$" + plunder);
						state.stats.merchantsSunk++;
						forceScrub(Math.floor(state.merchant.x), Math.floor(state.merchant.y), 1);
					}
					continue next_pirate;
				}
				if (!item || item == ITEM_FORT)
					continue;
				if (item == ITEM_TRAWLER || (state.turn - pirate.last_attack) >= rules.pirate_land_attack_interval) {
					pirate.attack = true;
					pirate.last_attack = state.turn;
					if (fort_protected) {
						sfx("cannon");
						alert("Pirate attack on " + item_list[item].name + " thwarted by Fort defense!");
					} else {
						var damage = item == ITEM_TRAWLER ? rules.pirate_sea_attack_damage : rules.pirate_land_attack_damage;
						var plunder = Math.floor(rules.item[item].cost * (0.5 + (0.5 * itemHealth({ x:x, y:y }))));
						if (damageItem(x, y, "Pirate attack", damage)) {
							pirate.gold += plunder
							if (item == ITEM_TRAWLER)
								state.stats[ITEM_TRAWLER].sunk++;
							sfx("plunder");
							announce("\x01h\x01rPirates plundered \x01w$" + plunder + "\x01r from " + item_list[item].name);
						}
					}
					continue next_pirate;
				}
			}
		}
	}
}

// Trawlers pursue fish
function moveTrawlers() {
	var trawlers = getArrayOfItems(ITEM_TRAWLER);
	next_trawler:
	for (var ti = 0; ti < trawlers.length; ++ti) {
		var trawler = trawlers[ti];
		if (anchorMap[trawler.y][trawler.x])
			continue;
		var fish = [];
		for (var fi = 0; fi < state.fishPool.length; ++fi) {
			var f = state.fishPool[fi];
			var dist = objDist(trawler, f);
			if (dist > rules.trawler_max_pursuit_dist) // too far away
				continue;
			f = { dist: dist, x: f.x, y: f.y };
//				debugLog("fish nearby: " + JSON.stringify(f));
			fish.push(f);
		}
		fish.sort(function (a, b) { return b.dist - a.dist; });
		var moved = false;
		var f
		while (f = fish.pop()) {
//			debugLog("closest fish: " + JSON.stringify(f));
			if (f.dist < 2) { // We're catching fish here, don't move!
				continue next_trawler;
			}
			var nx = trawler.x + (f.x > trawler.x ? 1 : (f.x < trawler.x ? -1 : 0)),
				ny = trawler.y + (f.y > trawler.y ? 1 : (f.y < trawler.y ? -1 : 0));
			if (cellOnMap(nx, ny) && !cellIsLand(nx, ny) && !cellIsOccupied(nx, ny)
				&& (moved = moveItem(trawler.x, trawler.y, nx, ny)))
				break;
		}
		if (!moved)
			moveItem1rand(trawler.x, trawler.y, WATER, /* diagonal */true);
	}
};

function handleRebels() {

	if (state.martialLaw)
		return;
	// Only happens if rebels are high and a pirate isn't already active
	if (state.rebels > rules.rebel_mutiny_threshold && state.pirate.length < rules.max_pirates) {
		// Chance increases as rebels approach 100%
		var mutinyChance = (state.rebels - rules.rebel_mutiny_threshold) / (rules.rebel_mutiny_threshold * 10);
		if (Math.random() < mutinyChance) {

			// Find all PT Boats
			var boats = getArrayOfItems(ITEM_PTBOAT);
            if (boats.length > 0) {
                var target = boats[Math.floor(Math.random() * boats.length)];
				if (itemIsAdjacent(target, ITEM_FORT)) {
					sfx("cannon");
					alert("\x01h\x01rATTEMPTED Rebel-MUTINY of PT Boat thwarted by Fort Defenses!");
				} else {
					// The Mutiny occurs
					state.pirate.push({ x:target.x, y:target.y,
						gold: Math.floor(rules.pirate_gold * (0.5 + (0.5 * itemHealth({ x:target.x, y:target.y })))),
						last_attack: 0,
						blocked: {},
						moves: {}
					});
					destroyItem(target.x, target.y);
					sfx("rebels");
					announce("\x01h\x01rMUTINY! Rebels stole a PT Boat!");
					state.stats.mutinies++;
					// Visual update
					forceScrub(target.x, target.y, 1);
					return true;
				}
            }
        }
    }
	if (state.rebels > rules.rebel_attack_threshold) {
		// Chance increases as rebels approach 100%
		var attackChance = (state.rebels - rules.rebel_attack_threshold) / (rules.rebel_attack_threshold * 10);
		if (Math.random() < attackChance) {
			var items = getArrayOfItems();
			if (items.length) {
				var target = items[random(items.length)];
				if (cellIsLand(target) && itemAt(target) != ITEM_FORT) {
					if (itemIsAdjacent(target, ITEM_FORT)) {
						sfx("cannon");
						alert("\x01h\x01rATTEMPTED Rebel attack of " + item_list[itemAt(target)].name + " thwarted by Fort Defenses!");
					} else
						damageItem(target.x, target.y, "Rebel attack", rules.rebel_attack_damage);
				}
			}
		}
	}
};

function spawnMerchant() {
	var ry = Math.floor(Math.random() * 20);
//	debugLog("trying to spawn merchant at " + xy_str(0, ry));
	if (cellIsWater(0, ry)) { // What if cell is occupied by boat?
		state.merchant = {
			active: true,
			x: 0, y: ry,
			gold: rules.merchant_gold,
			last_dock: 0,
			blocked: {},
			moves: {},
		};
		debugLog("Merchant spawned at row " + ry);
		drawCell(0, ry);
		sfx("merchant");
		alert("\x01g\x01hMerchant voyage sighted in the West!");
		return true;
	}
	debugLog("Could NOT spawn merchant at row " + ry);
	return true;
}

function spawnPirate() {
	var ry = Math.floor(Math.random() * 20);
//	debugLog("trying to spawn pirate at " + xy_str(0, ry));
	if (cellIsWater(MAP_RIGHT_COL, ry)
		&& !cellIsOccupied(MAP_RIGHT_COL, ry)) {
		state.pirate.push({
			x: MAP_RIGHT_COL, y: ry,
			gold: rules.pirate_gold,
			last_attack: 0,
			blocked: {},
			moves: {}
		});
		debugLog("Pirate spawned at row " + ry);
		drawCell(MAP_RIGHT_COL, ry);
		sfx("pirates");
		alert("\x01r\x01hArgh, be wary Matey!  Pirates spied in the East!");
		return true;
	}
	debugLog("Could NOT spawn pirate at row " + ry);
	return false;
}

function spawnStorm() {
	state.storm.active = true;
	state.storm.x = MAP_RIGHT_COL + 1;
	state.storm.y = Math.floor((MAP_MID_ROW / 2) + (Math.random() * (MAP_HEIGHT * 0.60)));
	state.storm.bias = (Math.random() - Math.random()) * 1.5;
	sfx("storm");
	alert("\x01n\x01hSevere storm warning!");
	debugLog("storm spawned at row " + state.storm.y
		+ " with bias " + state.storm.bias);
}

function spawnRain() {
	state.rain.active = true;
	sfx("rain");
	state.rain.y = -1;
	state.rain.x = 3 + Math.floor(Math.random() * (MAP_WIDTH - 3));
	state.rain.bias = (Math.random() - Math.random()) * 3.0;
	debugLog("rain spawned at column " + state.rain.x
		+ " with bias " + state.rain.bias);
}

function spawnWave() {
	var newWave = {
		x: Math.floor(Math.random() * MAP_WIDTH * 0.75),
		y: Math.floor(Math.random() * MAP_HEIGHT),
		length: 1
	};
	if (map[newWave.y][newWave.x] != WATER)
		newWave.x = -1;
	state.waves.push(newWave);
//	debugLog("wave spawned at " + xy_str(newWave) + " with length " + newWave.length);
	return true;
}

function count(arr, val) {
	var total = 0;
	for(var i = 0; i < arr.length; ++i)
		if(arr[i] === val) ++total;
	return total;
}

function avoidStuff(ship, eastward, objects) {
	debugLog((eastward ? "merchant" : "pirate") + " avoiding land from " + xy_str(ship));

	var x = Math.floor(ship.x);
	var y = Math.floor(ship.y);

	ship.blocked[xy_pair(x, y)] = 1;

	var moves = [];
	if (eastward) {
		if (y < MAP_MID_ROW)
			moves.push("NE", "SE", "N");
		else
			moves.push("SE", "NE", "S");
		if (Math.random() < 0.5)
			moves.push("SW", "NW");
		else
			moves.push("NW", "SW");
		if (y < MAP_MID_ROW)
			moves.push("S");
		else
			moves.push("N");
		moves.push("W");
	} else { // westward
		if (y < MAP_MID_ROW)
			moves.push("NW", "SW", "N");
		else
			moves.push("SW", "NW", "S");
		if (Math.random() < 0.5)
			moves.push("SE", "NE");
		else
			moves.push("NE", "SE");
		if (y < MAP_MID_ROW)
			moves.push("S");
		else
			moves.push("N");
		moves.push("E");
	}
//	debugLog((eastward ? "merchant" : "pirate") + " considering moves " + moves
//		+ " from " + x + " x " + y);
	var move;
	while ((move = moves.shift()) != undefined) {
//		debugLog((eastward ? "merchant" : "pirate") + " considering move " + move
//			+ " from " + x + " x " + y);
		var key = xy_pair(x, y) + move;
		if (ship.moves[key]) { // Don't repeat any move already made
//			debugLog("skipping repeated move: " + key);
			continue;
		}
		var nx = x, ny = y;
		switch(move) {
			case "N":
				--ny;
				break;
			case "S":
				++ny;
				break;
			case "E":
				++nx;
				break;
			case "W":
				--nx;
				break;
			case "NE":
				--ny;
				++nx;
				break;
			case "SE":
				++ny;
				++nx;
				break;
			case "NW":
				--ny;
				--nx;
				break;
			case "SW":
				++ny;
				--nx;
				break;
		}
		if (ny < MAP_TOP_ROW || ny > MAP_BOTTOM_ROW)
			continue;
		if (nx < MAP_LEFT_COL || nx > MAP_RIGHT_COL)
			continue;
		debugLog("attempt to avoid stuff with " + key + " move to " + xy_str(nx, ny));
		if (cellIsWater(nx, ny) && (!objects || !objects[ny][nx])) {
			debugLog("successful avoidance via " + key + " move to " + xy_str(nx, ny));
			if (ship.moves[key])
				ship.moves[key]++;
			else
				ship.moves[key] = 1;
			ship.y = ny;
			ship.x = nx;
			return true;
		}
	}
	return false;
}

function compareXY(a, b) {
	return Math.max(Math.abs(Math.floor(a.x) - Math.floor(b.x))
		, Math.abs(Math.floor(a.y) - Math.floor(b.y)));
}

function pathBetween(a, b, ter) {
	var coord_search = true;
	if (typeof b == "object") {
		if (compareXY(a, b) == 0)
			return true;
	} else {
		coord_search = false;
	}
	var visited = {};
	var stack = [[a.x, a.y]];
	while (stack.length > 0) {
		var curr = stack.pop();
		var cx = curr[0]
		var cy = curr[1]
		var key = cx + "," + cy;
		if (visited[key])
			continue;
		visited[key] = true;
		if (coord_search) {
			if (cx === b.x && cy === b.y)
				return true;
		} else { // Search by item type
			if (itemMap[cy][cx] == b)
				return true;
		}
		var dirs = [
			[0, 1],
			[0, -1],
			[1, 0],
			[-1, 0]
		];
		for (var i = 0; i < dirs.length; i++) {
			var nx = cx + dirs[i][0],
				ny = cy + dirs[i][1];
			if (cellOnMap(nx, ny)) {
				if (coord_search) {
					if (ter == WATER) {
						if (map[ny][nx] == WATER)
							stack.push([nx, ny]);
					} else {
						// Path can travel through Land OR Bridges
						if (map[ny][nx] !== WATER || itemMap[ny][nx] === ITEM_BRIDGE)
							stack.push([nx, ny]);
					}
				} else {
//					debugLog("item at " + xy_str(nx, ny) + " = " + itemMap[ny][nx]);
					if (itemMap[ny][nx] === b)
						return true;
					if (b === ITEM_DOCK && itemMap[ny][nx] === ITEM_BRIDGE) {
						stack.push([nx, ny]);
					}
				}
			}
		}
	}
	return false;
}

function findPathToHomeland(x, y) {
	if (!state.homeland)
		return cellIsLand(x, y);
	if (typeof x != "object")
		x = { x: x, y: y };
	return pathBetween(x, state.homeland, LAND);
}

function pathToHomeland(x, y) {
	if (!state.homeland)
		return cellIsLand(x, y);
	if (typeof x == "object") {
		y = x.y;
		x = x.x;
	}
	return homelandMap[y][x];
}

function pathToDock(x, y) {
	if (typeof x != "object")
		x = { x: x, y: y };
	return pathBetween(x, state.homeland, LAND) && pathBetween(x, ITEM_DOCK);
}

function handleWeather() {
	var oldStorm = {
		x: Math.floor(state.storm.x),
		y: Math.floor(state.storm.y),
		active: state.storm.active
	};
	var oldRain = {
		x: Math.floor(state.rain.x),
		y: Math.floor(state.rain.y),
		active: state.rain.active
	};

	// Storms (E->W)
	if (state.storm.active) {
		var ox = state.storm.x;
		state.storm.x -= Math.random() * rules.storm_speed;
		if (Math.floor(ox) != Math.floor(state.storm.x)) {
			if (Math.random() < 0.5)
				state.storm.y += state.storm.bias;
		}
		var sx = Math.floor(state.storm.x),
			sy = Math.floor(state.storm.y);
		if (sx < MAP_LEFT_COL || sy < MAP_TOP_ROW || sy > MAP_BOTTOM_ROW) {
			state.storm.active = false;
			forceScrub(0, sy, 2);
		}
		else if (itemMap[sy][sx]) {
			sfx("lost");
			announce("\x01h\x01rStorm destroyed " + item_list[itemMap[sy][sx]].name + "!");
			destroyItem(sx, sy);
		}
		else if (state.merchant.active
			&& compareXY(state.merchant, state.storm) == 0) {
			sfx("lost");
			announce("\x01h\x01rStorm destroyed Merchant ship!");
			state.merchant.active = false;
		}
		else {
			for (var pi = state.pirate.length - 1; pi >= 0; --pi) {
				if (compareXY(state.pirate[pi], state.storm) == 0) {
					sfx("sunk");
					announce("\x01h\x01gStorm destroyed Pirate ship!");
					state.pirate.splice(pi, 1);
				}
			}
		}
	}
	else if (Math.random() < rules.storm_potential)
		spawnStorm();

	// Redraw Storm
	if (oldStorm.active)
		for (var dx = -1; dx <= 1; dx++)
			for (var dy = -1; dy <= 1; dy++)
				drawCell(oldStorm.x + dx, oldStorm.y + dy);
	if (state.storm.active) {
		var nsx = Math.floor(state.storm.x),
			nsy = Math.floor(state.storm.y);
		for (var dx = -1; dx <= 1; dx++)
			for (var dy = -1; dy <= 1; dy++)
				drawCell(nsx + dx, nsy + dy);
	}

	// Rain clouds (N->S)
	if (state.rain.active) {
		var oy = state.rain.y;
		state.rain.y += Math.random() * rules.rain_speed;
		if (Math.floor(oy) != Math.floor(state.rain.y)) {
			if (Math.random() < 0.5)
				state.rain.x += state.rain.bias;
		}
		var rx = Math.floor(state.rain.x),
			ry = Math.floor(state.rain.y);
		// rain storm purposely starts at y=-1, so don't use cellOnMap() here
		if (ry > MAP_BOTTOM_ROW || rx < MAP_LEFT_COL || rx > MAP_RIGHT_COL) {
			state.rain.active = false;
			forceScrub(0, Math.floor(ry), 2);
		}
	}
	else if (Math.random() < rules.rain_potential)
		spawnRain();

	// Redraw Rain
	if (oldRain.active)
		for (var dx = -2; dx <= 2; dx++)
			for (var dy = 0; dy <= 1; dy++)
				drawCell(oldRain.x + dx, oldRain.y + dy);
	if (state.rain.active) {
		var nrx = Math.floor(state.rain.x),
			nry = Math.floor(state.rain.y);
		for (var dx = -2; dx <= 2; dx++)
			for (var dy = 0; dy <= 1; dy++)
				drawCell(nrx + dx, nry + dy);
	}

	// Waves (W->E)
	for (var i = state.waves.length - 1; i >= 0; i--) {
		var wave = state.waves[i];
		if (map[wave.y][wave.x + 1] !== WATER)
			wave.length--;
		else {
			wave.x++;
			if (wave.length < rules.wave_min_width || Math.random() < rules.wave_increase_potential)
				wave.length++;
			else if (wave.length > rules.wave_min_width && Math.random() < rules.wave_decrease_potential)
				wave.length--;
		}
		if (wave.length < 1 || wave.x - wave.length >= MAP_RIGHT_COL)
			state.waves.splice(i, 1);
		drawRow(wave.x - (wave.length + 1), wave.y, wave.length + 1);
	}
	if (state.waves.length < 1 || Math.random() < rules.wave_potential)
		spawnWave();
}

function moveFish() {
	// Fish
	// Iterate backwards through the fish pool so we can safely remove caught fish
	for (var i = state.fishPool.length - 1; i >= 0; i--) {
		var f = state.fishPool[i];
		if (Math.random() < rules.fish_death_potential)
			--f.count;
		else if (Math.random() < rules.fish_birth_potential)
			++f.count;
		if (f.count < 1) {
			state.fishPool.splice(i, 1); // Fish are all gone
			continue;
		}
		if (cellIsOccupied(f.x, f.y) || Math.random() < rules.fish_move_potential) {
			var oldX = f.x,
				oldY = f.y;
			var nx = f.x + (random(3) - 1);
			var ny = f.y + (random(3) - 1);
			// If fish leaves map, remove it
			if (!cellOnMap(nx, ny) || Math.random() < rules.fish_respawn_potential) {
				state.fishPool.splice(i, 1);
				drawCell(oldX, oldY);
				continue;
			}
			// Move if target is water
//			debugLog("trying to move fish to " + xy_str(nx, ny));
			if (cellIsWater(nx, ny)) {
				if (nx !== f.x) // face the way it swims
					f.east = nx > f.x;
				f.x = nx;
				f.y = ny;
				drawCell(oldX, oldY);
				drawCell(f.x, f.y);
			}
		}
		// Check for Trawlers nearby
		trawler_check:
		for (var dx = -1; dx <= 1; dx++) {
			for (var dy = -1; dy <= 1; dy++) {
				var tx = f.x + dx,
					ty = f.y + dy;
				if (cellOnMap(tx, ty)) {
					if (itemAt(tx, ty) === ITEM_TRAWLER && Math.random() < rules.fish_catch_potential) {
						var count = Math.min(1 + random(rules.fish_catch_max), f.count);
						state.food += Math.floor(rules.fish_food_value * count);
						if (!state.martialLaw)
							state.gold += Math.floor(rules.fish_gold_value * count);
						drawCell(f.x, f.y, BLINK);
						pendingUpdate.push(f);
						sfx("fish");
						alert("\x01h\x01gFish caught!");
						f.count -= count;
						if (f.count < 1) {
							state.fishPool.splice(i, 1); // Fish is caught
							break trawler_check;
						} else
							debugLog(JSON.stringify(f));
					}
				}
			}
		}
	}
}

function moveMerchant()
{
	var oldMerc = {
		x: Math.floor(state.merchant.x),
		y: Math.floor(state.merchant.y),
		active: state.merchant.active
	};
	var docked = false;

	// Merchant (West to East)
	if (state.merchant.active) {
		debugLog("Merchant active at " + xy_str(state.merchant));
		if (!state.martialLaw)
			state.gold += rules.merchant_turn_gold_value;
		var move_key = xy_pair(state.merchant) + "E";
		var nx = state.merchant.x;
		var ny = state.merchant.y;
		if (onWave(state.merchant))
			nx += rules.merchant_speed * 2.0;
		else
			nx += rules.merchant_speed;
		debugLog("Merchant considering move to " + xy_str(nx, ny));
		var mx = Math.floor(nx),
			my = Math.floor(ny);
		if (cellIsSame(state.merchant, {x:mx, y:my})) { // fractional move
			state.merchant.x = nx;
			state.merchant.y = ny;
			debugLog("Merchant fractional move to " + xy_str(state.merchant));
		}
		else if (mx > MAP_RIGHT_COL) {
			state.merchant.active = false;
			if (!state.martialLaw && state.merchant.gold > 0) {
				state.gold += state.merchant.gold;
				sfx("trade");
				announce("\x01h\x01yInternational Trade Successful! +\x01w$" + state.merchant.gold);
				state.stats.intlTrades++;
			}
			forceScrub(mx, my, 1);
		}
		else if (cellIsWater(mx, my) && !itemAt(mx, my) && pathToDock(mx, my)) {
			state.merchant.x = nx;
			state.merchant.y = ny;
			debugLog("Merchant moved to dock " + xy_str(state.merchant));
			if (!state.martialLaw && state.merchant.gold && state.turn - state.merchant.last_dock >= rules.merchant_dock_interval) {
				var amt = Math.min(state.merchant.gold, rules.merchant_dock_bonus);
				state.gold += amt;
				sfx("trade");
				announce("\x01h\x01yMerchant Docked and Traded Successfully! +\x01w$" + amt);
				state.stats.dockTrades++;
				state.merchant.gold -= amt;
				if (state.merchant.gold < 1) {
					state.merchant.active = false;
					forceScrub(mx, my, 1);
				} else {
					docked = true;
					state.merchant.last_dock = state.turn;
				}
			}
		}
		else if (cellIsLand(mx, my) || nonBridgeItemAt(mx, my) // Can't use cellIsOccupied here
			|| state.merchant.blocked[xy_pair(mx, my)]
			|| state.merchant.moves[move_key]) { // Don't repeat any move already made
			debugLog("Merchant trying to avoid stuff from " + xy_str(state.merchant));
			// Try to move up or down around a coast line
			if (!avoidStuff(state.merchant, /* eastward: */true, itemMap)) {
				debugLog("MERCHANT BEACHED at " + xy_str(state.merchant));
				sfx("lost");
				alert("Merchant ship run aground and sunk");
				if (debug_enabled) console.getkey();
				state.merchant.active = false;
			} else {
				debugLog("Merchant successfully avoided stuff by moving from " 
					+ xy_str(state.merchant) + " to " + xy_str(nx, ny));
			}
			forceScrub(mx, my, 1);
			debugLog("Merchant moves: " + JSON.stringify(state.merchant.moves));
		} else {
			state.merchant.moves[move_key] = 1;
			state.merchant.x = nx;
			state.merchant.y = ny;
			debugLog("Merchant successful move to open water at " + xy_str(state.merchant));
		}
	}
	else if (Math.random() < rules.merchant_spawn_potential)
		spawnMerchant();

	if (oldMerc.active) forceScrub(oldMerc.x, oldMerc.y, 1);
	if (state.merchant.active) forceScrub(state.merchant.x, state.merchant.y, 1);
	if (docked) {
		var dx = Math.floor(state.merchant.x),
			dy = Math.floor(state.merchant.y);
		drawCell(dx, dy, BLINK);
		drawCell(dx - 1, dy, BLINK);
		pendingUpdate.push({ x: dx, y: dy });
		pendingUpdate.push({ x: dx - 1, y: dy });
	}
}

function movePirate() {

	for (var pi = state.pirate.length - 1; pi >= 0; --pi) {
		var pirate = state.pirate[pi];

		if (pirate.attack)
			continue;

		if (!onWave(pirate)) {
			var px = Math.floor(pirate.x);
			var py = Math.floor(pirate.y);

			// Pirate pursues Merchant ship (to the West, North, or South)
			if (state.merchant.active && state.merchant.x <= px) {
				var mx = Math.floor(state.merchant.x);
				var my = Math.floor(state.merchant.y);
				var dist = Math.sqrt(Math.pow(mx - px, 2) + Math.pow(my - py, 2));
				if (dist <= rules.pirate_max_pursuit_dist) {
					var nx = px + (mx > px ? 1 : (mx < px ? -1 : 0)),
						ny = py + (my > py ? 1 : (my < py ? -1 : 0));
					if (cellOnMap(nx, ny) && !cellIsLand(nx, ny) && !cellIsOccupied(nx, ny)) {
						pirate.x = nx;
						pirate.y = ny;
						drawCell(nx, ny);
						drawCell(nx + 1, ny);
						drawCell(px, py);
						drawCell(px + 1, py);
						continue;
					}
				}
			}

			// Pirate pursues nearest Trawler (to the West, North, or South)
			var trawlers = getArrayOfItems(ITEM_TRAWLER);
			if (trawlers.length) {
				var target = [];
				for (var t = 0; t < trawlers.length; ++t) {
					var trawler = trawlers[t];
					var dist = objDist(pirate, trawler);
					debugLog("Trawler " + xy_str(trawler) + " dist from pirate: " + dist);
					if (trawler.x > px || dist > rules.pirate_max_pursuit_dist) // too far away
						continue;
					target.push({ x:trawler.x, y:trawler.y, dist: dist });
				}
				if (target.length) {
					target.sort(function (a, b) { return b.dist - a.dist; });
					var t = target.pop();
					if (t.dist >= 2) {
						var nx = px + (t.x > px ? 1 : (t.x < px ? -1 : 0)),
							ny = py + (t.y > py ? 1 : (t.y < py ? -1 : 0));
						debugLog("Pirate pursuing trawler at " + xy_str(t) + " by moving to " + xy_str(nx, ny));
						if (cellIsWater(nx, ny) && !pirate.blocked[xy_pair(nx, ny)] && !itemAt(nx, ny)) {
							pirate.x = nx;
							pirate.y = ny;
							drawCell(nx, ny);
							drawCell(nx + 1, ny);
							drawCell(px, py);
							drawCell(px + 1, py);
							continue;
						}
						debugLog(xy_str(nx, ny) + " blocking pirate move");
					}
				}
			}
		}

		// Pirate general hunt/escape progress (East to West)

		var oldPirate = {
			x: Math.floor(pirate.x),
			y: Math.floor(pirate.y),
		};

		var move_key = xy_pair(pirate) + "W";
		var nx = pirate.x;
		var ny = pirate.y;
		if (onWave(pirate))
			nx -= rules.pirate_speed / 2;
		else
			nx -= rules.pirate_speed;
		var px = Math.floor(nx),
			py = Math.floor(ny);
		debugLog("trying to move pirate from " + xy_str(pirate));
		if (cellIsSame(pirate, {x:nx, y:ny})) { // fractional move
			pirate.x = nx;
			pirate.y = ny;
			continue;
		}
		if (px < MAP_LEFT_COL) {
			if (pirate.gold > 0) {
				var penalty = Math.floor(pirate.gold * rules.pirate_escape_penalty_multiplier);
				state.gold = Math.max(0, state.gold - penalty);
				state.stats.piratesEscaped++;
				sfx("plunder");
				announce("\x01h\x01rPirates escaped with loot ($" + pirate.gold + ") penalized -\x01w$" + penalty);
			}
			state.pirate.splice(pi, 1);
			forceScrub(0, py, 1);
			continue;
		}
		if (!cellIsWater(px, py)
			|| pirate.blocked[xy_pair(px, py)]
			|| pirate.moves[move_key]) {
	//			debugLog(xy_str(px, py) + " is not water: " + map[py][px]);
			// Try to move up or down around a coast line
			if (!avoidStuff(pirate, /* eastward: */false)) {
				debugLog("PIRATE BEACHED at " + xy_str(pirate) + " after moves " + JSON.stringify(pirate.moves));
				sfx("sunk");
				alert("Pirate ship run aground and sunk");
				if (debug_enabled) console.getkey();
				state.pirate.splice(pi, 1);
				forceScrub(px, py, 1);
			}
			debugLog("Pirate moves: " + JSON.stringify(pirate.moves));
		}
		else {
			pirate.moves[move_key] = 1;
			pirate.x = nx;
			pirate.y = ny;
			debugLog("pirate moved successfully to open water at " + xy_str(pirate));
		}

		// Redraw
		forceScrub(oldPirate.x, oldPirate.y, 1);
		forceScrub(pirate.x, pirate.y, 1);
	}

	if (state.pirate.length < rules.max_pirates) {
		if (Math.random() < rules.pirate_spawn_potential)
			if (!spawnPirate())
				spawnPirate();
	}
}

function moveEntities() {
	handlePatrols();
	pirateAttack();
	movePirate();
	moveTrawlers();
	moveFish();
	spawnFish(); // Replenish the pool
	moveMerchant();
	handleRebels(); // Check for Rebel uprisings
};

// --- SCORING & UI ---
function calculateScore() {
	return (state.pop * 10)
			+ Math.floor(state.gold / 10)
			+ Math.floor(state.food) - (state.rebels * 5);
};

function getRank() {
	if (state.rebels            >=     90) return "Minister of Madness";
	if (state.rebels            >=     75) return "Mayor of Mayhem";
	if (state.rebels            >=     50) return "Dictator of Deplorables";
	if (state.stats.piratesSunk >=     10) return "Grand Admiral";
	if (state.stats.intlTrades  >=     10) return "Merchant Prince";
	if (state.stats.dockTrades  >=     10) return "Port Authority";
	if (state.pop               >=   1000) return "Metropolitan Visionary";
	if (state.food              >= 100000) return "Harvester of Bounty";
	if (state.gold              >= 100000) return "Hoarder of Treasures";
	return "Local Magistrate";
};

var TITLES = [
	{ min: 50000, name: "Deity of the Archipelago" },
	{ min: 20000, name: "Loveable Luminary" },
    { min: 10000, name: "Pioneer of Patriots" },
    { min: 7500,  name: "Father of Freedom" },
    { min: 5000,  name: "Founder of Nations" },
    { min: 3000,  name: "Benevolent Governor" },
    { min: 1500,  name: "Island Overseer" },
    { min: 500,   name: "Tattered Refugee" },
    { min: 0,     name: "Despotic Exile" },
];

function getRetirementTitle(score) {
    for (var i = 0; i < TITLES.length; i++) {
        if (score >= TITLES[i].min)
			return TITLES[i].name;
    }
    return "Absentee Administrator";
};

function cond_cleartoeol() {
	if (console.current_column) console.cleartoeol();
}

function abbrevNum(val) {
	return val > 999 ? format("%1.1fK", val / 1000) : val;
}

var last_gold;
var last_food;
var last_pop;
var last_cap;
var last_reb;

// The lightbar over the command list (toggled with Tab)
var command = {
	active: false,	// arrow keys move the lightbar, not the map cursor
	index: 0,		// selected entry in list
	key: undefined,	// selected entry's key, to follow it as the list changes
	list: []		// { row, key, text } from drawUI(): the selectable commands
};
const COMMAND_WIDTH = 80 - LEGEND_COL;

// Draw the command list in rows first..last-1, the selected command
// highlighted when the lightbar is active (an entry without a key is shown
// but can't be selected)
function drawCommands(first, last, entries) {
	var list = entries.filter(function(e) { return e.key !== undefined; });
	var index = -1;
	for (var i = 0; i < list.length; ++i)
		if (list[i].key === command.key)
			index = i;
	if (index < 0)
		index = Math.min(command.index, list.length - 1);
	command.list = list;
	command.index = index;
	command.key = list[index].key;
	// The Tab hint shares the row of the shortest entry it fits beside
	var tab_hint = command.active ? "  \x01n\x01h\x01k[Tab] Map" : "  \x01n\x01h\x01k[Tab] Menu";
	var hint_entry;
	for (var i = 0; i < entries.length; ++i) {
		var len = strip_ctrl(entries[i].text).length;
		if (len + strip_ctrl(tab_hint).length <= COMMAND_WIDTH
			&& (!hint_entry || len < strip_ctrl(hint_entry.text).length))
			hint_entry = entries[i];
	}
	for (var r = first; r < last; ++r) {
		console.gotoxy(LEGEND_COL, r);
		for (var i = 0; i < entries.length; ++i) {
			if (entries[i].row !== r)
				continue;
			var hint = (entries[i] === hint_entry) ? tab_hint : "";
			if (command.active && entries[i] === list[index]) {
				console.attributes = BG_CYAN | WHITE | HIGH;
				console.print(format("%-*s", COMMAND_WIDTH - strip_ctrl(hint).length
					, strip_ctrl(entries[i].text)));
			} else
				console.putmsg(entries[i].text);
			console.putmsg(hint);
		}
		console.attributes = LIGHTGRAY;
		cond_cleartoeol(); // a full-width entry has wrapped to the next row
	}
}

// Move the lightbar by delta entries, wrapping at the ends
function moveCommand(delta) {
	var count = command.list.length;
	command.index = (command.index + delta + count) % count;
	command.key = command.list[command.index].key;
}

function drawUI(verbose) {
	var lx = LEGEND_COL;
	var ly = 1;

	console.aborted = false;
	var item_key = itemMap[state.cursor.y][state.cursor.x];

	if (verbose > 1) {
		console.gotoxy(lx, ly++);
		console.putmsg("\x01n\x01c  Items     Health");
		console.attributes = LIGHTGRAY;
		for (var i in item_list) {
			console.gotoxy(lx, ly++);
			var item = item_list[i];
			console.attributes = item.attr || (WHITE | HIGH);
			console.print(item.char);
			if (i == item_key)
				console.attributes = HIGH | WHITE;
			else if (item_key)
				console.attributes = HIGH | BLACK;
			else
				console.attributes = LIGHTGRAY;
			console.print(" " + item.name);
		}
	}
	// Item health
	var ly = 2;
	for (var i in item_list) {
		console.attributes = WHITE | HIGH;
		console.gotoxy(lx + 11, ly);
		console.cleartoeol();
		if (!item_key && item_list[i].count)
			console.print(format("%3ux", item_list[i].count));
		if ((!item_key && item_list[i].count) || i == item_key) {
			console.gotoxy(lx + 15, ly);
			if (!rules.item[i].max_damage)
				console.print(" N/A");
			else {
				var health = itemHealth(item_key ? state.cursor : i);
				if (item_list[i].count) {
					if (health < 0.33)
						console.attributes = RED | HIGH;
					if (health < 0.15)
						console.attributes |= BLINK;
				}
				console.print(format("%3u%%", 100.0 * health));
			}
		}
		ly++;
	}

	var build_attr = "";
	var demo_attr = "";
	var demo_cost = "";
	if (item_key) {
		demo_attr = "\x01h";
		demo_cost = "\x01r\x01h$" + itemDemoCost(item_key);
	} else
		build_attr = "\x01h";
	ly = Object.keys(item_list).length + 2;
	console.gotoxy(lx, ly++);
	var pi = cellPirateIndex(state.cursor);
	if (pi >= 0)
		console.putmsg(" \x01r\x01hPirate w/\x01w$" + state.pirate[pi].gold);
	else if (state.merchant.active && cellIsSame(state.cursor, state.merchant))
		console.putmsg(" \x01y\x01hMerchant w/\x01w$" + state.merchant.gold);
	else if (cellFishCount(state.cursor) > 0)
		console.putmsg("  \x01g\x01hSigns of Fish");
	cond_cleartoeol();

	// Commands, one per row (a row is left blank when its command isn't
	// available, so the others stay put)
	var entries = [];
	var row = ly;
	var add = function(key, text) {
		entries.push({ row: row, key: key, text: text });
	};
	if (state.in_progress && itemIsBoat(item_key))
		add('L', "\x01n[\x01hL\x01n]" + (anchorMap[state.cursor.y][state.cursor.x] ? "ift" : "ower") + " Anchor");
	else if (state.in_progress && item_key)
		add(KEY_DEL, "\x01n[" + demo_attr + "Del\x01n] Demolish " + demo_cost);
	else if (!state.started || state.in_progress)
		add('\r', "\x01n[" + build_attr + "Enter\x01n] Build Item");
	row++;
	if (state.in_progress && !item_key && state.lastbuilt)
		add(' ', "\x01n[" + build_attr + "Spc\x01n] " + item_list[state.lastbuilt].name
			+ " \x01y\x01h$" + rules.item[state.lastbuilt].cost);
	row++;
	if (state.in_progress)
		add(undefined, "\x01n[\x01h+\x01n/\x01h-\x01n] Adjust Speed"); // two keys: not in the lightbar
	row++;
	if (state.log.length)
		add('N', "\x01n[\x01hN\x01n]ews");
	row++;
	if (state.in_progress)
		add('M', "\x01n[\x01hM\x01n]artial Law: " + (state.martialLaw > 0 ? ("\x01h\x01r" + state.martialLaw) : "\x01nOFF"));
	row++;
	add('?', "\x01n[\x01h?\x01n] Help");
	row++;
	add('Q', "\x01n[\x01hQ\x01n]uit" + (state.in_progress ? "/Pause Game" : ""));
	row++;
	drawCommands(ly, row, entries);

	if (verbose) {

		console.gotoxy(1, MAP_HEIGHT + 1);
		console.attributes = BG_BLACK | LIGHTGRAY;
		const up_arrow = "\x01-\x01g\x18";
		const dn_arrow = "\x01-\x01r\x19";
		var gold_dir = " ";
		if (last_gold !== undefined) {
			if (state.gold > last_gold)
				gold_dir = up_arrow;
			else if (state.gold < last_gold)
				gold_dir = dn_arrow;
		}
		var food_dir = " ";
		if (last_food !== undefined) {
			if (state.food > last_food)
				food_dir = up_arrow;
			else if (state.food < last_food)
				food_dir = dn_arrow;
		}
		var pop_dir = " ";
		if (last_pop !== undefined) {
			if (state.pop > last_pop)
				pop_dir = up_arrow;
			else if (state.pop < last_pop)
				pop_dir = dn_arrow;
		}
		var cap_dir = " ";
		if (last_cap !== undefined) {
			if (state.popCap > last_cap)
				cap_dir = up_arrow;
			else if (state.popCap < last_cap)
				cap_dir = dn_arrow;
		}
		var reb_dir = " ";
		if (last_reb !== undefined) {
			if (state.rebels > last_reb)
				reb_dir = "\x01-\x01r\x18";
			else if (state.rebels < last_reb)
				reb_dir = "\x01-\x01g\x19";
		}
		var gold = abbrevNum(state.gold);
		var food = abbrevNum(state.food);
		var pop = abbrevNum(state.pop);
		var popCap = abbrevNum(state.popCap);
		var turn = format("%1.1f", state.turn / 10);
		if (state.turn % 10 == 0)
			turn = state.turn / 10;
		console.putmsg(format(
			"\x01n\x01h\x01yGold\x01h\x01k: %s%s%s " +
			"\x01n\x01h\x01gFood\x01h\x01k: %s%s%s " +
			"\x01n\x01h\x01wPop\x01h\x01k:%s\x01n%s\x01h\x01k/%s%s%s " +
			"\x01n\x01h\x01wReb\x01h\x01k: %s%2d%%%s " +
			"\x01n\x01h\x01cRnd\x01h\x01k: %s%s\x01h\x01k/\x01n%d\x01>"
			, state.gold < state.popCap ? "\x01r" : "\x01n"
			, gold
			, gold_dir
			, state.started && state.food < state.pop ? (state.food < state.pop / 2 ? "\x01h\x01r\x01i" : "\x01h\x01r") : "\x01n"
			, food
			, food_dir
			, pop_dir
			, pop
			, state.started && state.pop >= state.popCap ? "\x01r\x01i" : "\x01n"
			, popCap
			, cap_dir
			, state.rebels >= rules.rebel_attack_threshold
				? (state.rebels >= rules.rebel_mutiny_threshold ? "\x01r\x01i" : "\x01r") : "\x01n"
			, state.rebels
			, reb_dir
			, state.turn / 10 >= (rules.max_turns - 1) / 10 ? "\x01r" : "\x01n"
			, turn, rules.max_turns / 10));
		console.cleartoeol();
		var msg_index = 0;
		for (var i = 0; i < MAX_MSGS; ++i) {
			console.gotoxy(1, MAP_HEIGHT + 2 + i);
			if (state.msg.length >= MAX_MSGS - i) {
				console.putmsg("\x01n\x01h" + state.msg[msg_index].txt);
				if (state.msg[msg_index].repeat > 0)
					console.print(" [x" + (state.msg[msg_index].repeat + 1) + "]");
				msg_index++;
			}
			console.cleartoeol();
		}
	}
	hideCursor();
};

function buildItem(type) {
	var item = item_list[type];
	if (!item) {
		debugLog("buildItem() called with " + typeof item + ": " + item);
		return false;
	}
	if (cellIsOccupied(state.cursor.x, state.cursor.y)) {
		alarm();
		alert("Space already occupied!");
		return false;
	}
	var ter = map[state.cursor.y][state.cursor.x];
	if (!((ter !== WATER && rules.item[type].land) || (ter === WATER && rules.item[type].sea))) {
		alarm();
		alert("Wrong terrain to build " + item.name);
		return false;
	}
	if (type == ITEM_DOCK) {
		if (!cellIsWater(state.cursor.x - 1, state.cursor.y)
			&& !cellIsWater(state.cursor.x + 1, state.cursor.y)
			&& !cellIsWater(state.cursor.x, state.cursor.y - 1)
			&& !cellIsWater(state.cursor.x, state.cursor.y + 1)) {
			alarm();
			alert("Docks should be built near water");
			return false;
		}
	}
	if (itemIsBoat(type)) {
		if (!pathToDock(state.cursor)) {
			alarm();
			alert("Need a nearby Dock or Pier to build " + item.name);
			return false;
		}
	} else if (!findPathToHomeland(state.cursor)) {
		alert("No connection to Homeland (build a bridge?)");
		return false;
	}
	if (type == ITEM_BRIDGE) {
		if (state.cursor.y < 1
			|| state.cursor.x < 1
			|| state.cursor.y >= MAP_BOTTOM_ROW
			|| state.cursor.x >= MAP_RIGHT_COL) { // Keep bridges away from edges
			alert("Cannot build " + item.name + " there");
			return false;
		}
	}
	if (state.gold < rules.item[type].cost) {
		alarm();
		alert("Need $" + rules.item[type].cost + " to build " + item.name);
		return false;
	}
	state.gold -= rules.item[type].cost;
	itemMap[state.cursor.y][state.cursor.x] = type;
	damageMap[state.cursor.y][state.cursor.x] = 0;
	anchorMap[state.cursor.y][state.cursor.x] = 1;
	forceScrub(state.cursor.x, state.cursor.y, 1);
	state.lastbuilt = type;
	var msg = "Built " + item.name + " -$" + rules.item[type].cost;
	if (ter != WATER && !state.homeland) {
		state.homeland = { x: state.cursor.x, y: state.cursor.y };
		msg += " and Homeland claimed!";
		assessHomeland();
		refreshMap();
	}
	else if (type == ITEM_BRIDGE) {
		assessHomeland();
		refreshMap();
	}
	sfx("build");
	alert(msg);
	++state.stats[type].built;
	if (itemIsBoat(type) && state.stats[type].built == 1)
		alert("\x01n\x01c(\x01hL\x01n\x01c)ift anchor to \x01h" + (type == ITEM_PTBOAT ? "patrol/pursue/escort" : "trawl for fish"));
	drawUI(/* verbosity: */1);
	state.started = true;
	state.in_progress = true;
	assessItems(/* add damage: */false);
	return true;
}

function damageItem(x, y, cause, count) {
	var destroyed = false;
	debugLog(cause + " damaging item at " + xy_str(x, y));
	var item = itemAt(x,y);
	setDamage(x, y, damageMap[y][x] + (count || 1));
	if (damageMap[y][x] > rules.item[item].max_damage) {
		drawCell(x, y, BLINK);
		pendingUpdate.push({ x: x, y: y});
		destroyed = destroyItem(x, y);
	}
	if (destroyed) {
		sfx("lost");
		announce("\x01r\x01h" + cause + " damaged and destroyed " + item_list[item].name + "!");
	} else
		alert(cause + " damaged " + item_list[item].name + "!");
	return destroyed;
}

function destroyItem(x, y) {
	var item = itemMap[y][x];
	if (!item) {
		debugLog("No item to destroy at " + xy_str(x, y));
		return false;
	}
	itemMap[y][x] = "";
	damageMap[y][x] = 0;
	anchorMap[y][x] = 0;
	if (item == ITEM_BRIDGE) {
		assessHomeland();
		refreshScreen(false);
	}
	return true;
}

function showBuildMenu() {
	var menuX = 6,
		menuY = 3;

	console.aborted = false;
	for (var i = 0; i < 16; i++) {
		console.gotoxy(menuX, menuY + i);
		console.attributes = BG_BLACK | LIGHTGRAY;
		console.write(format("%50s", ""));
	}
	menuY++
	console.gotoxy(menuX + 2, menuY++);
	console.putmsg(format("\x01h\x01b\xfe \x01wBuy and Build an Item \x01b\xfe \x01n\x01cRules: \x01h%-11.11s \x01w\xfe", rules.name));
	menuY++
	var first = menuY;
	var keys = Object.keys(item_list);
	menuY += keys.length;
	if (state.lastbuilt) {
		console.gotoxy(menuX + 4, ++menuY);
		console.putmsg("Last built: \x01h" + item_list[state.lastbuilt].name);
		console.putmsg("\x01n (SPACE to build again)");
	}

	// A lightbar (Up/Down and Enter) as well as the hotkeys, starting on
	// the last item built
	var index = Math.max(0, keys.indexOf(state.lastbuilt));
	var cmd;
	while (cmd === undefined && bbs.online && !js.terminated) {
		for (var n = 0; n < keys.length; ++n) {
			var i = keys[n];
			var item = item_list[i];
			var text = format("\x01h\x01b(\x01w%s\x01b)\x01n %-10s \x01h\x01g$\x01w%3d \x01b\xAF \x01c%s"
				, i, item.name, rules.item[i].cost, item.shadow);
			console.gotoxy(menuX + 2, first + n);
			if (n === index) {
				console.attributes = BG_CYAN | WHITE | HIGH;
				console.print(format("%-46s", strip_ctrl(text)));
			} else {
				console.putmsg(text);
				console.attributes = BG_BLACK | LIGHTGRAY;
				console.write(format("%*s", Math.max(0, 46 - strip_ctrl(text).length), ""));
			}
		}
		hideCursor();
		var key = console.getkey(K_UPPER | K_NOSPIN | K_EXTKEYS);
		switch (key) {
			case '8':
			case KEY_UP:
				index = (index + keys.length - 1) % keys.length;
				break;
			case '2':
			case KEY_DOWN:
				index = (index + 1) % keys.length;
				break;
			case '\r':
				cmd = keys[index];
				break;
			default:
				cmd = key; // an item's key, Space, or anything else to cancel
				break;
		}
	}
	for (var y = 0; y < MAP_HEIGHT; y++)
		drawRow(/* starting at x */0, y);
	if (cmd == ' ')
		buildItem(state.lastbuilt);
	else if (item_list[cmd])
		buildItem(cmd);
	drawUI();
};

function version_hash() {
	var f = new File(js.exec_path);
	if (!f.open("r"))
		return null;
	var contents = f.read();
	f.close();
	return sha1_calc(contents.replace(/\r/g, ''));
}

function saveHighScore(title) {
	json_lines.add(SCORE_FILE, {
		ver: VERSION,
		ver_hash: version_hash(),
		name: user.alias,
		score: calculateScore(),
		title: title,
		pop: state.pop,
		date: Date.now() / 1000,
		map: state.map_name,
		map_hash: sha1_calc(JSON.stringify(map)),
		rules: rules.name,
		rules_hash: sha1_calc(JSON.stringify(rules)),
		});
};

function firstWord(str) {
	if (!str)
		return "";
	var i = str.indexOf(' ');
	if (i > 0)
		return str.slice(0, i);
	return str;
}

function showHighScores(return_to) {
	fontOff();
	console.aborted = false;
	console.clear();
	console.putmsg("\x01h\x01y--- Synchronet UTOPIA Hall Of Fame ---\r\n\r\n" +
		"Rank  Governor                  Rules        Map       Score    Pop    Date\r\n\x01n\x01b" +
		"-------------------------------------------------------------------------------\r\n");
	var s = json_lines.get(SCORE_FILE);
	if(typeof s != 'object')
		s = [];
	s.sort(function(a, b) { return b.score - a.score; });
	for (var i = 0; i < Math.min(s.length, 20); i++)
		console.putmsg(format("\x01h\x01w#%-2d   \x01n%-25s %-12.12s %-9.9s \x01h\x01g%-8d \x01n%-6s %s\r\n"
			, i + 1, s[i].name, s[i].rules, firstWord(s[i].map), s[i].score, abbrevNum(s[i].pop), system.datestr(s[i].date)));
	console.putmsg("\r\nAny key to return to " + return_to + " ...");
	console.getkey();
};

function finishGame() {
	fontOff();
	console.aborted = false;
	state.in_progress = false;
	var score = calculateScore();
	var title = getRank() + " and " + getRetirementTitle(score);
	console.clear();
	console.putmsg("\x01h\x01y--- FINAL GOVERNOR'S REPORT ---\r\n\r\n");
	console.putmsg("\x01h\x01wTotal Score:    \x01y" + score + "\r\n");
	console.putmsg("\x01h\x01wRank and Title: \x01b" + title + "\r\n");
	console.newline();

	console.putmsg("\x01h\x01wSTATISTICS:\r\n");
	var report = [
		["\x01h\x01w", "Final Population", state.pop],
		["\x01h\x01g", "Final Food Store", state.food],
		["\x01h\x01c", "Treasury Gold", state.gold],
		["\x01h\x01r", "Rebel Unrest", state.rebels + "%"],
		["\x01n\x01g", "Dock Trades", state.stats.dockTrades],
		["\x01n\x01g", "International Trades", state.stats.intlTrades],
		["\x01n\x01g", "Merchants Sunk", state.stats.merchantsSunk],
		["\x01h\x01m", "Pirates Defeated", state.stats.piratesSunk],
		["\x01h\x01m", "Pirates Absconded", state.stats.piratesEscaped],
		["\x01n\x01m", "PT Boats Lost", (state.stats[ITEM_PTBOAT].sunk + state.stats.mutinies)],
		["\x01n\x01m", "Trawlers Lost", state.stats[ITEM_TRAWLER].sunk]
	];
	for (var i = 0; i < report.length; ++i)
		console.putmsg(format("%s- %-21s %s\r\n", report[i][0], report[i][1] + ":", report[i][2]));
	console.newline();

	console.putmsg("\x01h\x01wPress any key for High Scores...");
	saveHighScore(title);
	console.getkey();
	showHighScores(system.name);
};

function handleOperatorCommand(key) {
	if (debug_enabled) {
		switch (key) {
			case '*':
				rules.max_turns += 100;
				return true;
			case '&':
				state.food += 100;
				return true;
			case '#':
				state.gold += 100;
				return true;
			case '$':
				spawnMerchant();
				refreshMap();
				return true;
			case '!':
				spawnPirate();
				refreshMap();
				return true;
			case '%':
				spawnStorm();
				refreshMap();
				return true;
			case '"':
				spawnRain();
				refreshMap();
				return true;
			case '>':
				spawnWave();
				refreshMap();
				return true;
			case CTRL_S:
				saveGame();
				return true;
			case CTRL_T:
				saveGame('\t');
				return true;
			case CTRL_Z:
				dumpObj(rules, js.exec_dir + "rules.json", null, "\t");
				return true;
		}
	}
	if (state.in_progress) {
		drawUI();
		return false;
	}
	switch (key) {
		case ',':
			map[state.cursor.y][state.cursor.x] = WATER;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case 'N':
			map[state.cursor.y][state.cursor.x] = LAND_N;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case 'S':
			map[state.cursor.y][state.cursor.x] = LAND_S;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case 'E':
			map[state.cursor.y][state.cursor.x] = LAND_E;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case 'W':
			map[state.cursor.y][state.cursor.x] = LAND_W;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case '/':
			map[state.cursor.y][state.cursor.x] = LAND;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case '\\':
			map[state.cursor.y][state.cursor.x] = ROCKS;
			drawCell(state.cursor.x, state.cursor.y);
			state.cursor.x++;
			return true;
		case CTRL_W:
			for (var x = MAP_RIGHT_COL; x > state.cursor.x; --x)
				map[state.cursor.y][x] = map[state.cursor.y][x - 1];
			map[state.cursor.y][state.cursor.x] = WATER;
			drawRow(state.cursor.x, state.cursor.y);
			return true;
		case CTRL_X:
			state.fishPool.length = 0;
			clearMap();
			refreshMap();
			return true;
		case CTRL_O:
			loadMap(MAP_FILE);
			refreshMap();
			return true;
		case CTRL_D:
			dumpObj(map, MAP_FILE);
			return true;
	}
	return false;
}

function saveGame(space) {
	var sf = new File(SAVE_FILE);
	if (sf.open("w")) {
		sf.write(JSON.stringify({
			ver: VERSION,
			ver_hash: version_hash(),
			state: state,
			map: map,
			rules: rules,
			itemMap: itemMap,
			anchorMap: anchorMap,
			damageMap: damageMap
		}, null, space));
		sf.close();
		debugLog("Saved game data to " + SAVE_FILE);
		alert("Game saved.");
		return true;
	}
	js.global.log(LOG_WARNING, "Failed to save game data to " + SAVE_FILE);
	return false;
}

function dumpObj(obj, filename, replacer, space) {
	var sf = new File(filename);
	if (sf.open("w")) {
		sf.write(JSON.stringify(obj, replacer, space));
		sf.close();
		debugLog("Saved game debug to " + sf.name);
		return true;
	}
	js.global.log(LOG_WARNING, "Failed to save game data to " + sf.name);
	return false;
}

function removeSavedGame() {
	if (file_exists(SAVE_FILE) && file_remove(SAVE_FILE))
		debugLog("Saved game data removed: " + SAVE_FILE);
}

function handleQuit() {
	var y = 13;
	console.gotoxy(LEGEND_COL, y++);
	console.cleartoeol();

	console.gotoxy(LEGEND_COL, y++);
	console.print("\x01n\x01h\x01rQuit?");
	console.cleartoeol();
	console.gotoxy(LEGEND_COL, y++);
	console.cleartoeol();

	var choices = [];
	if (state.in_progress)
		choices.push({ key: 'S', text: "\x01c[\x01wS\x01c]ave" });
	if (state.started)
		choices.push({ key: 'F', text: "\x01c[\x01wF\x01c]inish" });
	choices.push({ key: 'A', text: "\x01r[\x01wA\x01r]bandon" });
	var term_over = state.started && !state.in_progress;
	if (!term_over) // there's nothing left to continue
		choices.push({ key: 'C', text: "\x01c[\x01wC\x01c]ontinue" });
	choices.push({ key: 'V', text: "\x01c[\x01wV\x01c]iew High Scores" });
	var first = y;
	y += choices.length;
	while (y <= MAP_BOTTOM_ROW + 1) {
		console.gotoxy(LEGEND_COL, y++);
		console.cleartoeol();
	}

	// A lightbar (Up/Down and Enter) as well as the hotkeys, starting on
	// Continue, or on Finish once the term is over
	var index = 0;
	while (choices[index].key !== (term_over ? 'F' : 'C'))
		++index;
	var choice;
	while (choice === undefined && bbs.online && !js.terminated) {
		for (var i = 0; i < choices.length; ++i) {
			console.gotoxy(LEGEND_COL, first + i);
			if (i === index) {
				console.attributes = BG_CYAN | WHITE | HIGH;
				console.print(format("%-*s", COMMAND_WIDTH, strip_ctrl(choices[i].text)));
			} else
				console.putmsg(choices[i].text);
			console.attributes = LIGHTGRAY;
			console.cleartoeol();
		}
		hideCursor();
		var key = console.getkey(K_UPPER | K_NOSPIN | K_EXTKEYS);
		switch (key) {
			case '8':
			case KEY_UP:
				index = (index + choices.length - 1) % choices.length;
				break;
			case '2':
			case KEY_DOWN:
				index = (index + 1) % choices.length;
				break;
			case '\r':
				choice = choices[index].key;
				break;
			default:
				choice = key; // any other key continues, as before
				break;
		}
	}
	console.gotoxy(1, 24);
	if (choice === 'S' && state.in_progress) {
		console.putmsg("\r\x01n\x01hSee you next time, Governor!  Returning to " + system.name + " ...\x01n\x01>");
		return true;
	} else if (choice === 'A') {
		state.in_progress = false;
		console.putmsg("\r\x01n\x01hSorry to see you leave, play again soon!  Returning to " + system.name + " ...\x01n\x01>");
		return true;
    } else if (choice === 'F' && state.started) {
		finishGame();
		return true;
    } else if (choice === 'V') {
		showHighScores("the game");
		refreshScreen(true); // Redraw map after returning from high scores
    } else {
//        pushMsg("Welcome back, Governor!"); // Not an alert
		drawUI();
	}
	return false;
};

function loadMap(filename) {
	var success = false;
	var mapF = new File(filename);
	if (mapF.exists && mapF.open("r")) {
		try {
			map = JSON.parse(mapF.read());
			success = true;
		} catch(e) {
			js.global.log(LOG_WARNING, e + ": " + mapF.name);
		}
		mapF.close();
	} else
		log(LOG_WARNING, "Error opening " + filename);
	return success;
}

function clearMap() {
	for (var y = 0; y < MAP_HEIGHT; y++) {
		map[y] = [];
		for (var x = 0; x < MAP_WIDTH; x++) {
			map[y][x] = WATER;
		}
	}
}

function initMap() {
	// Initialize the map and associated arrays
	for (var y = 0; y < MAP_HEIGHT; y++) {
		itemMap[y] = [];
		anchorMap[y] = [];
		damageMap[y] = [];
		homelandMap[y] = [];
		for (var x = 0; x < MAP_WIDTH; x++) {
			itemMap[y][x] = "";
			anchorMap[y][x] = 0;
			damageMap[y][x] = 0;
			homelandMap[y][x] = 0;
		}
	}
}

function genMap() {
	clearMap();
	for (var i = 0; i < 3; i++) {
		var cx = 10 + (i * 20)
		var cy = 11;
		for (var n = 0; n < 300; n++) {
			if (cellOnMap(cx, cy))
				map[cy][cx] = LAND;
			cx += Math.floor(Math.random() * 3) - 1;
			cy += Math.floor(Math.random() * 3) - 1;
			if (cx < 2) cx = 2;
			if (cx > MAP_RIGHT_COL - 2 ) cx = MAP_RIGHT_COL - 2;
			if (cy < 2) cy = 2;
			if (cy > MAP_BOTTOM_ROW - 2) cy = MAP_BOTTOM_ROW - 2;
		}
	}

	// Rough up the edges of land masses
	for (var y = 2; y < MAP_BOTTOM_ROW - 1; ++y) {
		for (var x = 2; x < MAP_RIGHT_COL - 1; ++x) {
			if (map[y][x] === WATER)
				continue;
			switch (random(4)) {
				case 0:
					continue;
				case 1:
					// Rocks near the shore, but not on it: the font's
					// coast glyphs can't round off a rock's edges
					if (!terIsAdjacent(x, y, WATER) && waterWithin(x, y, 2))
						map[y][x] = ROCKS;
					continue;
			}
			var opt = [0, 1, 2, 3];
			while(opt.length && map[y][x] == LAND) {
				var i = random(opt.length);
				switch(opt[i]) {
					case 0:
						if (map[y - 1][x] == WATER)
							map[y][x] = LAND_N;
						break;
					case 1:
						if (map[y + 1][x] == WATER)
							map[y][x] = LAND_S;
						break;
					case 2:
						if (map[y][x + 1] == WATER)
							map[y][x] = LAND_E;
						break;
					case 3:
						if (map[y][x - 1] == WATER)
							map[y][x] = LAND_W;
						break;
				}
				opt.splice(i, 1);
			}
		}
	}
}

function loadRules(filename) {
	var f = new File(js.exec_dir + filename);
	if (!f.open("r"))
		return false;
	var result = false;
	try {
		result = JSON.parse(f.read());
	} catch (e) {
		js.global.log(LOG_WARNING, e + ": " + f.name);
	}
	f.close();
	return result;
}

// --- RUNTIME ---
function main () {
	var settingsF = new File(js.exec_dir + "settings.ini");
	if (settingsF.open("r")) {
		var ini = settingsF.iniGetObject();
		settings.map_list = settingsF.iniGetAllObjects("filename", "map:");
		settings.rules_list = settingsF.iniGetAllObjects("filename", "rules:");
		settingsF.close();
		if (ini.intro_msg)
			settings.intro_msg = js.exec_dir + ini.intro_msg;
		if (ini.tick_interval)
			settings.tick_interval = ini.tick_interval;
		if (ini.font_slot)
			settings.font_slot = parseInt(ini.font_slot, 10);
		if (ini.music !== undefined) // blank for none
			settings.music = ini.music;
		if (ini.music_unrest)
			settings.music_unrest = ini.music_unrest;
		if (ini.music_finale)
			settings.music_finale = ini.music_finale;
		if (ini.music_unrest_rebels !== undefined)
			settings.music_unrest_rebels = ini.music_unrest_rebels;
		if (ini.music_volume)
			settings.music_volume = ini.music_volume;
	}

	state.tick_interval = settings.tick_interval;
	loadFont();
	initAudio();

	if (console.optimize_gotoxy !== undefined) {
		js.on_exit("console.optimize_gotoxy = " + console.optimize_gotoxy);
		console.optimize_gotoxy = true;
	}
	var game_restored = false;
	var saveF = new File(SAVE_FILE);
	if (saveF.open("r")) {
		try {
			var s = JSON.parse(saveF.read());
			if (s.ver == VERSION) {
				initMap();
				state = s.state;
				map = s.map;
				rules = s.rules;
				itemMap = s.itemMap;
				anchorMap = s.anchorMap;
				damageMap = s.damageMap;
				if (typeof state.speed != "number")
					state.speed = 0;
				state.tick_interval = settings.tick_interval / Math.pow(2, state.speed);
				game_restored = true;
			}
		} catch(e) {
			js.global.log(LOG_WARNING, e + ": " + SAVE_FILE);
		}
		saveF.close();
	}
	if (!game_restored) {
		initMap();
		if (file_exists(settings.intro_msg)) {
			console.clear();
			console.printfile(settings.intro_msg, P_PCBOARD);
		}
		var map_file;
		var maps = settings.map_list;
		if (maps && maps.length) {
			var dflt = maps.length;
			var i =0;
			for (i = 0; i < maps.length; ++i) {
				console.uselect(i, "Map to Play", maps[i].name);
				if (maps[i].default)
					dflt = i;
			}
			console.uselect(i, "", "Randomly Generated");
			var choice = console.uselect(dflt);
			if (choice < 0)
				return;
			if (choice < maps.length) {
				map_file = js.exec_dir + maps[choice].filename;
				state.map_file = maps[choice].filename;
				state.map_name = maps[choice].name || maps[choice].filename;
			}
		}
		if (!map_file || !loadMap(map_file)) {
			state.map_name = "Random Islands";
			state.map_file = "";
			genMap();
		}
		if (settings.rules_list && settings.rules_list.length) {
			var dflt = settings.rules_list.length;
			var i =0;
			for (i = 0; i < settings.rules_list.length; ++i) {
				console.uselect(i, "Rules to Play By", settings.rules_list[i].name);
				if (settings.rules_list[i].default)
					dflt = i;
			}
			console.uselect(i, "", rules.name);
			var choice = console.uselect(dflt);
			if (choice < 0)
				return;
			if (choice < settings.rules_list.length) {
				var new_rules = loadRules(settings.rules_list[choice].filename);
				if (new_rules) {
					for (var i in new_rules) {
						if (i == "item") {
							for (var j in new_rules.item)
								rules.item[j] = new_rules.item[j];
						} else
							rules[i] = new_rules[i];
					}
				}
			}
		}
		state.gold = rules.initial_gold;
		state.food = rules.initial_food;
		state.pop = rules.initial_pop;
		state.stats = { merchantsSunk: 0, piratesSunk: 0, piratesEscaped: 0, intlTrades: 0, dockTrades: 0, mutinies: 0 };
		for (var i in item_list)
			state.stats[i] = { built: 0, sunk: 0 };
		spawnFish();
		pushMsg("\x01cWelcome to the \x01ySynchronet UTOPIA\x01w " + state.map_name + "\x01c, Governor.");
		pushMsg("\x01cPlaying by \x01w" + rules.name + "\x01c rules...");
		pushMsg("\x01wBuild\x01c to claim your homeland!");
	}
	assessHomeland();
	selectGlyphs(fontOn());
	refreshScreen(true);
	startMusic();
	js.on_exit("stopMusic(1000)");
	var lastTick = system.timer;
	while (bbs.online && !js.terminated) {
		console.aborted = false;
		if (system.timer - lastTick >= state.tick_interval) {
			if (state.in_progress) {
				if (state.turn < rules.max_turns) {
					handleWeather();
					handleRainfall();
					weatherSounds();
					if (tick % rules.turn_interval == 0) {
						state.turn++;
						handlePendingUpdates();
						handleEconomics();
						moveEntities();
						drawUI(/* verbosity */1);
						updateMusic();
						last_gold = state.gold;
						last_food = state.food;
						last_pop = state.pop;
						last_cap = state.popCap;
						last_reb = state.rebels;
					} else
						hideCursor();
					tick++;
				}
				else {
					sfx("fanfare");
					alert("\x01h\x01rYour term as Governor is over.");
					state.in_progress = false;
					drawUI(/* verbosity */1);
					if (handleQuit())
						return;
					drawUI(2);
				}
			}
			lastTick = system.timer;
		}
		var k = console.inkey(K_EXTKEYS, 500 * state.tick_interval);
		if (!k)
			continue;
		console.aborted = false;
		var key = k.toUpperCase();
		var cursor = { x: state.cursor.x, y: state.cursor.y };

		if (key === '\t') {
			command.active = !command.active;
			drawUI();
			continue;
		}
		if (key === '\x1b') {
			var seq = readEscSequence();
			if (seq === "[11~" || seq === "OP") // F1: SyncTERM, VT100/xterm
				key = '?';
			else if (seq || !command.active)
				continue; // not a control key for console.handle_ctrlkey()
		}
		if (command.active) {
			switch (key) {
				case '8':
				case KEY_UP:
					moveCommand(-1);
					drawUI();
					continue;
				case '2':
				case KEY_DOWN:
					moveCommand(1);
					drawUI();
					continue;
				case '\x1b':
					command.active = false;
					drawUI();
					continue;
				case '4':
				case KEY_LEFT:
				case '6':
				case KEY_RIGHT:
				case '1':
				case '3':
				case '7':
				case '9':
				case KEY_HOME:
				case KEY_END:
				case KEY_PAGEUP:
				case KEY_PAGEDN:
					continue; // the map cursor stays put
				case '\r':
					key = command.key;
					// Commands on the map cell return to the map cursor
					if (key === '\r' || key === ' ' || key === KEY_DEL || key === 'L')
						command.active = false;
					break;
			}
		}

		switch (key) {
			case KEY_HOME:
				state.cursor.x = MAP_LEFT_COL;
				break;
			case KEY_END:
				state.cursor.x = MAP_RIGHT_COL;
				break;
			case '8':
			case KEY_UP:
				if (state.cursor.y > MAP_TOP_ROW)
					state.cursor.y--;
				break;
			case '2':
			case KEY_DOWN:
				if (state.cursor.y < MAP_BOTTOM_ROW)
					state.cursor.y++;
				break;
			case '4':
			case KEY_LEFT:
				if (state.cursor.x > MAP_TOP_ROW)
					state.cursor.x--;
				break;
			case '6':
			case KEY_RIGHT:
				if (state.cursor.x < MAP_RIGHT_COL)
					state.cursor.x++;
				break;
			case '7':
				if (state.cursor.y > MAP_TOP_ROW && state.cursor.x > MAP_LEFT_COL) {
					state.cursor.y--;
					state.cursor.x--;
				}
				break;
			case '9':
				if (state.cursor.y > MAP_TOP_ROW && state.cursor.x < MAP_RIGHT_COL) {
					state.cursor.y--;
					state.cursor.x++;
				}
				break;
			case '1':
				if (state.cursor.y < MAP_BOTTOM_ROW && state.cursor.x > MAP_LEFT_COL) {
					state.cursor.y++;
					state.cursor.x--;
				}
				break;
			case '3':
				if (state.cursor.y < MAP_BOTTOM_ROW && state.cursor.x < MAP_RIGHT_COL) {
					state.cursor.y++;
					state.cursor.x++;
				}
				break;
			case KEY_PAGEUP:
				state.cursor.y = MAP_TOP_ROW;
				break;
			case KEY_PAGEDN:
				state.cursor.y = MAP_BOTTOM_ROW;
				break;
			case CTRL_R:
				refreshScreen(true);
				break;
			case CTRL_A:
				state.mute = !state.mute;
				if (state.mute)
					stopMusic(500);
				else
					startMusic();
				if (audio.cterm || state.mute)
					alert("\x01n\x01cAudio is now: \x01h" + (state.mute ? "Muted" : "On"));
				else
					alert("\x01n\x01cAudio is on, but " + audio.why_not);
				drawUI(1);
				break;
			case '0':
			case KEY_INSERT:
			case '\r':
				if (!state.started || state.in_progress) {
					showBuildMenu();
					drawUI(1);
				}
				break;
			case ' ':
				if (state.in_progress) {
					if (state.lastbuilt) {
						buildItem(state.lastbuilt)
						if(state.cursor.x < MAP_RIGHT_COL)
							++state.cursor.x;
					} else
						showBuildMenu();
					drawUI(1);
				}
				break;
			case 'M':
				if (state.in_progress && state.martialLaw === 0) {
					state.martialLaw = rules.martial_law_length;
					sfx("martial");
					announce("MARTIAL LAW!");
				}
				break;
			case 'N':
				fontOff();
				console.clear(LIGHTGRAY);
				for (var i = state.log.length - 1; i >= 0  && !console.aborted; --i) {
					var entry = state.log[i];
					console.attributes = LIGHTGRAY;
					console.print(format("R-%4.1f: %s\r\n", entry.turn / 10, entry.msg));
				}
				refreshScreen(true);
				break;
			case '?':
				showHelp();
				refreshScreen(true);
				break;
			case 'Q':
				if (handleQuit())
					return;
				drawUI(2);
				continue;
			case '.':
			case KEY_DEL:
				if (state.in_progress && itemMap[state.cursor.y][state.cursor.x] && !itemIsBoat(itemAt(state.cursor))) {
					var dc = itemDemoCost(itemMap[state.cursor.y][state.cursor.x]);
					if (state.gold >= dc) {
						state.gold -= dc;
						sfx("demolish");
						announce("\x01m\x01hDemolished "
							+ item_list[itemMap[state.cursor.y][state.cursor.x]].name
							+ " for $" + dc);
						destroyItem(state.cursor.x, state.cursor.y);
						drawCell(state.cursor.x, state.cursor.y);
					} else {
						alarm();
						alert("Need $" + dc + " to demolish "
							+ item_list[itemMap[state.cursor.y][state.cursor.x]].name);
					}
					drawUI();
				}
				break;
			case 'L':
				if (state.in_progress && itemIsBoat(itemAt(state.cursor))) {
					anchorMap[state.cursor.y][state.cursor.x] = !anchorMap[state.cursor.y][state.cursor.x];
					alert(item_list[itemAt(state.cursor)].name + " anchor " + (anchorMap[state.cursor.y][state.cursor.x] ? "lowered" : "lifted"));
					drawUI();
				}
				break;
			case '+':
			case '-':
				adjustSpeed(key == '+' ? 1 : -1);
				drawUI(1);
				break;
			default:
				if (user.is_sysop)
					if (handleOperatorCommand(key))
						break;
				if ((!state.started || state.in_progress) && item_list[key]) {
					buildItem(key);
					drawUI(1);
					break;
				}
				if (key < ' ') {
					fontOff();
					if (console.handle_ctrlkey(key))
						console.pause();
					refreshScreen(true);
				}
				break;
		}
		if (compareXY(state.cursor, cursor) != 0) {
			drawCell(cursor.x, cursor.y);
			drawCell(state.cursor.x, state.cursor.y);
			drawUI(itemMap[state.cursor.y][state.cursor.x]
				|| itemMap[cursor.y][cursor.x]
				|| (cellIsPirate(state.cursor) || cellIsPirate(cursor))
				|| (state.merchant.active
					&& (cellIsSame(state.cursor, state.merchant) || cellIsSame(cursor, state.merchant))) ? 2 : 0);
		}
	}
}

try {
	main();
} catch (e) {
	console.newline();
	console.cleartoeol();
	console.attributes = LIGHTGRAY;
	console.print("Utopia Error: " + e.message + " line " + e.lineNumber + "\r\n");
	console.pause();
	js.global.log(LOG_WARNING, e.message + " line " + e.lineNumber);
}
if (state.in_progress)
	saveGame();
else
	removeSavedGame();
