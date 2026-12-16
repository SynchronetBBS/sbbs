/* Digital Distortion Audio Player is a lightbar audio player door for
 * Synchronet.  It browses MIDI, tracker module, M3U playlist, and PCM audio
 * files in one or more configured library subdirectories, including nested
 * folders and soft links to directories, and plays them with SyncTERM 2.0 audio
 * APCs.  The main menu also opens a virtual MIDI keyboard.  That screen draws
 * a piano that fits the terminal, in ANSI/CP437 or RIP, and plays notes
 * through SyncTERM MIDI.  = switches that screen to the General MIDI drum
 * channel and back.  RIP/RIPScrip terminals use RIP graphics,
 * RIPLightbarMenu, and a RIP scrollbar when a list does not fit.
 *
 * The same script can also be used as a Synchronet viewable file type.
 * When a filename is given on the command line, the script plays that one
 * file and then exits back to the file listing.
 *
 * Command-line arguments:
 *  1 (argv[0]): Optional.  The path of one audio file to play.  Synchronet
 *               viewable file types should pass this as %f.
 *
 * Author: Eric Oulashin (AKA Nightfox)
 * BBS: Digital Distortion
 * BBS address: digitaldistortionbbs.com (or digdist.synchro.net)
 */

"use strict";

const requireFnExists = (typeof(require) === "function");

if (requireFnExists)
{
	require("sbbsdefs.js", "K_NUL");
	require("key_defs.js", "KEY_ESC");
	require("cp437_defs.js", "CP437_BOX_DRAWINGS_UPPER_LEFT_SINGLE");
	require("dd_lightbar_menu.js", "DDLightbarMenu");
	require("userdefs.js", "USER_ANSI");
	require("file_size.js", "file_size_str");
	require("frame.js", "Frame");
	require("scrollbar.js", "ScrollBar");
}
else
{
	load("sbbsdefs.js");
	load("key_defs.js");
	load("cp437_defs.js");
	load("dd_lightbar_menu.js");
	load("userdefs.js");
	load("file_size.js");
	load("frame.js");
	load("scrollbar.js");
}

var gTerminalSupportsRIP = (typeof(USER_RIP) !== "undefined" && console.term_supports(USER_RIP));
var gUsingRIP = false;

if (console.aborted)
	exit(-1);

if (!console.term_supports(USER_ANSI))
{
	console.crlf();
	console.print("\x01n\x01h\x01yDigital Distortion Audio Player requires an ANSI terminal.\x01n");
	console.crlf();
	console.pause();
	exit();
}

var gCTerm = load({}, "cterm_lib.js");
var gSyncTERMCache = null;
try
{
	require("syncterm_cache.js", "SyncTERMCache");
	gSyncTERMCache = new SyncTERMCache();
}
catch (e)
{
	gSyncTERMCache = null;
}

var AUDIO_PLAYER_VERSION = "1.02";
var AUDIO_PLAYER_DATE = "2026-12-15";
var AUDIO_PLAYER_NAME = "Digital Distortion Audio Player";
var AUDIO_PLAYER_SHORT_NAME = "DD Audio Player";

var MAIN_MENU = 0;
var SHOW_FILES = 1;
var SHOW_LIBRARIES = 2;
var MIDI_KEYBOARD = 3;
var EXIT_PLAYER = 999;

var SHOW_FILES_OPT = 0;
var MIDI_KEYBOARD_OPT = 1;
var HELP_OPT = 2;
var QUIT_OPT = 3;
var DEFAULT_VOLUME = 50;
var VOLUME_STEP = 10;
var PAGE_VOLUME_STEP = 20;
var SEEK_STEP_SEC = 5;
var RIP_EQ_CABINET_Y = 88;
var RIP_EQ_CABINET_H = 158;
var RIP_EQ_INNER_BOTTOM = RIP_EQ_CABINET_Y + RIP_EQ_CABINET_H - 28;

var FILE_TYPE_MIDI = "MIDI";
var FILE_TYPE_MOD = "MOD";
var FILE_TYPE_M3U = "M3U";
var FILE_TYPE_PCM = "PCM";

var MUSIC_CHAN = 0;
// General MIDI percussion is channel 10.  In a MIDI file that is channel 9.
var KEYBOARD_DRUM_CHANNEL = 9;
var KEYBOARD_HOME_NOTE = 60;
var KEYBOARD_DRUM_HOME_NOTE = 36;
var PCM_CHAN = 2;
var PCM_SLOT = 0;
var MAX_FILE_BYTES = 16 * 1024 * 1024;
var EQ_BANDS = 12;
var EQ_HEIGHT = 8;
var PLAY_POLL_MS = 80;
var STATE_QUERY_MS = 750;

var gBottomBorderRow = 23;
var gProgramState = MAIN_MENU;
var gMainMenu = null;
var gMainMenuRIP = null;
// RIP playback redraws only changed equalizer bars, VU meters, time, and
// status fields.  That keeps RIP screen updates small enough for live
// playback animation.
var gRIP = {
	SCREEN_W: 640,
	SCREEN_H: 350,
	TOP_BAR_H: 16,
	BOTTOM_BAR_Y: 334,
	BOTTOM_BAR_H: 16,
	MENU_X: 24,
	MENU_Y: 58,
	MENU_W: 592,
	MENU_H: 266,
	MAIN_MENU_X: 48,
	MAIN_MENU_Y: 196,
	MAIN_MENU_W: 230,
	MAIN_MENU_H: 80
};
var gRIPPlayDraw = {
	leftHeights: [],
	rightHeights: [],
	leftVu: -1,
	rightVu: -1,
	lastTimeText: "",
	lastVolume: -1
};
var gAudioCaps = {
	midi: false,
	module: false,
	libsndfile: false,
	cache: false
};
var gScriptDir = GetScriptDir();
var gSettings = ReadConfigFile();

var gUsingRIP = (gTerminalSupportsRIP && gSettings != null && gSettings.ripEnable);
if (gUsingRIP)
{
	if (requireFnExists)
	{
		require("rip_lib.js", "RIPWindow");
		require("rip_lightbar_menu.js", "RIPLightbarMenu");
		require("rip_scrollbar.js", "RIPScrollbar");
	}
	else
	{
		load("rip_lib.js");
		load("rip_lightbar_menu.js");
		load("rip_scrollbar.js");
	}
}
var gAccessibleLibraries = [];
var gCurrentLibrary = null;
var gUploadedCacheNames = {};
var gPlaybackVolume = DEFAULT_VOLUME;
var gPlaybackPaused = false;
var gActivePlayType = "";
var gLastFileIdxByLibrary = {};
var gLastLibraryIdx = 0;
var gViewerFilePath = ViewerFilePathFromArgs();

main();
exit(0);


// Runs Digital Distortion Audio Player.  If a filename was given on the
// command line, this plays that one file as a Synchronet viewable file
// type and then exits.  Otherwise it checks terminal audio support,
// whether any configured library has a file this terminal can play, and
// library access, then runs the main menu, library list, and file list
// until the user quits.
function main()
{
	if (gViewerFilePath != "")
	{
		PlayViewerFile(gViewerFilePath);
		FinishPlayerSession();
		return;
	}

	if (!CheckAudioSupport())
		return;

	if (!AnyConfiguredLibraryHasPlayableFiles())
	{
		ShowNoPlayableFilesAnywhereMsg();
		return;
	}

	gAccessibleLibraries = GetAccessibleLibraries();
	if (gAccessibleLibraries.length == 0)
	{
		ShowNoLibraryAccessMsg();
		return;
	}
	if (gAccessibleLibraries.length == 1)
		gCurrentLibrary = gAccessibleLibraries[0];

	console.line_counter = 0;
	var continueRunning = true;
	while (continueRunning && bbs.online && !js.terminated)
	{
		switch (gProgramState)
		{
			case MAIN_MENU:
				gProgramState = DoMainMenu();
				break;
			case SHOW_FILES:
				gProgramState = DoShowFiles();
				break;
			case SHOW_LIBRARIES:
				gProgramState = DoShowLibraries();
				break;
			case MIDI_KEYBOARD:
				gProgramState = DoVirtualKeyboard();
				break;
			case EXIT_PLAYER:
				continueRunning = false;
				break;
			default:
				gProgramState = MAIN_MENU;
				break;
		}
	}

	FinishPlayerSession();
}

// Stops any playback still running, restores a text screen after RIP, and
// clears the terminal so the BBS can redraw the previous screen.
function FinishPlayerSession()
{
	StopAllPlayback();
	if (gUsingRIP)
		RestoreRIPTextScreen();
	console.clear("N");
}

// Returns the filename given on the command line, or an empty string when
// the script was started as a door with no file argument.
//
// Return value: The file path from argv, with surrounding quotes removed.
function ViewerFilePathFromArgs()
{
	if (typeof(argv) === "undefined" || argv == null || argv.length == 0)
		return "";

	var parts = [];
	for (var i = 0; i < argv.length; ++i)
	{
		if (argv[i] != null && String(argv[i]).length > 0)
			parts.push(String(argv[i]));
	}
	if (parts.length == 0)
		return "";

	var path = parts.join(" ").replace(/^\s+|\s+$/g, "");
	if (path.length >= 2 && path.charAt(0) == "\"" && path.charAt(path.length - 1) == "\"")
		path = path.substr(1, path.length - 2);
	return path;
}

// Plays one file that Synchronet passed in as a viewable file type.
// Viewer mode uses the global audio_formats list.  It does not open the
// door's library menus.
//
// Parameters:
//  pPath: The file path from the command line.
function PlayViewerFile(pPath)
{
	if (!CheckAudioSupport())
		return;

	var realPath = ResolveViewerFile(pPath);
	if (realPath == "")
	{
		ShowViewerError("Unable to find that file.");
		return;
	}

	var name = file_getname(realPath);
	var type = ClassifyFile(name);
	if (type == "" || !IsGlobalAudioFormat(name))
	{
		ShowViewerError("That file is not a supported audio format.");
		return;
	}
	if (!CanPlayType(type))
	{
		ShowViewerError("This terminal cannot play " + type + " files.");
		return;
	}
	if (type == FILE_TYPE_M3U && ParseM3U(realPath, { filetypes: gSettings.audioFormats }).length == 0)
	{
		ShowViewerError("That playlist has no playable MIDI, module, or PCM files.");
		return;
	}

	gCurrentLibrary = {
		name: "",
		filetypes: gSettings.audioFormats
	};
	PlayChosenFile({
		name: name,
		path: realPath,
		type: type,
		size: file_size(realPath),
		time: file_date(realPath)
	});
}

// Finds the real path of a file named on the command line.  Matching is
// case-insensitive when the directory can be listed.
//
// Parameters:
//  pPath: The requested path/filename.
//
// Return value: The real path, or an empty string if the file is missing
//               or is a directory.
function ResolveViewerFile(pPath)
{
	if (typeof(pPath) !== "string" || pPath.length == 0)
		return "";

	var path = String(pPath).replace(/\\/g, "/");
	var found = FindFileByDirectoryListing(path);
	if (found != "" && !file_isdir(found))
		return found;
	if (file_exists(path) && !file_isdir(path))
		return path;
	if (typeof(fullpath) === "function")
	{
		var abs = String(fullpath(path)).replace(/\\/g, "/");
		found = FindFileByDirectoryListing(abs);
		if (found != "" && !file_isdir(found))
			return found;
		if (file_exists(abs) && !file_isdir(abs))
			return abs;
	}
	return "";
}

// Returns whether a filename's extension is in the global audio_formats
// list.
//
// Parameters:
//  pName: The filename to check.
//
// Return value: Boolean - true if the extension is configured.
function IsGlobalAudioFormat(pName)
{
	var ext = String(file_getext(pName)).toLowerCase();
	if (ext.charAt(0) == ".")
		ext = ext.substr(1);
	return (ext.length > 0 && gSettings.audioFormats[ext] === true);
}

// Displays a viewer-mode error before playback starts, then pauses.
//
// Parameters:
//  pMsg: The error message to display.
function ShowViewerError(pMsg)
{
	if (gUsingRIP)
	{
		ShowRIPMessage([pMsg]);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01y" + AUDIO_PLAYER_NAME + "\x01n");
	console.crlf();
	console.crlf();
	console.print("\x01n\x01w" + pMsg + "\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Returns the directory containing this script, with a trailing slash.
//
// Return value: The script directory path, ending with a slash.
function GetScriptDir()
{
	var dir = "";
	if (typeof(js.exec_dir) === "string" && js.exec_dir.length > 0 && js.exec_dir != "undefined")
		dir = js.exec_dir;
	else if (typeof(js.startup_dir) === "string" && js.startup_dir.length > 0)
		dir = js.startup_dir;
	else
	{
		try { throw new Error("dir"); } catch (e) { dir = e.fileName; }
		dir = String(dir).replace(/[\/\\][^\/\\]*$/, "");
	}
	return backslash(dir);
}

// Sends a batch of RIP commands to the terminal.  RIP command strings from
// rip_lib.js do not include the leading "!".
//
// Parameters:
//  pCmds: The RIP command string to send.
function SendRIP(pCmds)
{
	if (!gUsingRIP)
		return;
	console.write("\r!" + String(pCmds == null ? "" : pCmds) + "\r\n");
}

// Makes text safe to place inside a RIP text command.  RIP uses "|" as a
// command separator, so that character is replaced.  Line breaks are also
// removed.
//
// Parameters:
//  pText: The text to sanitize.
//
// Return value: The sanitized text.
function RIPSafeText(pText)
{
	return String(pText == null ? "" : pText).replace(/\|/g, "/").replace(/[\r\n!]/g, " ");
}

// Estimates the pixel width of RIP text.  The default 8x8 font is treated
// as 8 pixels per character.  Scalable fonts are treated as a wider
// proportional average.
//
// Parameters:
//  pText: The text to measure.
//  pFont: The RIP font number.
//  pSize: The RIP font size multiplier.
//
// Return value: The estimated width in pixels.
function EstimateRIPTextWidth(pText, pFont, pSize)
{
	var text = String(pText == null ? "" : pText);
	var size = (typeof(pSize) === "number" && pSize > 0 ? pSize : 1);
	var base = (pFont == RIP_FONT_DEFAULT ? 8 : 11);
	return text.length * base * size;
}

// Estimates the pixel height of RIP text.  The default font is 8 pixels
// tall at size 1.  Scalable fonts are treated as 16 pixels tall at size 1
// so descenders and larger RIP client metrics still fit.
//
// Parameters:
//  pFont: The RIP font number.
//  pSize: The RIP font size multiplier.
//
// Return value: The estimated height in pixels.
function EstimateRIPTextHeight(pFont, pSize)
{
	var size = (typeof(pSize) === "number" && pSize > 0 ? pSize : 1);
	var base = (pFont == RIP_FONT_DEFAULT ? 8 : 16);
	return base * size;
}

// Chooses the largest RIP font size that keeps the given text on the
// screen.
//
// Parameters:
//  pText: The text to fit.
//  pFont: The RIP font number.
//  pMaxWidth: The maximum allowed width in pixels.
//  pMaxSize: The largest size to try.
//  pMaxHeight: Optional maximum text height in pixels.
//
// Return value: A RIP font size from 1 to pMaxSize.
function FitRIPFontSize(pText, pFont, pMaxWidth, pMaxSize, pMaxHeight)
{
	var maxSize = (typeof(pMaxSize) === "number" ? pMaxSize : 4);
	var maxWidth = (typeof(pMaxWidth) === "number" ? pMaxWidth : 600);
	var maxHeight = (typeof(pMaxHeight) === "number" ? pMaxHeight : 0);
	for (var size = maxSize; size >= 1; --size)
	{
		if (EstimateRIPTextWidth(pText, pFont, size) > maxWidth)
			continue;
		if (maxHeight > 0 && EstimateRIPTextHeight(pFont, size) > maxHeight)
			continue;
		return size;
	}
	return 1;
}

// Shortens RIP text so it fits a pixel width at the given font and size.
//
// Parameters:
//  pText: The text to fit.
//  pFont: The RIP font number.
//  pSize: The RIP font size.
//  pMaxWidth: The maximum allowed width in pixels.
//
// Return value: The original text, or a shortened version ending in "...".
function FitRIPTextToWidth(pText, pFont, pSize, pMaxWidth)
{
	var text = RIPSafeText(pText);
	var maxWidth = (typeof(pMaxWidth) === "number" ? pMaxWidth : 624);
	if (EstimateRIPTextWidth(text, pFont, pSize) <= maxWidth)
		return text;
	while (text.length > 3 && EstimateRIPTextWidth(text + "...", pFont, pSize) > maxWidth)
		text = text.substr(0, text.length - 1);
	if (text.length > 0)
		return text + "...";
	return "";
}

// Wraps RIP text into lines that fit a pixel width.
//
// Parameters:
//  pText: The text to wrap.
//  pFont: The RIP font number.
//  pSize: The RIP font size.
//  pMaxWidth: The maximum line width in pixels.
//
// Return value: An array of wrapped lines.
function WrapRIPText(pText, pFont, pSize, pMaxWidth)
{
	var text = RIPSafeText(pText);
	var maxWidth = (typeof(pMaxWidth) === "number" ? pMaxWidth : 600);
	var words = text.split(" ");
	var lines = [];
	var current = "";
	for (var i = 0; i < words.length; ++i)
	{
		var word = words[i];
		var trial = (current.length == 0 ? word : current + " " + word);
		if (EstimateRIPTextWidth(trial, pFont, pSize) <= maxWidth)
			current = trial;
		else
		{
			if (current.length > 0)
				lines.push(current);
			current = FitRIPTextToWidth(word, pFont, pSize, maxWidth);
		}
	}
	if (current.length > 0)
		lines.push(current);
	if (lines.length == 0)
		lines.push("");
	return lines;
}

// Clears the RIP graphics screen and kills leftover mouse fields.
function ClearRIPScreen()
{
	SendRIP(RIPKillMouseFields()
	        + RIPViewportNumeric(0, 0, 639, 349)
	        + RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(0, 0, 639, 349)
	        + RIPNoMore());
}

// Restores a normal text window after RIP graphics so the BBS can continue
// in ANSI/text mode.
function RestoreRIPTextScreen()
{
	SendRIP(RIPKillMouseFields()
	        + RIPWindowNumeric(0, 0, 79, 24, true, 2)
	        + RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(0, 0, 639, 349)
	        + RIPNoMore());
}

// Builds RIP commands for one stylish horizontal bar.
//
// Parameters:
//  pY: The top pixel row of the bar.
//  pHeight: The bar height in pixels.
//
// Return value: The RIP command string for the bar.
function BuildRIPStylishBar(pY, pHeight)
{
	var y = pY;
	var h = pHeight;
	var rip = "";
	rip += RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
	rip += RIPBarNumeric(0, y, 639, y + h - 1);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_LT_CYAN);
	rip += RIPBarNumeric(0, y, 639, y + 1);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_CYAN);
	rip += RIPBarNumeric(0, y + 2, 639, y + Math.max(3, Math.floor(h / 2)) - 1);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_MAGENTA);
	rip += RIPBarNumeric(0, y + h - 3, 639, y + h - 2);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_LT_MAGENTA);
	rip += RIPBarNumeric(0, y + h - 1, 639, y + h - 1);
	return rip;
}

// Draws the RIP top and bottom stylish bars used on the door screens.
function DrawRIPScreenBars()
{
	SendRIP(BuildRIPStylishBar(0, gRIP.TOP_BAR_H)
	        + BuildRIPStylishBar(gRIP.BOTTOM_BAR_Y, gRIP.BOTTOM_BAR_H)
	        + RIPNoMore());
}

// Draws centered RIP text.
//
// Parameters:
//  pText: The text to draw.
//  pY: The top pixel row of the text.
//  pFont: The RIP font number.
//  pSize: The RIP font size.
//  pColor: The RIP text color.
function DrawRIPCenteredText(pText, pY, pFont, pSize, pColor)
{
	var size = FitRIPFontSize(pText, pFont, 624, pSize, gRIP.BOTTOM_BAR_Y - pY - 2);
	var text = FitRIPTextToWidth(pText, pFont, size, 624);
	var width = EstimateRIPTextWidth(text, pFont, size);
	var x = Math.floor((gRIP.SCREEN_W - width) / 2);
	if (x < 4)
		x = 4;
	SendRIP(RIPFontStyleNumeric(pFont, 0, size, 0)
	        + RIPColorNumeric(pColor)
	        + RIPTextXYNumeric(x, pY, text)
	        + RIPNoMore());
}

// Draws RIP text centered on the screen by using a full-width RIP button
// label.  The terminal centers the label from the real font metrics, so
// proportional fonts such as Complex stay centered.
//
// Parameters:
//  pText: The text to draw.
//  pY: The top pixel row of the label area.
//  pHeight: The height of the label area in pixels.
//  pFont: The RIP font number.
//  pSize: The RIP font size.
//  pColor: The RIP text color.
function DrawRIPCenteredLabel(pText, pY, pHeight, pFont, pSize, pColor)
{
	var text = RIPSafeText(pText);
	var height = (typeof(pHeight) === "number" && pHeight > 0 ? pHeight : EstimateRIPTextHeight(pFont, pSize) + 4);
	var y1 = pY + height - 1;
	if (y1 >= gRIP.BOTTOM_BAR_Y)
		y1 = gRIP.BOTTOM_BAR_Y - 1;
	SendRIP(RIPFontStyleNumeric(pFont, 0, pSize, 0)
	        + RIPColorNumeric(pColor)
	        + RIPWriteMode(0)
	        + RIPButtonStyleNumeric(640, height, 2, RIP_BTN_STYLE_PLAIN, 0,
	                                pColor, RIP_COLOR_BLACK, RIP_COLOR_BLACK, RIP_COLOR_BLACK,
	                                RIP_COLOR_BLACK, 0, 0, 0, 0, 0)
	        + RIPButtonNumeric(0, pY, 639, y1, 0, 0, 0, [text], "")
	        + RIPKillMouseFields()
	        + RIPNoMore());
}

// Draws left-aligned RIP text.
//
// Parameters:
//  pText: The text to draw.
//  pX: The left pixel column.
//  pY: The top pixel row.
//  pFont: The RIP font number.
//  pSize: The RIP font size.
//  pColor: The RIP text color.
function DrawRIPText(pText, pX, pY, pFont, pSize, pColor)
{
	var size = FitRIPFontSize(pText, pFont, gRIP.SCREEN_W - pX - 8, pSize, gRIP.BOTTOM_BAR_Y - pY - 2);
	var text = FitRIPTextToWidth(pText, pFont, size, gRIP.SCREEN_W - pX - 8);
	SendRIP(RIPFontStyleNumeric(pFont, 0, size, 0)
	        + RIPColorNumeric(pColor)
	        + RIPTextXYNumeric(pX, pY, text)
	        + RIPNoMore());
}

// Waits for the user to press a key on a RIP message screen.
function WaitForRIPContinue()
{
	DrawRIPCenteredText("Press a key to continue", 308, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);
	console.getkey(K_NOECHO | K_NOSPIN | K_NOCRLF);
}

// Displays a RIP message screen with one or more lines of text, then waits
// for a keypress.
//
// Parameters:
//  pLines: An array of message lines, or a single string.
function ShowRIPMessage(pLines)
{
	var lines = [];
	if (typeof(pLines) === "string")
		lines.push(pLines);
	else if (pLines != null && typeof(pLines.length) === "number")
	{
		for (var i = 0; i < pLines.length; ++i)
			lines.push(String(pLines[i]));
	}

	ClearRIPScreen();
	DrawRIPScreenBars();
	DrawRIPCenteredText(AUDIO_PLAYER_NAME, 28, RIP_FONT_COMPLEX, 2, RIP_COLOR_LT_CYAN);
	var y = 72;
	var lineH = EstimateRIPTextHeight(RIP_FONT_DEFAULT, 1) + 6;
	for (var lineIdx = 0; lineIdx < lines.length; ++lineIdx)
	{
		var wrapped = WrapRIPText(lines[lineIdx], RIP_FONT_DEFAULT, 1, 600);
		for (var wrapIdx = 0; wrapIdx < wrapped.length; ++wrapIdx)
		{
			if (y + EstimateRIPTextHeight(RIP_FONT_DEFAULT, 1) > 292)
				break;
			DrawRIPCenteredText(wrapped[wrapIdx], y, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
			y += lineH;
		}
	}
	WaitForRIPContinue();
}

// Pauses for the user.  RIP terminals use a RIP continue prompt.  Other
// terminals use console.pause().
function PauseForUser()
{
	if (gUsingRIP)
		WaitForRIPContinue();
	else
		console.pause();
}

// Finds a library subdirectory under the script directory.  The folder name
// is matched without regard to case.  If the folder is not found, this
// returns the expected path anyway.
//
// Parameters:
//  pLibraryName: The library subdirectory name.  If this is empty, "audio"
//                is used.
//
// Return value: The library directory path, ending with a slash.
function GetLibraryDir(pLibraryName)
{
	var scriptDir = GetScriptDir();
	var wanted = String(pLibraryName == null ? "" : pLibraryName).replace(/^\s+|\s+$/g, "");
	if (wanted.length == 0)
		wanted = "audio";
	var entries = ListDirectory(scriptDir + "*");
	for (var i = 0; i < entries.length; ++i)
	{
		if (!file_isdir(entries[i]))
			continue;
		var name = file_getname(StripTrailingSlash(entries[i]));
		if (name.toLowerCase() == wanted.toLowerCase())
			return backslash(StripTrailingSlash(entries[i]));
	}
	return scriptDir + wanted + "/";
}

// Wrapper around Synchronet's directory() function.
// directory(path/pattern [,flags=GLOB_MARK]) returns an array of filenames.
//
// Parameters:
//  pPattern: The path and filename pattern to list.
//
// Return value: An array of path/filenames.  If directory() does not return
//               an array, this returns an empty array.
function ListDirectory(pPattern)
{
	var flags = (typeof(GLOB_MARK) === "number" ? GLOB_MARK : undefined);
	var entries;
	if (typeof(flags) === "number")
		entries = directory(pPattern, flags);
	else
		entries = directory(pPattern);
	if (entries == null || typeof(entries.length) !== "number")
		return [];
	return entries;
}

// Reads dd_audio_player.ini, or dd_audio_player_example.ini when the normal
// file is missing.  The search order matches ddfilelister: sbbs/mods,
// sbbs/ctrl, then the Digital Distortion Audio Player directory.
//
// Return value: An object with these properties:
//               audioFormats: An object whose keys are lowercase filename
//                             extensions from the [GENERAL] section.
//               ripEnable: Boolean - true if RIP screens are allowed.
//               ffmpeg: The configured ffmpeg path, or an empty string.
//               ffprobe: The configured ffprobe path, or an empty string.
//               libraries: An array of library objects.  If the file has no
//                          [library:] sections, this contains the default
//                          audio library.
function ReadConfigFile()
{
	var settingsObj = {
		audioFormats: ParseAudioFormats(DefaultAudioFormats()),
		ripEnable: true,
		ffmpeg: "",
		ffprobe: "",
		libraries: []
	};

	var cfgFilenameFullPath = FindConfigFile();
	if (cfgFilenameFullPath == "" || !file_exists(cfgFilenameFullPath))
	{
		settingsObj.libraries.push(MakeDefaultLibrary(settingsObj.audioFormats));
		return settingsObj;
	}

	var cfgFile = new File(cfgFilenameFullPath);
	if (cfgFile.open("r"))
	{
		var generalSettings = cfgFile.iniGetObject("GENERAL", true, true, true);
		if (generalSettings == null)
			generalSettings = cfgFile.iniGetObject(null, true, true, true);
		if (generalSettings != null)
		{
			if (generalSettings.audio_formats != null)
				settingsObj.audioFormats = ParseAudioFormats(generalSettings.audio_formats);
			else if (generalSettings.filetypes != null)
				settingsObj.audioFormats = ParseAudioFormats(generalSettings.filetypes);
			if (generalSettings.rip_enable != null)
				settingsObj.ripEnable = ParseBooleanSetting(generalSettings.rip_enable, true);
		}

		var audioTools = cfgFile.iniGetObject("AUDIO_TOOLS", true, true, true);
		if (audioTools != null)
		{
			settingsObj.ffmpeg = NormalizeExecutablePath(audioTools.ffmpeg);
			settingsObj.ffprobe = NormalizeExecutablePath(audioTools.ffprobe);
		}

		var librarySections = cfgFile.iniGetAllObjects("name", "library:", true, true, true);
		if (librarySections != null)
		{
			for (var i = 0; i < librarySections.length; ++i)
			{
				var library = MakeLibraryFromSection(librarySections[i], settingsObj.audioFormats);
				if (library != null)
					settingsObj.libraries.push(library);
			}
		}
		cfgFile.close();
	}

	if (settingsObj.libraries.length == 0)
		settingsObj.libraries.push(MakeDefaultLibrary(settingsObj.audioFormats));
	return settingsObj;
}

// Creates the default audio library used when the configuration file has no
// [library:] sections.
//
// Parameters:
//  pAudioFormats: The global audio format object to copy into the library.
//
// Return value: A library object for the audio subdirectory.
function MakeDefaultLibrary(pAudioFormats)
{
	return {
		name: "audio",
		description: "Audio",
		dir: GetLibraryDir("audio"),
		maxNumFiles: 0,
		sorting: "default",
		filetypes: CopyAudioFormats(pAudioFormats),
		ars: ""
	};
}

// Builds a library object from one [library:name] configuration section.
//
// Parameters:
//  pSection: The parsed .ini section object.  The section name is stored in
//            the name property.
//  pDefaultFormats: The global audio format object used when the section
//                   has no filetypes setting.
//
// Return value: A library object, or null if the section is missing or the
//               library name is not a safe subdirectory name.
function MakeLibraryFromSection(pSection, pDefaultFormats)
{
	if (pSection == null)
		return null;

	var name = String(pSection.name == null ? "" : pSection.name).replace(/^\s+|\s+$/g, "");
	if (!IsSafeLibraryName(name))
		return null;

	var description = name;
	if (pSection.description != null && String(pSection.description).replace(/^\s+|\s+$/g, "").length > 0)
		description = String(pSection.description).replace(/^\s+|\s+$/g, "");

	var maxNumFiles = 0;
	if (pSection.max_num_files != null && String(pSection.max_num_files).replace(/^\s+|\s+$/g, "").length > 0)
	{
		maxNumFiles = parseInt(pSection.max_num_files, 10);
		if (isNaN(maxNumFiles) || maxNumFiles < 0)
			maxNumFiles = 0;
	}

	var filetypes = CopyAudioFormats(pDefaultFormats);
	if (pSection.filetypes != null)
		filetypes = ParseAudioFormats(pSection.filetypes);

	var ars = "";
	if (pSection.ars != null)
		ars = String(pSection.ars);

	return {
		name: name,
		description: description,
		dir: GetLibraryDir(name),
		maxNumFiles: maxNumFiles,
		sorting: NormalizeSorting(pSection.sorting),
		filetypes: filetypes,
		ars: ars
	};
}

// Returns whether a library name is a single subdirectory name.
//
// Parameters:
//  pName: The library name from the configuration section.
//
// Return value: Boolean - true if the name is usable as a subdirectory.
function IsSafeLibraryName(pName)
{
	var name = String(pName == null ? "" : pName);
	if (name.length == 0)
		return false;
	if (name.indexOf("..") >= 0)
		return false;
	if (/[\/\\:]/.test(name))
		return false;
	return true;
}

// Converts a library sorting setting to one of the supported values.
// Matching is case-insensitive.  An unrecognized value uses "default".
//
// Parameters:
//  pValue: The sorting string from the configuration file.
//
// Return value: "alpha", "time", or "default".
function NormalizeSorting(pValue)
{
	var sorting = String(pValue == null ? "" : pValue).replace(/^\s+|\s+$/g, "").toLowerCase();
	if (sorting == "alpha" || sorting == "alphabetical")
		return "alpha";
	if (sorting == "time")
		return "time";
	return "default";
}

// Copies an audio format object so each library can keep its own list.
//
// Parameters:
//  pFormats: The source format object, or null.
//
// Return value: A new format object containing the same enabled extensions.
function CopyAudioFormats(pFormats)
{
	var copy = {};
	if (pFormats == null)
		return copy;
	for (var ext in pFormats)
	{
		if (pFormats[ext] === true)
			copy[ext] = true;
	}
	return copy;
}

// Returns whether the current user meets a library's ARS requirement.
// This uses bbs.compare_ars() with the library ARS string.
// bbs.compare_ars() returns true for a blank ARS string, so an empty ars
// setting leaves that library available to every user.
//
// Parameters:
//  pLibrary: The library object to check.
//
// Return value: Boolean - true if the user's ARS allows the library.
function UserMeetsLibraryARS(pLibrary)
{
	if (pLibrary == null)
		return false;
	var ars = (pLibrary.ars == null ? "" : String(pLibrary.ars));
	if (typeof(bbs) !== "object" || typeof(bbs.compare_ars) !== "function")
		return (ars.replace(/^\s+|\s+$/g, "").length == 0);
	return bbs.compare_ars(ars);
}

// Returns whether the current user can open a library.  The user must meet
// the library ARS string, and the library must contain at least one audio
// file this terminal can play.
//
// Parameters:
//  pLibrary: The library object to check.
//
// Return value: Boolean - true if the user can open the library.
function UserCanAccessLibrary(pLibrary)
{
	if (!UserMeetsLibraryARS(pLibrary))
		return false;
	return LibraryHasPlayableFiles(pLibrary);
}

// Builds the list of configured libraries the current user can open.
// A library is included only when the user's ARS allows it and the library
// has at least one audio file this terminal can play.
//
// Return value: An array of library objects the user can access.
function GetAccessibleLibraries()
{
	var libraries = [];
	if (gSettings == null || gSettings.libraries == null)
		return libraries;
	for (var i = 0; i < gSettings.libraries.length; ++i)
	{
		if (UserCanAccessLibrary(gSettings.libraries[i]))
			libraries.push(gSettings.libraries[i]);
	}
	return libraries;
}

// Returns whether any configured library has at least one audio file this
// terminal can play.  This check ignores library ARS strings, so it can
// tell whether the terminal can play anything in the door at all.
//
// Return value: Boolean - true if at least one configured library has a
//               playable file.
function AnyConfiguredLibraryHasPlayableFiles()
{
	if (gSettings == null || gSettings.libraries == null)
		return false;
	for (var i = 0; i < gSettings.libraries.length; ++i)
	{
		if (LibraryHasPlayableFiles(gSettings.libraries[i]))
			return true;
	}
	return false;
}

// Displays a message that this terminal cannot play any of the audio files
// in the configured libraries, then pauses.
function ShowNoPlayableFilesAnywhereMsg()
{
	if (gUsingRIP)
	{
		ShowRIPMessage(["No playable audio files were found for this terminal."]);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01y" + AUDIO_PLAYER_NAME + "\x01n");
	console.crlf();
	console.crlf();
	console.print("\x01n\x01wNo playable audio files were found for this terminal.\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Displays a message that the user cannot open any audio libraries, then
// pauses.
function ShowNoLibraryAccessMsg()
{
	if (gUsingRIP)
	{
		ShowRIPMessage(["You do not have access to any audio libraries."]);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01y" + AUDIO_PLAYER_NAME + "\x01n");
	console.crlf();
	console.crlf();
	console.print("\x01n\x01wYou do not have access to any audio libraries.\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Returns the format list for the current library, or the global format
// list if no library is selected.
//
// Return value: An object whose keys are lowercase filename extensions.
function CurrentLibraryFormats()
{
	if (gCurrentLibrary != null && gCurrentLibrary.filetypes != null)
		return gCurrentLibrary.filetypes;
	return gSettings.audioFormats;
}

// Returns whether the user can open more than one library.
//
// Return value: Boolean - true if two or more libraries are accessible.
function HasMultipleLibraries()
{
	return (gAccessibleLibraries.length > 1);
}

// Finds the configuration file to load.  The search order is sbbs/mods,
// sbbs/ctrl, then the script directory.  If dd_audio_player.ini is not
// found, this looks for dd_audio_player_example.ini in the script directory.
//
// Return value: The full path of the configuration file, or the last path
//               that was checked if no file exists.
function FindConfigFile()
{
	var cfgFilename = "dd_audio_player.ini";
	var cfgFilenameFullPath = ConfigPath(system.mods_dir, cfgFilename);
	if (!file_exists(cfgFilenameFullPath))
		cfgFilenameFullPath = ConfigPath(system.ctrl_dir, cfgFilename);
	if (!file_exists(cfgFilenameFullPath))
		cfgFilenameFullPath = ConfigPath(gScriptDir, cfgFilename);
	if (!file_exists(cfgFilenameFullPath))
	{
		var exampleFileName = ConfigPath(gScriptDir, "dd_audio_player_example.ini");
		if (file_exists(exampleFileName))
			cfgFilenameFullPath = exampleFileName;
	}
	return cfgFilenameFullPath;
}

// Builds a configuration file path.  If file_cfgname() is available, that
// function is used so a host-specific filename can be found.
//
// Parameters:
//  pDir: The directory to search.
//  pFilename: The configuration filename.
//
// Return value: The configuration file path.
function ConfigPath(pDir, pFilename)
{
	if (typeof(file_cfgname) === "function")
		return file_cfgname(pDir, pFilename);
	return backslash(pDir) + pFilename;
}

// Returns the built-in list of SyncTERM-supported audio filename extensions.
//
// Return value: A comma-separated list of filename extensions.
function DefaultAudioFormats()
{
	return "mid,midi,rmi,kar,mod,s3m,xm,it,mtm,669,wav,mp3,ogg,oga,flac,aiff,aif,au,voc";
}

// Parses a boolean configuration value.  Matching is case-insensitive.
// true, yes, 1, and on are true.  false, no, 0, and off are false.  Any
// other value uses the default.
//
// Parameters:
//  pValue: The configuration value to parse.
//  pDefault: The boolean value to use when pValue is missing or invalid.
//
// Return value: Boolean - the parsed setting.
function ParseBooleanSetting(pValue, pDefault)
{
	var defaultVal = (typeof(pDefault) === "boolean" ? pDefault : false);
	if (pValue == null)
		return defaultVal;
	var text = String(pValue).replace(/^\s+|\s+$/g, "").toLowerCase();
	if (text.length == 0)
		return defaultVal;
	if (text == "true" || text == "yes" || text == "1" || text == "on")
		return true;
	if (text == "false" || text == "no" || text == "0" || text == "off")
		return false;
	return defaultVal;
}

// Parses a comma-separated list of filename extensions.
//
// Parameters:
//  pValue: The audio_formats or filetypes string.
//
// Return value: An object whose keys are lowercase extensions without a
//               leading dot.
function ParseAudioFormats(pValue)
{
	var formats = {};
	var parts = String(pValue == null ? "" : pValue).split(",");
	for (var i = 0; i < parts.length; ++i)
	{
		var ext = String(parts[i]).replace(/^\s+|\s+$/g, "").toLowerCase();
		if (ext.charAt(0) == ".")
			ext = ext.substr(1);
		if (ext.length > 0)
			formats[ext] = true;
	}
	return formats;
}

// Returns whether a filename's extension is in a library's format list.
// If no library is given, the current library's format list is used.
//
// Parameters:
//  pName: The filename to check.
//  pLibrary: Optional library object whose filetypes should be used.
//
// Return value: Boolean - true if the extension is configured.
function IsConfiguredAudioFormat(pName, pLibrary)
{
	var ext = String(file_getext(pName)).toLowerCase();
	if (ext.charAt(0) == ".")
		ext = ext.substr(1);
	var formats = CurrentLibraryFormats();
	if (pLibrary != null && pLibrary.filetypes != null)
		formats = pLibrary.filetypes;
	return (ext.length > 0 && formats[ext] === true);
}

// Builds a sorted, comma-separated list of the current library's configured
// extensions.
//
// Return value: The extension list, or "none" if no extensions are enabled.
function ConfiguredFormatListText()
{
	var names = [];
	var formats = CurrentLibraryFormats();
	for (var ext in formats)
	{
		if (formats[ext] === true)
			names.push(ext);
	}
	names.sort();
	if (names.length == 0)
		return "none";
	return names.join(", ");
}

// Queries SyncTERM for MIDI, tracker-module, libsndfile, and cache support.
// If the user's BBS sound setting is off, or the terminal cannot play this
// door's audio, a message is shown and the function returns false.
//
// Return value: Boolean - true if the door can continue.
function CheckAudioSupport()
{
	if ((typeof(user.settings) === "number") && ((user.settings & USER_NO_SOUND) == USER_NO_SOUND))
	{
		ShowUnsupportedAudioMsg("Your user settings have BBS sound turned off.");
		return false;
	}

	gAudioCaps.midi = QueryFeature("midi", 102);
	gAudioCaps.module = QueryFeature("module", 103);
	gAudioCaps.libsndfile = (gCTerm.query_audio() === 1);
	gAudioCaps.cache = (gSyncTERMCache != null && gSyncTERMCache.supported);

	if (!gAudioCaps.cache || (!gAudioCaps.midi && !gAudioCaps.module && !gAudioCaps.libsndfile))
	{
		ShowUnsupportedAudioMsg("This terminal does not support SyncTERM audio playback.");
		return false;
	}
	return true;
}

// Queries one SyncTERM feature and reads the CSI reply.  The query is
// retried once if the first reply does not match.
//
// Parameters:
//  pFeatureName: The SyncTERM feature name, such as "midi" or "module".
//  pFeatureId: The numeric feature ID used in the CSI reply.
//
// Return value: Boolean - true if the terminal reported the feature as
//               available.
function QueryFeature(pFeatureName, pFeatureId)
{
	if (gCTerm == null || typeof(gCTerm.query_fb) !== "function")
		return false;
	var pattern = new RegExp("\\x1b\\[=7;" + pFeatureId + ";([01])n");
	for (var attempt = 0; attempt < 2; ++attempt)
	{
		var reply = gCTerm.query_fb("\x1b_SyncTERM:Q;" + pFeatureName + "\x1b\\", "n");
		var match = String(reply).match(pattern);
		if (match != null)
			return (match[1] === "1");
	}
	return false;
}

// Displays a message that this session cannot play audio, then pauses.
//
// Parameters:
//  pReason: The reason text to display.
function ShowUnsupportedAudioMsg(pReason)
{
	if (gUsingRIP)
	{
		ShowRIPMessage([
			pReason,
			"This door needs SyncTERM 2.0, or another terminal with",
			"SyncTERM audio APCs, so it can play MIDI, tracker modules,",
			"and playlists."
		]);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01y" + AUDIO_PLAYER_NAME + "\x01n");
	console.crlf();
	console.crlf();
	console.print("\x01n\x01w" + pReason + "\x01n");
	console.crlf();
	console.print("\x01cThis door needs SyncTERM 2.0 (or another terminal with SyncTERM");
	console.crlf();
	console.print("audio APCs) so it can play MIDI, tracker modules, and playlists.\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Displays the main menu and returns the next program state.
//
// Return value: MAIN_MENU, SHOW_FILES, SHOW_LIBRARIES, or EXIT_PLAYER.
function DoMainMenu()
{
	var nextState = MAIN_MENU;
	var userChoice = null;
	if (gUsingRIP)
	{
		DisplayMainScreenRIP();
		if (gMainMenuRIP == null)
		{
			gMainMenuRIP = new RIPLightbarMenu(gRIP.MAIN_MENU_X, gRIP.MAIN_MENU_Y, gRIP.MAIN_MENU_W, gRIP.MAIN_MENU_H, true);
			gMainMenuRIP.hotkeyCaseSensitive = false;
			if (HasMultipleLibraries())
				gMainMenuRIP.Add("Show libraries", SHOW_FILES_OPT, "S");
			else
				gMainMenuRIP.Add("Show files", SHOW_FILES_OPT, "S");
			gMainMenuRIP.Add("Virtual MIDI Keyboard", MIDI_KEYBOARD_OPT, "V");
			gMainMenuRIP.Add("Help", HELP_OPT, "H");
			gMainMenuRIP.AddItemHotkey(HELP_OPT, "?");
			gMainMenuRIP.Add("Quit", QUIT_OPT, "Q");
			gMainMenuRIP.AddAdditionalQuitKeys("qQ");
		}
		userChoice = gMainMenuRIP.GetVal();
	}
	else
	{
		console.clear("N");
		var mainScrRetObj = DisplayMainScreen(false);
		if (gMainMenu == null)
		{
			gMainMenu = new DDLightbarMenu(mainScrRetObj.optMenuX, mainScrRetObj.optMenuY, 24, 4);
			gMainMenu.hotkeyCaseSensitive = false;
			if (HasMultipleLibraries())
				gMainMenu.Add("&Show libraries", SHOW_FILES_OPT, "S");
			else
				gMainMenu.Add("&Show files", SHOW_FILES_OPT, "S");
			gMainMenu.Add("&Virtual MIDI Keyboard", MIDI_KEYBOARD_OPT, "V");
			gMainMenu.Add("&Help", HELP_OPT, "H");
			gMainMenu.AddItemHotkey(HELP_OPT, "?");
			gMainMenu.Add("&Quit", QUIT_OPT, "Q");
			gMainMenu.AddAdditionalQuitKeys("qQ");
			gMainMenu.colors.itemColor = "\x01n\x01w";
			gMainMenu.colors.selectedItemColor = "\x01n\x01" + "4\x01w\x01h";
		}
		userChoice = gMainMenu.GetVal(true);
	}
	var lastInput = (gUsingRIP && gMainMenuRIP != null ? gMainMenuRIP.lastUserInput : (gMainMenu != null ? gMainMenu.lastUserInput : null));
	if (userChoice == SHOW_FILES_OPT)
	{
		if (HasMultipleLibraries())
			nextState = SHOW_LIBRARIES;
		else
		{
			gCurrentLibrary = gAccessibleLibraries[0];
			nextState = SHOW_FILES;
		}
	}
	else if (userChoice == MIDI_KEYBOARD_OPT)
		nextState = MIDI_KEYBOARD;
	else if (userChoice == HELP_OPT || lastInput == "?")
	{
		ShowHelpScreen("main");
		nextState = MAIN_MENU;
	}
	else if ((userChoice == QUIT_OPT) || (userChoice == null))
		nextState = EXIT_PLAYER;
	return nextState;
}

// Draws the main screen, including the title, capability line, library
// line, version box, and menu number boxes.
//
// Parameters:
//  pClearScr: Optional boolean - Whether to clear the screen first.
//             Defaults to true.
//
// Return value: An object with optMenuX and optMenuY, the starting
//               coordinates for the main lightbar menu.
function DisplayMainScreen(pClearScr)
{
	if (gUsingRIP)
	{
		DisplayMainScreenRIP();
		return { optMenuX: gRIP.MAIN_MENU_X, optMenuY: gRIP.MAIN_MENU_Y };
	}
	var clearScr = (typeof(pClearScr) == "boolean" ? pClearScr : true);
	if (clearScr)
		console.clear("N");
	else
		console.attributes = "N";

	DisplayTopScreenBorder();
	DisplayAudioPlayerText();
	DisplayVerAndRegBorders();
	console.gotoxy(1, gBottomBorderRow);
	DisplayBottomScreenBorder();

	var capText = "\x01n\x01b\x01hMIDI: \x01w" + YesNo(gAudioCaps.midi)
	            + "  \x01bModules: \x01w" + YesNo(gAudioCaps.module)
	            + "  \x01bPCM: \x01w" + YesNo(gAudioCaps.libsndfile);
	console.gotoxy(CenterX(capText), 9);
	console.print(capText);

	var dirText = MainScreenLibraryText();
	console.gotoxy(CenterX(dirText), 10);
	console.print(dirText);

	console.attributes = "N";
	console.gotoxy(41, 14);
	console.print(CenterText("\x01n\x01h" + AUDIO_PLAYER_SHORT_NAME + " v\x01c" + AUDIO_PLAYER_VERSION.replace(".", "\x01b.\x01c") + "\x01n", 28));
	console.gotoxy(41, 17);
	console.print(CenterText("\x01n\x01h" + system.operator + "\x01n", 28));
	console.gotoxy(41, 18);
	console.print(CenterText("\x01n\x01h" + system.name + "\x01n", 28));

	var curPos = { x: 7, y: 13 };
	var retObj = { optMenuX: curPos.x + 4, optMenuY: curPos.y };
	for (var optNum = 1; optNum <= 4; ++optNum)
	{
		console.gotoxy(curPos.x, curPos.y++);
		console.print("\x01" + "7\x01h\x01w" + CP437_LEFT_HALF_BLOCK + "\x01n\x01k\x01" + "7" + optNum + "\x01n\x01" + "7\x01k\x01h" + CP437_RIGHT_HALF_BLOCK + "\x01n");
	}
	return retObj;
}

// Draws the RIP main screen.  Stylish RIP bars replace the CP437 borders,
// and "DD Audio Player" is drawn centered in the Complex RIP font at a
// size that fits the screen.
function DisplayMainScreenRIP()
{
	ClearRIPScreen();
	DrawRIPScreenBars();

	var title = "DD Audio Player";
	var titleSize = FitRIPFontSize(title, RIP_FONT_COMPLEX, 600, 3, 36);
	var titleHeight = EstimateRIPTextHeight(RIP_FONT_COMPLEX, titleSize) + 4;
	DrawRIPCenteredLabel(title, 20, titleHeight, RIP_FONT_COMPLEX, titleSize, RIP_COLOR_LT_CYAN);

	var capText = "MIDI: " + YesNo(gAudioCaps.midi)
	            + "   Modules: " + YesNo(gAudioCaps.module)
	            + "   PCM: " + YesNo(gAudioCaps.libsndfile);
	DrawRIPCenteredText(capText, 64, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
	DrawRIPCenteredText(MainScreenLibraryTextPlain(), 78, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_GREEN);

	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_BLUE)
	        + RIPBarNumeric(360, 140, 610, 250)
	        + RIPFillStyleNumeric(1, RIP_COLOR_LT_CYAN)
	        + RIPBarNumeric(360, 140, 610, 142)
	        + RIPBarNumeric(360, 140, 362, 250)
	        + RIPFillStyleNumeric(1, RIP_COLOR_DK_GRAY)
	        + RIPBarNumeric(360, 248, 610, 250)
	        + RIPBarNumeric(608, 140, 610, 250)
	        + RIPNoMore());
	DrawRIPCenteredBoxText(AUDIO_PLAYER_SHORT_NAME + " v" + AUDIO_PLAYER_VERSION, 360, 156, 250, RIP_COLOR_WHITE);
	DrawRIPCenteredBoxText(String(system.operator), 360, 186, 250, RIP_COLOR_YELLOW);
	DrawRIPCenteredBoxText(String(system.name), 360, 210, 250, RIP_COLOR_LT_CYAN);
	DrawRIPText("S  Show    V  Keyboard    H/?  Help    Q  Quit", 48, 292, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_GRAY);
}

// Draws centered RIP text inside a box.
//
// Parameters:
//  pText: The text to draw.
//  pBoxX: The left pixel column of the box.
//  pY: The top pixel row of the text.
//  pBoxW: The box width in pixels.
//  pColor: The RIP text color.
function DrawRIPCenteredBoxText(pText, pBoxX, pY, pBoxW, pColor)
{
	var text = FitRIPTextToWidth(pText, RIP_FONT_DEFAULT, 1, pBoxW - 16);
	var width = EstimateRIPTextWidth(text, RIP_FONT_DEFAULT, 1);
	var x = pBoxX + Math.floor((pBoxW - width) / 2);
	if (x < pBoxX + 6)
		x = pBoxX + 6;
	DrawRIPText(text, x, pY, RIP_FONT_DEFAULT, 1, pColor);
}

// Builds the main-screen library status line without Synchronet attribute
// codes, for RIP drawing.
//
// Return value: The plain library status text.
function MainScreenLibraryTextPlain()
{
	if (HasMultipleLibraries())
		return "Libraries: " + gAccessibleLibraries.length;
	if (gAccessibleLibraries.length == 1)
	{
		var library = gAccessibleLibraries[0];
		return "Library: " + library.description + " (" + library.name + "/)";
	}
	return "Library: audio/";
}

// Draws a RIP header used above the library list and file list.
//
// Parameters:
//  pTitle: The screen title.
//  pHint: The hotkey hint line.
function DrawRIPListHeader(pTitle, pHint)
{
	ClearRIPScreen();
	DrawRIPScreenBars();
	var titleSize = FitRIPFontSize(pTitle, RIP_FONT_COMPLEX, 600, 2, 24);
	DrawRIPCenteredText(pTitle, 18, RIP_FONT_COMPLEX, titleSize, RIP_COLOR_LT_CYAN);
	DrawRIPCenteredText(pHint, 44, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);
}

// Draws the decorative top border used on the door screens.
function DisplayTopScreenBorder()
{
	if (gUsingRIP)
	{
		SendRIP(BuildRIPStylishBar(0, gRIP.TOP_BAR_H) + RIPNoMore());
		return;
	}
	if (typeof(DisplayTopScreenBorder.borderText) !== "string")
	{
		DisplayTopScreenBorder.borderText = strRepeat("\x01n\x01b" + CP437_LOWER_HALF_BLOCK + "\x01h" + CP437_BLACK_SQUARE + "\x01c" + CP437_UPPER_HALF_BLOCK + "\x01b" + CP437_BLACK_SQUARE, 19);
		DisplayTopScreenBorder.borderText += "\x01n\x01b" + CP437_LOWER_HALF_BLOCK;
	}
	console.attributes = "N";
	console.print(DisplayTopScreenBorder.borderText);
	console.attributes = "N";
}

// Draws the decorative bottom border used on the door screens.
function DisplayBottomScreenBorder()
{
	if (gUsingRIP)
	{
		SendRIP(BuildRIPStylishBar(gRIP.BOTTOM_BAR_Y, gRIP.BOTTOM_BAR_H) + RIPNoMore());
		return;
	}
	if (typeof(DisplayBottomScreenBorder.borderText) !== "string")
	{
		DisplayBottomScreenBorder.borderText = " " + strRepeat("\x01n\x01b" + CP437_UPPER_HALF_BLOCK + "\x01h" + CP437_BLACK_SQUARE + "\x01c" + CP437_LOWER_HALF_BLOCK + "\x01b" + CP437_BLACK_SQUARE, 19);
		DisplayBottomScreenBorder.borderText += "\x01n\x01b" + CP437_UPPER_HALF_BLOCK;
	}
	console.attributes = "N";
	console.print(DisplayBottomScreenBorder.borderText);
	console.attributes = "N";
}

// Draws the CP437 "DD AUDIO PLAYER" title on the main screen.
function DisplayAudioPlayerText()
{
	if (typeof(DisplayAudioPlayerText.lines) === "undefined")
	{
		var B = CP437_FULL_BLOCK;
		var H = CP437_LOWER_HALF_BLOCK;
		var U = CP437_UPPER_HALF_BLOCK;
		// Printable CP437 block letters.  Do not use CP437_EIGHTH_NOTE here:
		// that character is 0x0D, which Synchronet prints as a carriage return.
		DisplayAudioPlayerText.lines = [
			"\x01n\x01h\x01c" + B + B + B + H + " " + B + B + B + H + "  " + " " + B + B + "  " + B + "   " + B + " " + B + B + B + H + "  " + U + B + U + "  " + H + H + H + H,
			"\x01n\x01h\x01c" + B + "  " + B + " " + B + "  " + B + "  " + B + B + B + B + " " + B + "   " + B + " " + B + "  " + B + "   " + B + "   " + B + "  " + B,
			"\x01n\x01h\x01c" + B + B + B + U + " " + B + B + B + U + "  " + B + "  " + B + " " + U + H + H + H + U + " " + B + B + B + U + " " + H + H + B + H + H + " " + U + H + H + U,
			"\x01n\x01h\x01m" + B + U + U + H + " " + B + "    " + H + U + U + H + " " + B + "   " + B + " " + B + U + U + U + " " + B + U + U + H,
			"\x01n\x01h\x01m" + B + H + H + U + " " + B + "    " + B + H + H + B + " " + U + H + H + B + U + " " + B + H + H + "  " + B + H + H + U,
			"\x01n\x01h\x01m" + B + "    " + B + H + H + H + " " + B + "  " + B + "   " + B + "   " + B + H + H + H + " " + B + "  " + B
		];
	}

	console.attributes = "N";
	console.crlf();
	for (var i = 0; i < DisplayAudioPlayerText.lines.length; ++i)
	{
		console.print(CenterText(DisplayAudioPlayerText.lines[i], console.screen_columns));
		console.crlf();
	}
	console.attributes = "N";
}

// Draws the version and registered-to boxes on the main screen.
function DisplayVerAndRegBorders()
{
	if (typeof(DisplayVerAndRegBorders.borderLines) === "undefined")
	{
		var H2 = strRepeat(CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE, 2);
		var H3 = strRepeat(CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE, 3);
		DisplayVerAndRegBorders.borderLines = [
			"\x01b\x01h" + CP437_BOX_DRAWINGS_UPPER_LEFT_SINGLE + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + H2 + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + H2 + "\x01h\x01k" + H3 + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + H2 + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + H2 + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + H2 + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_UPPER_RIGHT_SINGLE,
			"\x01n\x01b" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL + "\x01n                            \x01k\x01h" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL,
			"\x01b" + CP437_BOX_DRAWINGS_LOWER_LEFT_SINGLE + H2 + "\x01k" + H2 + "\x01n\x01b" + H3 + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + H2 + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + H2 + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_LOWER_RIGHT_SINGLE,
			CP437_BOX_DRAWINGS_UPPER_LEFT_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + H3 + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL_AND_LEFT + " \x01n\x01bR\x01he\x01n\x01bgistere\x01h\x01kd To: \x01b" + CP437_BOX_DRAWINGS_LIGHT_LEFT_T + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + CP437_BOX_DRAWINGS_UPPER_RIGHT_SINGLE,
			"\x01n\x01b" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL + "\x01n                            \x01b\x01h" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL,
			"\x01n\x01k\x01h" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL + "\x01n                            \x01b" + CP437_BOX_DRAWINGS_LIGHT_VERTICAL,
			"\x01h" + CP437_BOX_DRAWINGS_LOWER_LEFT_SINGLE + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + H3 + "\x01k" + H2 + "\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + H3 + "\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + H2 + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01n\x01b" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01h\x01k" + CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE + "\x01b" + CP437_BOX_DRAWINGS_LOWER_RIGHT_SINGLE
		];
	}

	var curPos = { x: 40, y: 13 };
	console.gotoxy(curPos.x, curPos.y++);
	console.attributes = "N";
	for (var i = 0; i < DisplayVerAndRegBorders.borderLines.length; ++i)
	{
		console.print(DisplayVerAndRegBorders.borderLines[i]);
		console.gotoxy(curPos.x, curPos.y++);
	}
	console.attributes = "N";
}

// Builds the main-screen library status line.
//
// Return value: The library status text, including Synchronet attribute
//               codes.
function MainScreenLibraryText()
{
	if (HasMultipleLibraries())
		return "\x01n\x01b\x01hLibraries: \x01w" + gAccessibleLibraries.length;
	if (gAccessibleLibraries.length == 1)
	{
		var library = gAccessibleLibraries[0];
		return "\x01n\x01b\x01hLibrary: \x01w" + library.description + " \x01b(" + library.name + "/)";
	}
	return "\x01n\x01b\x01hLibrary: \x01waudio/";
}

// Returns the program state to use when leaving the file list.
//
// Return value: SHOW_LIBRARIES if the user can open more than one library,
//               otherwise MAIN_MENU.
function FileListBackState()
{
	return (HasMultipleLibraries() ? SHOW_LIBRARIES : MAIN_MENU);
}

// Displays the library list and returns the next program state.
//
// Return value: MAIN_MENU, SHOW_FILES, SHOW_LIBRARIES, or EXIT_PLAYER.
function DoShowLibraries()
{
	gAccessibleLibraries = GetAccessibleLibraries();
	if (gAccessibleLibraries.length == 0)
	{
		ShowNoLibraryAccessMsg();
		return EXIT_PLAYER;
	}
	if (gAccessibleLibraries.length == 1)
	{
		gCurrentLibrary = gAccessibleLibraries[0];
		return SHOW_FILES;
	}

	var chosenIdx = null;
	if (gUsingRIP)
	{
		DrawRIPListHeader("Audio Libraries", "Enter=Open   Q/ESC=Back");
		var libraryMenuRIP = new RIPLightbarMenu(gRIP.MENU_X, gRIP.MENU_Y, gRIP.MENU_W, gRIP.MENU_H, true);
		libraryMenuRIP.hotkeyCaseSensitive = false;
		libraryMenuRIP.AddAdditionalQuitKeys("qQ");
		for (var ri = 0; ri < gAccessibleLibraries.length; ++ri)
			libraryMenuRIP.Add(String(gAccessibleLibraries[ri].description), ri);
		if (gLastLibraryIdx >= 0 && gLastLibraryIdx < gAccessibleLibraries.length)
			libraryMenuRIP.selectedItemIdx = gLastLibraryIdx;
		chosenIdx = libraryMenuRIP.GetVal();
	}
	else
	{
		console.clear("N");
		DisplayTopScreenBorder();
		console.gotoxy(1, 2);
		console.print(CenterText("\x01n\x01h\x01c" + CP437_BEAMED_EIGHTH_NOTES + "  Audio Libraries  " + CP437_EIGHTH_NOTE + "\x01n", console.screen_columns));
		console.gotoxy(1, 3);
		console.print(CenterText("\x01n\x01bEnter\x01h=\x01n\x01cOpen   \x01bQ/ESC\x01h=\x01n\x01cBack\x01n", console.screen_columns));

		var menuY = 5;
		var menuHeight = gBottomBorderRow - menuY - 1;
		var menuWidth = 62;
		var menuX = 8;
		var libraryMenu = new DDLightbarMenu(menuX, menuY, menuWidth, menuHeight);
		libraryMenu.hotkeyCaseSensitive = false;
		libraryMenu.ampersandHotkeysInItems = false;
		libraryMenu.scrollbarEnabled = true;
		libraryMenu.borderEnabled = true;
		libraryMenu.topBorderText = " Library ";
		libraryMenu.bottomBorderText = " Enter=Open  Q/ESC=Back ";
		libraryMenu.AddAdditionalQuitKeys("qQ");
		libraryMenu.colors.itemColor = "\x01n\x01c";
		libraryMenu.colors.selectedItemColor = "\x01n\x01" + "4\x01w\x01h";
		libraryMenu.colors.borderColor = "\x01n\x01b\x01h";

		for (var i = 0; i < gAccessibleLibraries.length; ++i)
			libraryMenu.Add(FormatLibraryMenuItem(gAccessibleLibraries[i], menuWidth - 2), i);

		if (gLastLibraryIdx >= 0 && gLastLibraryIdx < gAccessibleLibraries.length)
			libraryMenu.selectedItemIdx = gLastLibraryIdx;

		console.gotoxy(1, gBottomBorderRow);
		DisplayBottomScreenBorder();

		chosenIdx = libraryMenu.GetVal(true);
	}
	if (chosenIdx == null)
		return MAIN_MENU;

	gLastLibraryIdx = chosenIdx;
	gCurrentLibrary = gAccessibleLibraries[chosenIdx];
	if (!UserMeetsLibraryARS(gCurrentLibrary))
	{
		if (gUsingRIP)
			ShowRIPMessage(["You do not have access to that audio library."]);
		else
		{
			console.clear("N");
			console.crlf();
			console.print("\x01n\x01h\x01yYou do not have access to that audio library.\x01n");
			console.crlf();
			console.pause();
		}
		return SHOW_LIBRARIES;
	}
	return SHOW_FILES;
}

// Formats one library-list menu item.  The library description uses the
// full width of the menu.
//
// Parameters:
//  pLibrary: The library object to display.
//  pWidth: The menu item width.
//
// Return value: The formatted menu item text.
function FormatLibraryMenuItem(pLibrary, pWidth)
{
	var desc = String(pLibrary.description);
	if (desc.length > pWidth)
		desc = desc.substr(0, pWidth - 1) + "\x1b";
	return format("%-" + pWidth + "s", desc);
}

// Displays the file list for the current library and plays a chosen file.
// Subdirectories are listed in the same menu.  Selecting a subdirectory
// opens that folder.  While browsing a nested folder, B goes back one
// directory, H returns to the library's first directory, and Q returns
// to the main menu.
//
// Return value: MAIN_MENU, SHOW_FILES, or SHOW_LIBRARIES.
function DoShowFiles()
{
	if (gCurrentLibrary == null)
	{
		if (gAccessibleLibraries.length == 1)
			gCurrentLibrary = gAccessibleLibraries[0];
		else
			return (HasMultipleLibraries() ? SHOW_LIBRARIES : MAIN_MENU);
	}
	if (!UserMeetsLibraryARS(gCurrentLibrary))
	{
		if (gUsingRIP)
			ShowRIPMessage(["You do not have access to that audio library."]);
		else
		{
			console.clear("N");
			console.crlf();
			console.print("\x01n\x01h\x01yYou do not have access to that audio library.\x01n");
			console.crlf();
			console.pause();
		}
		return FileListBackState();
	}

	gCurrentLibrary.dir = GetLibraryDir(gCurrentLibrary.name);
	var homeDir = gCurrentLibrary.dir;
	if (!file_isdir(homeDir))
	{
		ShowNoPlayableFilesInLibraryMsg();
		return FileListBackState();
	}

	var browseDir = homeDir;
	while (bbs.online && !js.terminated)
	{
		var items = ListLibraryDirContents(gCurrentLibrary, browseDir);
		var inSubdir = !SameBrowseDir(browseDir, homeDir);
		if (items.length == 0)
		{
			if (inSubdir)
			{
				ShowEmptyBrowseDirMsg();
				browseDir = ParentBrowseDir(browseDir, homeDir);
				continue;
			}
			ShowNoPlayableFilesInLibraryMsg();
			return FileListBackState();
		}

		var title = FileListTitle(gCurrentLibrary, browseDir, homeDir);
		var hintRIP = (inSubdir ? "Enter=Select  /=Search  N=Next  B=Back  Q=Menu" : "Enter=Play  /=Search  N=Next  Q/ESC=Back");
		var hintANSI = (inSubdir ? "\x01n\x01bEnter\x01h=\x01n\x01cSelect  \x01b/\x01h=\x01n\x01cSearch  \x01bN\x01h=\x01n\x01cNext  \x01bB\x01h=\x01n\x01cBack  \x01bQ\x01h=\x01n\x01cMenu\x01n" : "\x01n\x01bEnter\x01h=\x01n\x01cPlay  \x01b/\x01h=\x01n\x01cSearch  \x01bN\x01h=\x01n\x01cNext  \x01bQ/ESC\x01h=\x01n\x01cBack\x01n");
		var bottomHint = (inSubdir ? " Enter=Select  /=Search  N=Next  B/H/Q " : " Enter=Play  /=Search  N=Next  Q/ESC=Back ");
		var browseKey = BrowseIndexKey(gCurrentLibrary.name, browseDir, homeDir);
		var menuResult = RunFileListMenu(items, title, hintRIP, hintANSI, bottomHint, browseKey);
		var chosenIdx = menuResult.chosenIdx;
		var lastInput = menuResult.lastInput;

		if (chosenIdx == null)
		{
			var navKey = FileListNavKey(lastInput);
			if (navKey == "Q")
				return (inSubdir ? MAIN_MENU : FileListBackState());
			if (navKey == "H")
			{
				browseDir = homeDir;
				continue;
			}
			if ((navKey == "B" || navKey == "ESC") && inSubdir)
			{
				browseDir = ParentBrowseDir(browseDir, homeDir);
				continue;
			}
			return FileListBackState();
		}

		gLastFileIdxByLibrary[browseKey] = chosenIdx;
		var chosenItem = items[chosenIdx];
		if (chosenItem != null && chosenItem.isDir)
		{
			if (PathIsInsideDir(chosenItem.path, homeDir) || SameBrowseDir(chosenItem.path, homeDir))
				browseDir = backslash(StripTrailingSlash(chosenItem.path));
			continue;
		}

		PlayChosenFile(chosenItem);
		DrainPendingInput(250);
	}
	return FileListBackState();
}

// Shows the message used when a library has no playable audio files.
function ShowNoPlayableFilesInLibraryMsg()
{
	if (gUsingRIP)
	{
		ShowRIPMessage([
			"No playable audio files were found in this library.",
			"This terminal can play: " + SupportedTypeListText(),
			"Configured formats: " + ConfiguredFormatListText(),
			"The file list shows only configured formats this terminal can play."
		]);
		return;
	}
	console.clear("N");
	DisplayTopScreenBorder();
	console.crlf();
	console.print("\x01n\x01h\x01yNo playable audio files were found in this library.\x01n");
	console.crlf();
	console.print("\x01cThis terminal can play: \x01w" + SupportedTypeListText() + "\x01n");
	console.crlf();
	console.print("\x01cConfigured formats: \x01w" + ConfiguredFormatListText() + "\x01n");
	console.crlf();
	console.print("\x01cThe file list shows only configured formats this terminal can play.\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Shows a short message when a nested folder has no playable files.
function ShowEmptyBrowseDirMsg()
{
	if (gUsingRIP)
	{
		ShowRIPMessage(["No playable audio files were found in this folder."]);
		return;
	}
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01yNo playable audio files were found in this folder.\x01n");
	console.crlf();
	console.pause();
}

// Builds the file-list title, including the nested folder path when the
// user is browsing below the library's first directory.
//
// Parameters:
//  pLibrary: The current library object.
//  pBrowseDir: The directory currently being listed.
//  pHomeDir: The library's first directory.
//
// Return value: The title text.
function FileListTitle(pLibrary, pBrowseDir, pHomeDir)
{
	var title = String(pLibrary != null ? pLibrary.description : "");
	var rel = RelativeBrowsePath(pBrowseDir, pHomeDir);
	if (rel.length > 0)
		title += " / " + rel;
	return title;
}

// Builds the saved-highlight key for a library directory.
//
// Parameters:
//  pLibraryName: The library subdirectory name.
//  pBrowseDir: The directory currently being listed.
//  pHomeDir: The library's first directory.
//
// Return value: The key used in gLastFileIdxByLibrary.
function BrowseIndexKey(pLibraryName, pBrowseDir, pHomeDir)
{
	var rel = RelativeBrowsePath(pBrowseDir, pHomeDir);
	if (rel.length == 0)
		return String(pLibraryName);
	return String(pLibraryName) + "|" + rel;
}

// Converts a file-list keypress into a navigation name.
//
// Parameters:
//  pInput: The last keypress from the lightbar menu.
//
// Return value: "ESC", an uppercase letter, or the original key text.
function FileListNavKey(pInput)
{
	if (pInput == null)
		return "";
	var key = String(pInput);
	if (key == KEY_ESC || key == "\x1b")
		return "ESC";
	if (key.length == 1)
		return key.toUpperCase();
	return key;
}

// Drops leftover playback keys and SyncTERM status replies so they cannot
// quit the file list as soon as it is shown again.
//
// Parameters:
//  pWaitMs: Optional number of milliseconds to keep reading leftover input.
//           Defaults to 150.
function DrainPendingInput(pWaitMs)
{
	var waitMs = (typeof(pWaitMs) === "number" ? pWaitMs : 150);
	var deadline = system.timer + (waitMs / 1000);
	while (system.timer < deadline)
	{
		var ch = console.inkey(K_NOECHO | K_NOSPIN, 20);
		if (ch == "")
			mswait(10);
	}
	if (typeof(console.clearkeybuffer) === "function")
		console.clearkeybuffer();
	console.aborted = false;
}

// Formats one file-list menu item.  A subdirectory is marked with a
// trailing slash and DIR in the type column.
//
// Parameters:
//  pItem: The file or directory object to display.
//  pWidth: The menu item width.
//
// Return value: The formatted menu item text.
function FormatBrowseMenuItem(pItem, pWidth, pScrollOffset)
{
	if (pItem != null && pItem.isDir)
		return FormatDirMenuItem(pItem, pWidth, pScrollOffset);
	return FormatFileMenuItem(pItem, pWidth, pScrollOffset);
}

// Formats one file-list menu item with the filename, type, and size.
//
// Parameters:
//  pFile: The file object to display.
//  pWidth: The menu item width.
//
// Return value: The formatted menu item text.
function FormatFileMenuItem(pFile, pWidth, pScrollOffset)
{
	var typeStr = pFile.type;
	var sizeStr = FileSizeText(pFile.size);
	var nameWidth = FileListNameWidth(pWidth);
	var name = ScrolledMenuName(pFile.name, nameWidth, pScrollOffset);
	return format("%-" + nameWidth + "s %-4s %6s", name, typeStr, sizeStr);
}

// Formats one subdirectory menu item so the folder is easy to see.
//
// Parameters:
//  pDir: The directory object to display.
//  pWidth: The menu item width.
//
// Return value: The formatted menu item text.
function FormatDirMenuItem(pDir, pWidth, pScrollOffset)
{
	var nameWidth = FileListNameWidth(pWidth);
	var name = ScrolledMenuName(String(pDir.name) + "/", nameWidth, pScrollOffset);
	return format("%-" + nameWidth + "s %-4s %6s", name, "DIR", "");
}

// Returns the filename column width used by a file-list menu item.
//
// Parameters:
//  pWidth: The menu item width.
//
// Return value: The name column width.
function FileListNameWidth(pWidth)
{
	var nameWidth = pWidth - 14;
	if (nameWidth < 12)
		nameWidth = 12;
	return nameWidth;
}

// Shortens a menu name to a fixed width.  A long name ends with a visible
// ">" marker.  The earlier truncation marker was the CP437 left arrow,
// which is the ESC character.  The lightbar menu strips that character,
// so the type column moved one place to the left.
//
// Parameters:
//  pName: The filename or directory name to show.
//  pWidth: The name column width.
//
// Return value: The name, truncated to pWidth characters when needed.
function TruncateMenuName(pName, pWidth)
{
	return ScrolledMenuName(pName, pWidth, 0);
}

// Returns the visible window of a menu name at a scroll offset.  A name
// that fits is returned unchanged.  A long name keeps a ">" marker while
// more characters remain to the right, and a "<" marker after the name
// has been scrolled away from the start.
//
// Parameters:
//  pName: The filename or directory name to show.
//  pWidth: The name column width.
//  pOffset: The number of characters to scroll to the right.
//
// Return value: The name text that fits in the column.
function ScrolledMenuName(pName, pWidth, pOffset)
{
	var name = String(pName);
	var width = (typeof(pWidth) === "number" ? pWidth : 0);
	if (width < 1)
		return "";
	if (name.length <= width)
		return name;

	var offset = (typeof(pOffset) === "number" && pOffset > 0 ? Math.floor(pOffset) : 0);
	var maxOffset = MaxMenuNameScrollOffset(name, width);
	if (offset > maxOffset)
		offset = maxOffset;
	if (offset <= 0)
		return name.substr(0, width - 1) + ">";

	var rest = name.substr(offset);
	if (rest.length <= width - 1)
		return "<" + rest;
	return "<" + rest.substr(0, width - 2) + ">";
}

// Returns the farthest right scroll offset for a long menu name.
//
// Parameters:
//  pName: The filename or directory name.
//  pWidth: The name column width.
//
// Return value: The maximum scroll offset, or 0 if the name already fits.
function MaxMenuNameScrollOffset(pName, pWidth)
{
	var name = String(pName);
	var width = (typeof(pWidth) === "number" ? pWidth : 0);
	if (width < 2 || name.length <= width)
		return 0;
	var maxOffset = name.length - (width - 1);
	if (maxOffset < 1)
		maxOffset = 1;
	return maxOffset;
}

// Lets Left and Right scroll the highlighted file-list name.  Only that
// one name moves.  Moving to another item restores the start of the name.
//
// Parameters:
//  pMenu: The ANSI or RIP file-list menu.
//  pItems: The directory and file objects shown in the menu.
//  pItemWidth: The menu item width used to format each row.
//  pRIP: Boolean - true when the menu is a RIPLightbarMenu.
function EnableFileListNameScroll(pMenu, pItems, pItemWidth, pRIP)
{
	if (pMenu == null)
		return;

	pMenu.fileListItems = pItems;
	pMenu.fileListItemWidth = pItemWidth;
	pMenu.fileListNameOffset = 0;
	pMenu.fileListScrollItemIdx = pMenu.selectedItemIdx;
	pMenu.fileListNameScrollRIP = (pRIP === true);

	var originalGetItem = pMenu.GetItem;
	pMenu.GetItem = function(pIdx) {
		SyncFileListNameScroll(this);
		var item = originalGetItem.call(this, pIdx);
		if (item == null)
			return null;
		if (pIdx != this.selectedItemIdx || this.fileListNameOffset <= 0)
			return item;
		var srcItem = (this.fileListItems != null ? this.fileListItems[pIdx] : null);
		if (srcItem == null)
			return item;
		var scrolledItem = {};
		for (var key in item)
			scrolledItem[key] = item[key];
		scrolledItem.text = FormatBrowseMenuItem(srcItem, this.fileListItemWidth, this.fileListNameOffset);
		return scrolledItem;
	};

	if (pRIP === true)
	{
		pMenu.noHorizontalScrollbar = true;
		return;
	}

	pMenu.scrollUpAlternateKey = "";
	pMenu.scrollDownAlternateKey = "";
	pMenu.OnCustomKey = function(pKey) {
		if (pKey != KEY_LEFT && pKey != KEY_RIGHT)
			return false;
		ScrollSelectedFileListName(this, pKey == KEY_RIGHT ? 1 : -1);
		return true;
	};
}

// Resets filename scrolling when the highlighted file-list item changes.
//
// Parameters:
//  pMenu: The file-list menu.
function SyncFileListNameScroll(pMenu)
{
	if (pMenu == null)
		return;
	if (pMenu.selectedItemIdx != pMenu.fileListScrollItemIdx)
	{
		pMenu.fileListNameOffset = 0;
		pMenu.fileListScrollItemIdx = pMenu.selectedItemIdx;
	}
}

// Scrolls the highlighted file-list name left or right by one character.
//
// Parameters:
//  pMenu: The file-list menu.
//  pDelta: 1 to scroll right, -1 to scroll left.
function ScrollSelectedFileListName(pMenu, pDelta)
{
	if (pMenu == null || (pDelta !== 1 && pDelta !== -1))
		return;

	SyncFileListNameScroll(pMenu);
	var items = pMenu.fileListItems;
	var idx = pMenu.selectedItemIdx;
	if (items == null || idx < 0 || idx >= items.length)
		return;

	var srcItem = items[idx];
	var fullName = (srcItem != null && srcItem.isDir ? String(srcItem.name) + "/" : String(srcItem != null ? srcItem.name : ""));
	var nameWidth = FileListNameWidth(pMenu.fileListItemWidth);
	var maxOffset = MaxMenuNameScrollOffset(fullName, nameWidth);
	if (maxOffset <= 0)
		return;

	var newOffset = pMenu.fileListNameOffset + pDelta;
	if (newOffset < 0)
		newOffset = 0;
	if (newOffset > maxOffset)
		newOffset = maxOffset;
	if (newOffset == pMenu.fileListNameOffset)
		return;

	pMenu.fileListNameOffset = newOffset;
	if (pMenu.fileListNameScrollRIP)
	{
		if (typeof(pMenu._buildItemRIP) === "function" && typeof(pMenu._sendRIP) === "function")
		{
			var rip = pMenu._buildItemRIP(idx, true);
			if (typeof(RIPGotoXYNumeric) === "function")
				rip += RIPGotoXYNumeric(0, 0);
			pMenu._sendRIP(rip);
		}
		return;
	}
	if (typeof(pMenu.WriteItemAtItsLocation) === "function")
		pMenu.WriteItemAtItsLocation(idx, true, false);
}

// Shows the file-list menu and handles / search and N for the next match.
// Search stays in the current directory listing, matching the area chooser
// lightbar search: / asks for text, the first match from the highlighted
// item is selected, and the search wraps to the start if needed.
//
// Parameters:
//  pItems: The directory and file objects shown in the menu.
//  pTitle: The screen title.
//  pHintRIP: The RIP hotkey hint.
//  pHintANSI: The ANSI hotkey hint.
//  pBottomHint: The ANSI menu bottom-border hint.
//  pBrowseKey: The saved-highlight key for this directory.
//
// Return value: An object with chosenIdx and lastInput.
function RunFileListMenu(pItems, pTitle, pHintRIP, pHintANSI, pBottomHint, pBrowseKey)
{
	var items = (pItems != null ? pItems : []);
	var menu = null;
	var itemWidth = 60;
	if (gUsingRIP)
	{
		DrawRIPListHeader(pTitle, pHintRIP);
		menu = new RIPLightbarMenu(gRIP.MENU_X, gRIP.MENU_Y, gRIP.MENU_W, gRIP.MENU_H, true);
		menu.hotkeyCaseSensitive = false;
		menu.AddAdditionalQuitKeys("bBhHqQ/nN");
		itemWidth = Math.floor((gRIP.MENU_W - 28) / 8);
		for (var ri = 0; ri < items.length; ++ri)
			menu.Add(FormatBrowseMenuItem(items[ri], itemWidth), ri);
	}
	else
	{
		var menuY = 5;
		var menuHeight = gBottomBorderRow - menuY - 1;
		var menuWidth = 62;
		var menuX = 8;
		itemWidth = menuWidth - 2;
		menu = new DDLightbarMenu(menuX, menuY, menuWidth, menuHeight);
		menu.hotkeyCaseSensitive = false;
		menu.ampersandHotkeysInItems = false;
		menu.scrollbarEnabled = true;
		menu.borderEnabled = true;
		menu.topBorderText = " Filename ";
		menu.bottomBorderText = pBottomHint;
		menu.AddAdditionalQuitKeys("bBhHqQ/nN");
		menu.colors.itemColor = "\x01n\x01c";
		menu.colors.selectedItemColor = "\x01n\x01" + "4\x01w\x01h";
		menu.colors.borderColor = "\x01n\x01b\x01h";
		for (var i = 0; i < items.length; ++i)
			menu.Add(FormatBrowseMenuItem(items[i], itemWidth), i);
	}

	var lastFileIdx = gLastFileIdxByLibrary[pBrowseKey];
	if (typeof(lastFileIdx) === "number" && lastFileIdx >= 0 && lastFileIdx < items.length)
		menu.selectedItemIdx = lastFileIdx;
	EnableFileListNameScroll(menu, items, itemWidth, gUsingRIP);

	DrawFileListScreen(pTitle, pHintRIP, pHintANSI);
	DrainPendingInput(200);

	var lastSearchText = "";
	var lastSearchFoundIdx = -1;
	var chosenIdx = null;
	var lastInput = null;
	var drawMenu = true;
	while (bbs.online && !js.terminated)
	{
		chosenIdx = GetFileListMenuVal(menu, gUsingRIP, drawMenu);
		lastInput = menu.lastUserInput;
		drawMenu = true;
		if (chosenIdx != null)
			break;

		var navKey = FileListNavKey(lastInput);
		if (navKey == "/")
		{
			var searchText = PromptFileListSearch(lastSearchText);
			if (typeof(searchText) === "string")
				lastSearchText = searchText;
			if (typeof(searchText) === "string" && searchText.length > 0)
			{
				var foundIdx = FindFileListIdxFromText(items, searchText, menu.selectedItemIdx);
				if (foundIdx < 0)
					foundIdx = FindFileListIdxFromText(items, searchText, 0);
				lastSearchFoundIdx = foundIdx;
				if (foundIdx > -1)
					SelectFileListSearchMatch(menu, foundIdx);
				else
					ShowFileListSearchMsg("Not found");
			}
			DrawFileListScreen(pTitle, pHintRIP, pHintANSI);
			continue;
		}
		if (navKey == "N")
		{
			if (lastSearchText.length > 0 && lastSearchFoundIdx > -1)
			{
				var nextIdx = FindFileListIdxFromText(items, lastSearchText, lastSearchFoundIdx + 1);
				if (nextIdx < 0)
					nextIdx = FindFileListIdxFromText(items, lastSearchText, 0);
				lastSearchFoundIdx = nextIdx;
				if (nextIdx > -1)
					SelectFileListSearchMatch(menu, nextIdx);
				else
					ShowFileListSearchMsg("Not found");
			}
			else
				ShowFileListSearchMsg("There is no previous search");
			DrawFileListScreen(pTitle, pHintRIP, pHintANSI);
			continue;
		}
		break;
	}

	return { chosenIdx: chosenIdx, lastInput: lastInput };
}

// Draws the file-list title, hint, and borders around the menu.
//
// Parameters:
//  pTitle: The screen title.
//  pHintRIP: The RIP hotkey hint.
//  pHintANSI: The ANSI hotkey hint.
function DrawFileListScreen(pTitle, pHintRIP, pHintANSI)
{
	if (gUsingRIP)
	{
		DrawRIPListHeader(pTitle, pHintRIP);
		return;
	}
	console.clear("N");
	DisplayTopScreenBorder();
	console.gotoxy(1, 2);
	console.print(CenterText("\x01n\x01h\x01c" + CP437_BEAMED_EIGHTH_NOTES + "  " + pTitle + "  " + CP437_EIGHTH_NOTE + "\x01n", console.screen_columns));
	console.gotoxy(1, 3);
	console.print(CenterText(pHintANSI, console.screen_columns));
	console.gotoxy(1, gBottomBorderRow);
	DisplayBottomScreenBorder();
}

// Asks for file-list search text.  The previous search text is offered as
// the default, matching the area chooser search prompt.
//
// Parameters:
//  pLastSearchText: The previous search text, or an empty string.
//
// Return value: The entered search text, or an empty string if cancelled.
function PromptFileListSearch(pLastSearchText)
{
	var lastSearchText = (typeof(pLastSearchText) === "string" ? pLastSearchText : "");
	if (gUsingRIP)
		return PromptFileListSearchRIP(lastSearchText);

	console.gotoxy(1, console.screen_rows);
	console.cleartoeol("\x01n");
	console.gotoxy(1, console.screen_rows);
	var promptText = "Search: ";
	console.print("\x01n\x01c" + promptText + "\x01h\x01w");
	var maxLen = console.screen_columns - promptText.length - 1;
	if (maxLen < 1)
		maxLen = 1;
	var searchText = console.getstr(lastSearchText, maxLen, K_UPPER | K_NOCRLF | K_GETSTR | K_NOSPIN | K_LINE);
	if (typeof(searchText) !== "string")
		return "";
	return searchText;
}

// Asks for RIP file-list search text on the bottom of the RIP screen.
//
// Parameters:
//  pInitial: The previous search text, or an empty string.
//
// Return value: The entered search text, or an empty string if cancelled.
function PromptFileListSearchRIP(pInitial)
{
	var maxLen = 40;
	var text = (typeof(pInitial) === "string" ? pInitial : "");
	if (text.length > maxLen)
		text = text.substr(0, maxLen);

	function redrawSearchPrompt()
	{
		var shown = FitRIPTextToWidth("Search: " + text + "_", RIP_FONT_DEFAULT, 1, 620);
		var rip = RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
		rip += RIPBarNumeric(0, gRIP.BOTTOM_BAR_Y - 18, gRIP.SCREEN_W - 1, gRIP.BOTTOM_BAR_Y - 1);
		rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
		rip += RIPColorNumeric(RIP_COLOR_WHITE);
		rip += RIPTextXYNumeric(8, gRIP.BOTTOM_BAR_Y - 14, shown);
		if (typeof(RIPGotoXYNumeric) === "function")
			rip += RIPGotoXYNumeric(0, 0);
		SendRIP(rip + RIPNoMore());
	}

	redrawSearchPrompt();
	while (bbs.online && !js.terminated)
	{
		var key = console.getkey(K_NOCRLF | K_NOECHO | K_NOSPIN);
		if (key == "\r" || key == "\n")
			return text;
		if (key == KEY_ESC || key == "\x1b")
			return "";
		if (key == "\x08" || key == "\x7f")
		{
			if (text.length > 0)
				text = text.substr(0, text.length - 1);
			redrawSearchPrompt();
			continue;
		}
		if (typeof(key) === "string" && key.length == 1 && key.charCodeAt(0) >= 32 && text.length < maxLen)
		{
			text += key.toUpperCase();
			redrawSearchPrompt();
		}
	}
	return text;
}

// Shows a short file-list search message, then waits briefly.
//
// Parameters:
//  pMsg: The message to show.
function ShowFileListSearchMsg(pMsg)
{
	var msg = String(pMsg);
	if (gUsingRIP)
	{
		var rip = RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
		rip += RIPBarNumeric(0, gRIP.BOTTOM_BAR_Y - 18, gRIP.SCREEN_W - 1, gRIP.BOTTOM_BAR_Y - 1);
		rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
		rip += RIPColorNumeric(RIP_COLOR_YELLOW);
		rip += RIPTextXYNumeric(8, gRIP.BOTTOM_BAR_Y - 14, FitRIPTextToWidth(msg, RIP_FONT_DEFAULT, 1, 620));
		if (typeof(RIPGotoXYNumeric) === "function")
			rip += RIPGotoXYNumeric(0, 0);
		SendRIP(rip + RIPNoMore());
		mswait(1500);
		return;
	}
	console.gotoxy(1, console.screen_rows);
	console.cleartoeol("\x01n");
	console.gotoxy(1, console.screen_rows);
	console.print("\x01n\x01h\x01y" + msg + "\x01n");
	mswait(1500);
}

// Finds a file-list item whose name contains the search text.  Matching is
// case-insensitive, and the search starts at the given item index.
//
// Parameters:
//  pItems: The directory and file objects to search.
//  pSearchText: The text to look for.
//  pStartItemIdx: The item index to start at.  Defaults to 0.
//
// Return value: The matching item index, or -1 if no match is found.
function FindFileListIdxFromText(pItems, pSearchText, pStartItemIdx)
{
	if (pItems == null || typeof(pSearchText) !== "string")
		return -1;

	var startIdx = (typeof(pStartItemIdx) === "number" ? pStartItemIdx : 0);
	if (startIdx < 0 || startIdx > pItems.length)
		startIdx = 0;

	var searchTextUpper = pSearchText.toUpperCase();
	for (var i = startIdx; i < pItems.length; ++i)
	{
		var name = (pItems[i] != null && pItems[i].name != null ? String(pItems[i].name) : "");
		if (name.toUpperCase().indexOf(searchTextUpper) > -1)
			return i;
	}
	return -1;
}

// Moves the file-list highlight to a search match and keeps that item
// visible on the current page.
//
// Parameters:
//  pMenu: The file-list menu.
//  pIdx: The matching item index.
function SelectFileListSearchMatch(pMenu, pIdx)
{
	if (pMenu == null || typeof(pIdx) !== "number")
		return;
	if (typeof(pMenu.SetSelectedItemIdx) === "function")
		pMenu.SetSelectedItemIdx(pIdx);
	else
		pMenu.selectedItemIdx = pIdx;
	pMenu.fileListNameOffset = 0;
	pMenu.fileListScrollItemIdx = pMenu.selectedItemIdx;
}

// Shows a file-list menu.  On a RIP terminal, Left and Right are handled
// here because RIPLightbarMenu has no custom-key callback.
//
// Parameters:
//  pMenu: The file-list menu.
//  pRIP: Boolean - true when the menu is a RIPLightbarMenu.
//
// Return value: The chosen item index, or null if the user left the menu.
function GetFileListMenuVal(pMenu, pRIP, pDraw)
{
	var drawMenu = (typeof(pDraw) === "boolean" ? pDraw : true);
	if (pRIP !== true)
		return pMenu.GetVal(drawMenu);

	var originalGetKey = console.getkey;
	console.getkey = function() {
		var key = originalGetKey.apply(console, arguments);
		if (key == KEY_LEFT || key == KEY_RIGHT)
		{
			ScrollSelectedFileListName(pMenu, key == KEY_RIGHT ? 1 : -1);
			return "";
		}
		return key;
	};
	try
	{
		return pMenu.GetVal();
	}
	finally
	{
		console.getkey = originalGetKey;
	}
}

// Lists the playable files and nested folders in one library directory.
// Filename matching is case-insensitive.  The returned objects keep the
// real on-disk names.  A subdirectory, including a soft link to a
// directory, is included only when it contains at least one playable
// file, either in that folder or in a folder below it.
//
// Parameters:
//  pLibrary: The library object whose format list and sorting should be
//            used.
//  pDir: The directory to list.  If this is empty, the library directory
//        is used.
//
// Return value: An array of directory and file objects.  Directory objects
//               have isDir true.  File objects have name, path, type,
//               size, and time properties.
function ListLibraryDirContents(pLibrary, pDir)
{
	var items = [];
	if (pLibrary == null)
		return items;

	if (pLibrary.dir == null || String(pLibrary.dir).length == 0)
		pLibrary.dir = GetLibraryDir(pLibrary.name);
	var listDir = (typeof(pDir) === "string" && pDir.length > 0 ? pDir : pLibrary.dir);
	listDir = backslash(StripTrailingSlash(listDir));
	if (!file_isdir(listDir) && !file_isdir(StripTrailingSlash(listDir)))
		return items;
	if (!SameBrowseDir(listDir, pLibrary.dir) && !PathIsInsideDir(listDir, pLibrary.dir))
		return items;

	var dirs = [];
	var files = [];
	// directory() returns an array of path/filenames.  Use "*" so the glob is
	// not limited by extension case, then keep the real names directory()
	// returned for display and playback.
	var entries = ListDirectory(listDir + "*");
	for (var i = 0; i < entries.length; ++i)
	{
		var fullPath = entries[i];
		var cleanPath = StripTrailingSlash(fullPath);
		var name = file_getname(cleanPath);
		if (name == "." || name == "..")
			continue;
		if (EntryIsDirectory(fullPath))
		{
			if (!PathIsInsideDir(cleanPath, pLibrary.dir))
				continue;
			if (!DirectoryHasPlayableFiles(cleanPath, pLibrary))
				continue;
			dirs.push({
				isDir: true,
				name: name,
				path: backslash(cleanPath),
				type: "DIR",
				size: 0,
				time: file_date(cleanPath)
			});
			continue;
		}
		if (!FileIsPlayableInLibrary(fullPath, pLibrary))
			continue;
		files.push({
			isDir: false,
			name: name,
			path: fullPath,
			type: ClassifyFile(name),
			size: file_size(fullPath),
			time: file_date(fullPath)
		});
	}

	SortLibraryDirs(dirs);
	SortLibraryFiles(files, pLibrary.sorting);
	if (pLibrary.maxNumFiles > 0 && files.length > pLibrary.maxNumFiles)
		files = files.slice(0, pLibrary.maxNumFiles);
	return dirs.concat(files);
}

// Lists the playable files in a library's first directory.  Nested folders
// are listed by ListLibraryDirContents().
//
// Parameters:
//  pLibrary: The library object whose directory should be listed.
//
// Return value: An array of file objects with name, path, type, size, and
//               time properties.
function ListLibraryFiles(pLibrary)
{
	var items = ListLibraryDirContents(pLibrary, pLibrary != null ? pLibrary.dir : "");
	var files = [];
	for (var i = 0; i < items.length; ++i)
	{
		if (!items[i].isDir)
			files.push(items[i]);
	}
	return files;
}

// Returns whether a library contains at least one audio file this terminal
// can play, including files in nested folders.  Filename matching is
// case-insensitive.
//
// Parameters:
//  pLibrary: The library object to check.
//
// Return value: Boolean - true if the library has a playable file.
function LibraryHasPlayableFiles(pLibrary)
{
	if (pLibrary == null)
		return false;

	pLibrary.dir = GetLibraryDir(pLibrary.name);
	if (!file_isdir(pLibrary.dir))
		return false;

	return DirectoryHasPlayableFiles(pLibrary.dir, pLibrary);
}

// Returns whether a directory, or a folder below it, contains at least one
// playable audio file for a library.
//
// Parameters:
//  pDir: The directory to search.
//  pLibrary: The library object whose format list should be used.
//  pVisited: Optional object of already-searched real paths, used to avoid
//            following a folder loop.
//  pDepth: Optional current search depth.
//
// Return value: Boolean - true if a playable file was found.
function DirectoryHasPlayableFiles(pDir, pLibrary, pVisited, pDepth)
{
	var depth = (typeof(pDepth) === "number" ? pDepth : 0);
	if (depth > 32 || pLibrary == null)
		return false;

	var dir = backslash(StripTrailingSlash(pDir));
	if (!file_isdir(dir) && !file_isdir(StripTrailingSlash(dir)))
		return false;
	if (!SameBrowseDir(dir, pLibrary.dir) && !PathIsInsideDir(dir, pLibrary.dir))
		return false;

	var visited = pVisited;
	if (visited == null)
		visited = {};
	var visitKey = AbsoluteLocalPath(StripTrailingSlash(dir));
	if (visitKey.length == 0)
		visitKey = StripTrailingSlash(dir);
	if (visited[visitKey] === true)
		return false;
	visited[visitKey] = true;

	var entries = ListDirectory(dir + "*");
	for (var i = 0; i < entries.length; ++i)
	{
		var fullPath = entries[i];
		var cleanPath = StripTrailingSlash(fullPath);
		var name = file_getname(cleanPath);
		if (name == "." || name == "..")
			continue;
		if (EntryIsDirectory(fullPath))
		{
			if (DirectoryHasPlayableFiles(cleanPath, pLibrary, visited, depth + 1))
				return true;
			continue;
		}
		if (FileIsPlayableInLibrary(fullPath, pLibrary))
			return true;
	}
	return false;
}

// Returns whether a directory() entry is a folder.  A soft link is treated
// as a folder when the link target is a directory.
//
// Parameters:
//  pPath: The path returned by directory().
//
// Return value: Boolean - true if the entry is a directory.
function EntryIsDirectory(pPath)
{
	var cleanPath = StripTrailingSlash(pPath);
	if (file_isdir(pPath) || file_isdir(cleanPath))
		return true;
	if (typeof(file_islink) === "function" && file_islink(cleanPath))
	{
		if (typeof(file_realpath) === "function")
		{
			var real = file_realpath(cleanPath);
			if (typeof(real) === "string" && real.length > 0 && file_isdir(real))
				return true;
		}
		return file_isdir(cleanPath + "/");
	}
	return false;
}

// Sorts subdirectory entries by folder name, without regard to case.
//
// Parameters:
//  pDirs: The array of directory objects to sort.
function SortLibraryDirs(pDirs)
{
	pDirs.sort(function(a, b) {
		var an = String(a.name).toUpperCase();
		var bn = String(b.name).toUpperCase();
		if (an < bn)
			return -1;
		if (an > bn)
			return 1;
		return 0;
	});
}

// Returns an absolute path without resolving soft links.  Browse paths
// keep the library folder names, including a soft link's own name.
//
// Parameters:
//  pPath: The path to convert.
//
// Return value: The absolute logical path, or an empty string if pPath is
//               empty.
function LogicalLocalPath(pPath)
{
	var path = String(pPath);
	if (path.length == 0)
		return "";
	if (typeof(fullpath) === "function")
	{
		var abs = fullpath(path);
		if (typeof(abs) === "string" && abs.length > 0)
			path = abs;
	}
	return path;
}

// Returns whether two directory paths name the same folder.  Soft links
// are compared by the path used to reach them, not by the link target.
//
// Parameters:
//  pDirA: The first directory path.
//  pDirB: The second directory path.
//
// Return value: Boolean - true if the paths name the same folder.
function SameBrowseDir(pDirA, pDirB)
{
	var a = LogicalLocalPath(StripTrailingSlash(pDirA));
	var b = LogicalLocalPath(StripTrailingSlash(pDirB));
	if (a.length == 0)
		a = StripTrailingSlash(pDirA);
	if (b.length == 0)
		b = StripTrailingSlash(pDirB);
	a = String(a).replace(/\\/g, "/");
	b = String(b).replace(/\\/g, "/");
	return (a == b);
}

// Returns whether a path is inside a library directory.  A soft link
// under the library is treated as inside that library, even when the
// link target is stored somewhere else.
//
// Parameters:
//  pPath: The path to check.
//  pRootDir: The library directory.
//
// Return value: Boolean - true if pPath is the library directory or a
//               folder or file under it.
function PathIsInsideDir(pPath, pRootDir)
{
	var path = LogicalLocalPath(StripTrailingSlash(pPath));
	var root = LogicalLocalPath(StripTrailingSlash(pRootDir));
	if (path.length == 0)
		path = StripTrailingSlash(pPath);
	if (root.length == 0)
		root = StripTrailingSlash(pRootDir);
	path = String(path).replace(/\\/g, "/");
	root = String(root).replace(/\\/g, "/");
	if (path == root)
		return true;
	if (root.length == 0)
		return false;
	if (root.charAt(root.length - 1) != "/")
		root += "/";
	return (path.indexOf(root) == 0);
}

// Returns the parent directory of a browse path, staying inside the
// library's first directory.
//
// Parameters:
//  pDir: The current browse directory.
//  pHomeDir: The library's first directory.
//
// Return value: The parent directory path, ending with a slash.
function ParentBrowseDir(pDir, pHomeDir)
{
	if (SameBrowseDir(pDir, pHomeDir))
		return backslash(StripTrailingSlash(pHomeDir));
	var path = StripTrailingSlash(pDir).replace(/\\/g, "/");
	var slash = path.lastIndexOf("/");
	if (slash < 0)
		return backslash(StripTrailingSlash(pHomeDir));
	var parent = path.substr(0, slash);
	if (parent.length == 0)
		return backslash(StripTrailingSlash(pHomeDir));
	if (!SameBrowseDir(parent, pHomeDir) && !PathIsInsideDir(parent, pHomeDir))
		return backslash(StripTrailingSlash(pHomeDir));
	return backslash(parent);
}

// Returns the nested folder path below a library's first directory.
//
// Parameters:
//  pBrowseDir: The directory currently being listed.
//  pHomeDir: The library's first directory.
//
// Return value: The relative folder path, or an empty string at the
//               library's first directory.
function RelativeBrowsePath(pBrowseDir, pHomeDir)
{
	if (SameBrowseDir(pBrowseDir, pHomeDir))
		return "";
	var browse = LogicalLocalPath(StripTrailingSlash(pBrowseDir));
	var home = LogicalLocalPath(StripTrailingSlash(pHomeDir));
	if (browse.length == 0)
		browse = StripTrailingSlash(pBrowseDir);
	if (home.length == 0)
		home = StripTrailingSlash(pHomeDir);
	browse = String(browse).replace(/\\/g, "/");
	home = String(home).replace(/\\/g, "/");
	if (home.length > 0 && home.charAt(home.length - 1) != "/")
		home += "/";
	if (browse.indexOf(home) == 0)
		return browse.substr(home.length);
	return file_getname(StripTrailingSlash(pBrowseDir));
}

// Returns whether a listed path is a playable audio file for a library.
// The file must be a regular file, its extension must be configured for
// that library, and this terminal must be able to play that format.  An
// M3U playlist is playable only when it contains at least one track this
// terminal can play.
//
// Parameters:
//  pFullPath: The path returned by directory().
//  pLibrary: The library object whose format list should be used.
//
// Return value: Boolean - true if the file can be shown and played.
function FileIsPlayableInLibrary(pFullPath, pLibrary)
{
	if (file_isdir(pFullPath))
		return false;

	var name = file_getname(pFullPath);
	if (!IsConfiguredAudioFormat(name, pLibrary))
		return false;
	var type = ClassifyFile(name);
	if (type == "")
		return false;
	if (!CanPlayType(type))
		return false;
	if (type == FILE_TYPE_M3U && ParseM3U(pFullPath, pLibrary).length == 0)
		return false;
	return true;
}

// Sorts a library file list in place.
//
// Parameters:
//  pFiles: The array of file objects to sort.
//  pSorting: "alpha" sorts by filename.  "time" sorts by timestamp, newest
//            first.  Any other value leaves the current order unchanged.
function SortLibraryFiles(pFiles, pSorting)
{
	if (pSorting == "alpha")
	{
		pFiles.sort(function(a, b) {
			var an = a.name.toUpperCase();
			var bn = b.name.toUpperCase();
			if (an < bn)
				return -1;
			if (an > bn)
				return 1;
			return 0;
		});
	}
	else if (pSorting == "time")
	{
		pFiles.sort(function(a, b) {
			if (a.time > b.time)
				return -1;
			if (a.time < b.time)
				return 1;
			var an = a.name.toUpperCase();
			var bn = b.name.toUpperCase();
			if (an < bn)
				return -1;
			if (an > bn)
				return 1;
			return 0;
		});
	}
}

// Returns the playback type for a filename based on its extension.
//
// Parameters:
//  pName: The filename to classify.
//
// Return value: FILE_TYPE_MIDI, FILE_TYPE_MOD, FILE_TYPE_M3U, FILE_TYPE_PCM,
//               or an empty string if the extension is not recognized.
function ClassifyFile(pName)
{
	var ext = String(file_getext(pName)).toLowerCase();
	if (ext == ".mid" || ext == ".midi" || ext == ".rmi" || ext == ".kar")
		return FILE_TYPE_MIDI;
	if (ext == ".mod" || ext == ".s3m" || ext == ".xm" || ext == ".it" || ext == ".mtm" || ext == ".669")
		return FILE_TYPE_MOD;
	if (ext == ".m3u" || ext == ".m3u8")
		return FILE_TYPE_M3U;
	if (ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".oga" || ext == ".flac" || ext == ".aiff" || ext == ".aif" || ext == ".au" || ext == ".voc")
		return FILE_TYPE_PCM;
	return "";
}

// Returns whether the current terminal can play a file type.
//
// Parameters:
//  pType: The file type returned by ClassifyFile().
//
// Return value: Boolean - true if the terminal reported support for that
//               type.
function CanPlayType(pType)
{
	if (pType == FILE_TYPE_MIDI)
		return gAudioCaps.midi;
	if (pType == FILE_TYPE_MOD)
		return gAudioCaps.module;
	if (pType == FILE_TYPE_M3U)
		return (gAudioCaps.midi || gAudioCaps.module || gAudioCaps.libsndfile);
	if (pType == FILE_TYPE_PCM)
		return gAudioCaps.libsndfile;
	return false;
}

// Builds a readable list of the audio types the terminal can play.
//
// Return value: A text list such as "MIDI, tracker modules, and PCM audio",
//               or "none".
function SupportedTypeListText()
{
	var types = [];
	if (gAudioCaps.midi)
		types.push("MIDI");
	if (gAudioCaps.module)
		types.push("tracker modules");
	if (gAudioCaps.libsndfile)
		types.push("PCM audio");
	if (types.length == 0)
		return "none";
	if (types.length == 1)
		return types[0];
	if (types.length == 2)
		return types[0] + " and " + types[1];
	return types[0] + ", " + types[1] + ", and " + types[2];
}

// Plays the selected file.  An M3U playlist is parsed and each remaining
// track is played in order.  After a file or playlist finishes, the
// playback screen stays up until the user presses Q or ESC.
//
// Parameters:
//  pFile: The selected file object.
function PlayChosenFile(pFile)
{
	if (!CanPlayType(pFile.type))
	{
		ShowPlayError("This terminal cannot play " + pFile.type + " files.");
		return;
	}
	if (pFile.type == FILE_TYPE_M3U)
	{
		var playlist = ParseM3U(pFile.path, gCurrentLibrary);
		if (playlist.length == 0)
		{
			ShowPlayError("That playlist has no playable MIDI or module files.");
			return;
		}
		var lastPlayed = null;
		var lastTrackNum = 0;
		var result = "done";
		for (var i = 0; i < playlist.length; ++i)
		{
			result = PlayOneTrack(playlist[i], pFile.name, i + 1, playlist.length);
			if (result == "played" || result == "stop")
			{
				lastPlayed = playlist[i];
				lastTrackNum = i + 1;
			}
			if (result == "stop")
				break;
		}
		if (result != "stop" && lastPlayed != null)
			WaitForPlaybackExit(lastPlayed, pFile.name, lastTrackNum, playlist.length, "FINISHED");
		return;
	}
	if (PlayOneTrack(pFile, "", 1, 1) == "played")
		WaitForPlaybackExit(pFile, "", 1, 1, "FINISHED");
}

// Reads an M3U or M3U8 playlist and returns the playable tracks.
//
// Parameters:
//  pPlaylistPath: The playlist path.
//  pLibrary: Optional library object whose format list should be used.
//
// Return value: An array of track objects.  Entries that cannot be played
//               are skipped.
function ParseM3U(pPlaylistPath, pLibrary)
{
	var tracks = [];
	var f = new File(pPlaylistPath);
	if (!f.open("r"))
		return tracks;
	var playlistDir = backslash(pPlaylistPath.replace(/[\/\\][^\/\\]*$/, ""));
	while (!f.eof)
	{
		var line = f.readln(512);
		if (line == null)
			break;
		line = String(line).replace(/^\s+|\s+$/g, "");
		if (line.length == 0 || line.charAt(0) == "#")
			continue;
		if (/^[a-z]+:\/\//i.test(line))
			continue;
		line = line.replace(/\\/g, "/");
		if (line.indexOf("..") >= 0)
			continue;
		var requestedPath = (line.charAt(0) == "/" ? line : playlistDir + line);
		var fullPath = FindFileByDirectoryListing(requestedPath);
		if (fullPath == "" || file_isdir(fullPath))
			continue;
		var realName = file_getname(fullPath);
		var type = ClassifyFile(realName);
		if (!IsConfiguredAudioFormat(realName, pLibrary) || type == "" || type == FILE_TYPE_M3U || !CanPlayType(type))
			continue;
		tracks.push({
			name: realName,
			path: fullPath,
			type: type,
			size: file_size(fullPath),
			time: file_date(fullPath)
		});
	}
	f.close();
	return tracks;
}

// Plays one track and animates the equalizer until the track ends or the
// user presses Q or ESC.
//
// Parameters:
//  pFile: The track object to play.
//  pPlaylistName: The playlist filename, or an empty string for a single
//                 file.
//  pTrackNum: The 1-based track number when a playlist is playing.
//  pTrackCount: The number of tracks in the playlist.
//
// Return value: "played" if the track finished, "stop" if the user stopped
//               playback, or "error" if the track could not be started.
function PlayOneTrack(pFile, pPlaylistName, pTrackNum, pTrackCount)
{
	var realPath = FindFileByDirectoryListing(pFile.path);
	if (realPath == "")
		realPath = pFile.path;
	if (!file_exists(realPath))
	{
		ShowPlayError("Unable to find " + pFile.name + " on disk.");
		return "error";
	}
	pFile.path = realPath;
	pFile.name = file_getname(realPath);
	pFile.size = file_size(realPath);
	pFile.time = file_date(realPath);

	if (pFile.size <= 0 || pFile.size > MAX_FILE_BYTES)
	{
		ShowPlayError("That file is empty or too large to send to the terminal.");
		return "error";
	}

	DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, "Sending file...");
	var cacheName = CacheNameForFile(pFile);
	if (!UploadToCache(pFile.path, cacheName))
	{
		ShowPlayError("Unable to send " + pFile.name + " to the terminal cache.");
		return "error";
	}

	StopAllPlayback();
	if (!StartPlayback(pFile, cacheName))
	{
		ShowPlayError("The terminal did not start playback for " + pFile.name + ".");
		return "error";
	}

	var chan = PlaybackChannel(pFile.type);
	DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, "Starting...");
	if (!WaitForPlaybackStart(chan, 3000))
	{
		StopAllPlayback();
		ShowPlayError(PlaybackStartError(pFile));
		return "error";
	}

	return AnimateWhilePlaying(pFile, cacheName, pPlaylistName, pTrackNum, pTrackCount);
}

// Builds the error message used when the terminal does not start a track.
//
// Parameters:
//  pFile: The track object that failed to start.
//
// Return value: The error message text.
function PlaybackStartError(pFile)
{
	if (pFile.type == FILE_TYPE_MOD && !gAudioCaps.module)
		return "This terminal did not start " + pFile.name + ". Tracker-module playback is unavailable.";
	if (pFile.type == FILE_TYPE_MIDI && !gAudioCaps.midi)
		return "This terminal did not start " + pFile.name + ". MIDI playback is unavailable.";
	return "The terminal did not start playback for " + pFile.name + ".";
}

// QueueMIDI and QueueModule are silent when the terminal rejects the file.
// This waits until the playback channel reports busy before treating the
// track as playing.
//
// Parameters:
//  pChannel: The SyncTERM audio channel to query.
//  pTimeoutMs: Optional timeout in milliseconds.  Defaults to 3000.
//
// Return value: Boolean - true if the channel reported busy before the
//               timeout.
function WaitForPlaybackStart(pChannel, pTimeoutMs)
{
	var timeoutMs = (typeof(pTimeoutMs) === "number" ? pTimeoutMs : 3000);
	var deadline = system.timer + (timeoutMs / 1000);
	var leftover = "";
	var oldPassthru = console.ctrlkey_passthru;
	console.ctrlkey_passthru = -1;
	console.write("\x1b[=7;" + pChannel + "n");
	while (system.timer < deadline && bbs.online && !js.terminated)
	{
		var keyInfo = ReadPlayInput(100, leftover, pChannel);
		leftover = keyInfo.leftover;
		if (keyInfo.busy)
		{
			console.ctrlkey_passthru = oldPassthru;
			return true;
		}
		if (keyInfo.quit)
			break;
		console.write("\x1b[=7;" + pChannel + "n");
	}
	console.ctrlkey_passthru = oldPassthru;
	return false;
}

// Builds a flat SyncTERM cache filename for a local audio file.
//
// Parameters:
//  pFile: The file object whose name should be used.
//
// Return value: A cache filename that starts with "mp_".
function CacheNameForFile(pFile)
{
	// SyncTERM cache listings return the basename only, and QueueMIDI opens
	// the cache file by this exact name.  Keep the name flat and filesystem-safe.
	var safe = String(pFile.name).replace(/[^A-Za-z0-9._-]/g, "_");
	if (safe.length == 0)
		safe = "track.bin";
	return "mp_" + safe;
}

// Converts a local path to an absolute path when Synchronet can do so.
// Soft links are resolved so playback can open the real file.
//
// Parameters:
//  pPath: The local path to convert.
//
// Return value: The absolute path, or an empty string if pPath is empty.
function AbsoluteLocalPath(pPath)
{
	var path = String(pPath);
	if (path.length == 0)
		return "";
	if (typeof(fullpath) === "function")
	{
		var abs = fullpath(path);
		if (typeof(abs) === "string" && abs.length > 0)
			path = abs;
	}
	if (typeof(file_realpath) === "function")
	{
		var real = file_realpath(path);
		if (typeof(real) === "string" && real.length > 0)
			path = real;
	}
	return path;
}

// Sends a local file to the SyncTERM cache if it is not already there.
//
// Parameters:
//  pPath: The local file path.
//  pCacheName: The cache filename to use.
//
// Return value: Boolean - true if the file is available in the cache.
function UploadToCache(pPath, pCacheName)
{
	if (gSyncTERMCache == null || !gSyncTERMCache.supported)
		return false;

	var realPath = FindFileByDirectoryListing(pPath);
	if (realPath == "")
		realPath = pPath;
	realPath = AbsoluteLocalPath(realPath);
	if (realPath == "" || !file_exists(realPath))
		return false;
	if (gUploadedCacheNames[pCacheName] === true)
		return true;

	var ok = StoreFileInTerminalCache(realPath, pCacheName);
	if (ok)
		gUploadedCacheNames[pCacheName] = true;
	return ok;
}

// Reads one SyncTERM APC reply.  inkey() can return more than one
// character, so this walks the returned string instead of assuming a
// single byte.
//
// Parameters:
//  pTimeout: Optional timeout in milliseconds.  Defaults to 5000.
//
// Return value: The APC payload string, or null if the reply timed out or
//               was incomplete.
function ReadSyncTERMCacheAPC(pTimeout)
{
	var timeoutMs = (typeof(pTimeout) === "number" ? pTimeout : 5000);
	var ret = "";
	var state = 0;
	var oldpt = console.ctrlkey_passthru;
	var started = system.timer;
	console.ctrlkey_passthru = -1;

	while (((system.timer - started) * 1000) < timeoutMs)
	{
		var chunk = console.inkey(K_NUL, 250);
		if (chunk == null || chunk === "")
			continue;
		chunk = String(chunk);
		for (var i = 0; i < chunk.length; ++i)
		{
			var ch = chunk.charAt(i);
			if (state == 0)
			{
				if (ch == "\x1b")
					state = 1;
			}
			else if (state == 1)
				state = (ch == "_" ? 2 : 0);
			else if (state == 2)
			{
				if (ch == "\x1b")
					state = 3;
				else
					ret += ch;
			}
			else
			{
				console.ctrlkey_passthru = oldpt;
				if (ch == "\\")
					return ret;
				return null;
			}
		}
	}

	console.ctrlkey_passthru = oldpt;
	return null;
}

// Asks SyncTERM for a cache listing that matches a filename pattern.
//
// Parameters:
//  pPattern: The cache filename or pattern to list.
//
// Return value: The cache listing text, or null if no reply was received.
function ListTerminalCache(pPattern)
{
	if (typeof(console.clearkeybuffer) === "function")
		console.clearkeybuffer();
	console.write("\x1b_SyncTERM:C;L;" + pPattern + "\x1b\\");
	return ReadSyncTERMCacheAPC(5000);
}

// Returns whether a cache listing contains a filename, and optionally a
// matching MD5 hash.
//
// Parameters:
//  pListing: The cache listing text, or null.
//  pCacheName: The cache filename to find.
//  pHash: Optional 32-character MD5 hash.  If this is not a 32-character
//         string, only the filename is checked.
//
// Return value: Boolean - true if the listing contains the file.
function CacheListingHasFile(pListing, pCacheName, pHash)
{
	if (pListing == null)
		return false;
	var listing = String(pListing);
	var baseName = file_getname(pCacheName);
	var markers = ["\n" + pCacheName + "\t", "\n" + baseName + "\t"];
	for (var i = 0; i < markers.length; ++i)
	{
		var idx = listing.indexOf(markers[i]);
		if (idx < 0)
			continue;
		if (typeof(pHash) !== "string" || pHash.length != 32)
			return true;
		idx += markers[i].length;
		if (listing.substr(idx, 32).toLowerCase() == pHash.toLowerCase())
			return true;
	}
	return false;
}

// Uploads a local file to the SyncTERM cache with the C;S APC.
//
// Parameters:
//  pPath: The local file path.
//  pCacheName: The cache filename to store.
//
// Return value: Boolean - true if the file was already cached or the store
//               completed.
function StoreFileInTerminalCache(pPath, pCacheName)
{
	var f = new File(pPath);
	if (!f.open("rb", true))
		return false;

	var hash = f.md5_hex;
	if (typeof(hash) !== "string" || hash.length != 32)
	{
		f.close();
		return false;
	}

	var listing = ListTerminalCache(pCacheName);
	if (CacheListingHasFile(listing, pCacheName, hash))
	{
		f.close();
		return true;
	}

	f.base64 = true;
	console.write("\x1b_SyncTERM:C;S;" + pCacheName + ";");
	while (!js.terminated && bbs.online)
	{
		var space = console.output_buffer_space;
		var rdlen = 768;
		if (typeof(space) === "number")
		{
			if (space < 4)
			{
				mswait(1);
				continue;
			}
			rdlen = parseInt(space / 4, 10) * 3;
			if (rdlen < 3)
				rdlen = 3;
		}
		var buf = f.read(rdlen);
		if (buf == null || buf.length == 0)
			break;
		console.write(buf);
	}
	console.write("\x1b\\");
	f.close();

	// A missing list reply does not mean the store failed.  QueueMIDI can
	// still open the cached file by name after the APC store completes.
	listing = ListTerminalCache(pCacheName);
	if (listing == null)
		return true;
	return CacheListingHasFile(listing, pCacheName, hash) || CacheListingHasFile(listing, pCacheName);
}

// Quotes a path for a Unix shell command.
//
// Parameters:
//  pText: The text to quote.
//
// Return value: The single-quoted shell argument.
function ShellQuote(pText)
{
	return "'" + String(pText).replace(/'/g, "'\\''") + "'";
}

// Runs a command and returns its standard output.
//
// Parameters:
//  pCmd: The shell command to run.
//
// Return value: The command output as a string, or an empty string.
function CaptureCommandOutput(pCmd)
{
	if (typeof(system.popen) !== "function")
		return "";
	var out = system.popen(pCmd);
	if (out == null)
		return "";
	if (typeof(out) === "string")
		return out;
	if (typeof(out.join) === "function")
		return out.join("");
	var text = "";
	if (typeof(out.read) === "function")
	{
		text = out.read();
		if (typeof(out.close) === "function")
			out.close();
	}
	return (text == null ? "" : String(text));
}

// Trims an executable path from the configuration file.
//
// Parameters:
//  pPath: The configured path, or null if the setting is missing.
//
// Return value: The trimmed path, or an empty string if the setting is blank.
function NormalizeExecutablePath(pPath)
{
	if (pPath == null)
		return "";
	return String(pPath).replace(/^\s+|\s+$/g, "");
}

// Returns a configured executable path when that setting is not blank and
// the file exists.
//
// Parameters:
//  pPath: The configured executable path.
//
// Return value: The usable executable path, or an empty string.
function UsableExecutablePath(pPath)
{
	var path = NormalizeExecutablePath(pPath);
	if (path.length == 0 || !file_exists(path))
		return "";
	return path;
}

// Returns the configured ffmpeg path when that tool is enabled.
//
// Return value: The ffmpeg path, or an empty string if ffmpeg support is
//               disabled.
function GetConfiguredFFmpegPath()
{
	if (gSettings == null)
		return "";
	return UsableExecutablePath(gSettings.ffmpeg);
}

// Returns the configured ffprobe path when that tool is enabled.
//
// Return value: The ffprobe path, or an empty string if ffprobe support is
//               disabled.
function GetConfiguredFFprobePath()
{
	if (gSettings == null)
		return "";
	return UsableExecutablePath(gSettings.ffprobe);
}

// Returns whether the door can move playback of a file to a later or
// earlier time.  MIDI files and uncompressed WAV files can be seeked
// without an external tool.  Other formats need the configured ffmpeg
// executable.
//
// Parameters:
//  pFile: The track object.
//
// Return value: Boolean - true if forward or backward navigation is
//               available for this file.
function CanSeekFile(pFile)
{
	if (pFile == null)
		return false;
	if (pFile.type == FILE_TYPE_MIDI)
		return true;
	if (GetConfiguredFFmpegPath() != "")
		return true;
	return String(file_getext(pFile.name)).toLowerCase() == ".wav";
}

// Reads a local file as a binary string.
//
// Parameters:
//  pPath: The local file path.
//
// Return value: The file contents, or null if the file could not be read.
function ReadBinaryFile(pPath)
{
	var path = AbsoluteLocalPath(pPath);
	if (path == "" || !file_exists(path))
		return null;
	var f = new File(path);
	if (!f.open("rb", true))
		return null;
	var data = f.read(f.length);
	f.close();
	return (data == null ? null : data);
}

// Writes a binary string to a local file.
//
// Parameters:
//  pPath: The local file path.
//  pData: The binary string to write.
//
// Return value: Boolean - true if the file was written.
function WriteBinaryFile(pPath, pData)
{
	var f = new File(pPath);
	if (!f.open("wb", true))
		return false;
	f.write(pData);
	f.close();
	return file_exists(pPath);
}

// Builds a temporary path for a seeked playback file.
//
// Parameters:
//  pExt: The filename extension, without a leading dot.
//
// Return value: The temporary file path.
function SeekTempPath(pExt)
{
	var dir = "/tmp";
	if (typeof(system.temp_dir) === "string" && system.temp_dir.length > 0)
		dir = system.temp_dir;
	if (dir.charAt(dir.length - 1) != "/" && dir.charAt(dir.length - 1) != "\\")
		dir += "/";
	return dir + "dd_audio_seek." + pExt;
}

// Reads a big-endian 16-bit value from a binary string.
//
// Parameters:
//  pData: The binary string.
//  pOffset: The byte offset.
//
// Return value: The unsigned 16-bit value.
function ReadU16BE(pData, pOffset)
{
	return ((pData.charCodeAt(pOffset) & 0xff) << 8) | (pData.charCodeAt(pOffset + 1) & 0xff);
}

// Reads a big-endian 32-bit value from a binary string.
//
// Parameters:
//  pData: The binary string.
//  pOffset: The byte offset.
//
// Return value: The unsigned 32-bit value.
function ReadU32BE(pData, pOffset)
{
	return ((pData.charCodeAt(pOffset) & 0xff) * 16777216)
		+ ((pData.charCodeAt(pOffset + 1) & 0xff) << 16)
		+ ((pData.charCodeAt(pOffset + 2) & 0xff) << 8)
		+ (pData.charCodeAt(pOffset + 3) & 0xff);
}

// Reads a little-endian 16-bit value from a binary string.
//
// Parameters:
//  pData: The binary string.
//  pOffset: The byte offset.
//
// Return value: The unsigned 16-bit value.
function ReadU16LE(pData, pOffset)
{
	return (pData.charCodeAt(pOffset) & 0xff) | ((pData.charCodeAt(pOffset + 1) & 0xff) << 8);
}

// Reads a little-endian 32-bit value from a binary string.
//
// Parameters:
//  pData: The binary string.
//  pOffset: The byte offset.
//
// Return value: The unsigned 32-bit value.
function ReadU32LE(pData, pOffset)
{
	return (pData.charCodeAt(pOffset) & 0xff)
		+ ((pData.charCodeAt(pOffset + 1) & 0xff) << 8)
		+ ((pData.charCodeAt(pOffset + 2) & 0xff) << 16)
		+ ((pData.charCodeAt(pOffset + 3) & 0xff) * 16777216);
}

// Appends a 16-bit big-endian value to a byte array.
//
// Parameters:
//  pBytes: The byte array to update.
//  pValue: The value to append.
function PushU16BE(pBytes, pValue)
{
	pBytes.push((pValue >> 8) & 0xff);
	pBytes.push(pValue & 0xff);
}

// Appends a 32-bit big-endian value to a byte array.
//
// Parameters:
//  pBytes: The byte array to update.
//  pValue: The value to append.
function PushU32BE(pBytes, pValue)
{
	pBytes.push((pValue >>> 24) & 0xff);
	pBytes.push((pValue >>> 16) & 0xff);
	pBytes.push((pValue >>> 8) & 0xff);
	pBytes.push(pValue & 0xff);
}

// Appends a MIDI variable-length quantity to a byte array.
//
// Parameters:
//  pBytes: The byte array to update.
//  pValue: The value to append.
function PushVLQ(pBytes, pValue)
{
	var value = pValue >>> 0;
	var stack = [value & 0x7f];
	value >>= 7;
	while (value > 0)
	{
		stack.push((value & 0x7f) | 0x80);
		value >>= 7;
	}
	for (var i = stack.length - 1; i >= 0; --i)
		pBytes.push(stack[i]);
}

// Converts a byte array to a binary string.
//
// Parameters:
//  pBytes: The byte array.
//
// Return value: The binary string.
function BytesToBinaryString(pBytes)
{
	var text = "";
	for (var i = 0; i < pBytes.length; i += 512)
	{
		var chunk = pBytes.slice(i, i + 512);
		text += String.fromCharCode.apply(null, chunk);
	}
	return text;
}

// Returns the Standard MIDI File payload inside a MIDI or RMID file.
//
// Parameters:
//  pData: The file contents as a binary string.
//
// Return value: The SMF binary string, or null if the file is not MIDI.
function ExtractSMFData(pData)
{
	if (pData == null || pData.length < 14)
		return null;
	if (pData.substr(0, 4) == "MThd")
		return pData;
	if (pData.substr(0, 4) != "RIFF" || pData.substr(8, 4) != "RMID")
		return null;
	var offset = 12;
	while (offset + 8 <= pData.length)
	{
		var chunkId = pData.substr(offset, 4);
		var chunkSize = ReadU32LE(pData, offset + 4);
		var dataAt = offset + 8;
		if (chunkId == "data" && dataAt + chunkSize <= pData.length)
			return pData.substr(dataAt, chunkSize);
		offset = dataAt + chunkSize + (chunkSize & 1);
	}
	return null;
}

// Reads one MIDI variable-length quantity.
//
// Parameters:
//  pData: The SMF binary string.
//  pState: An object with an offset property.  The offset is advanced.
//
// Return value: The decoded value, or -1 if the data ended early.
function ReadMIDIVlq(pData, pState)
{
	var value = 0;
	for (var i = 0; i < 4; ++i)
	{
		if (pState.offset >= pData.length)
			return -1;
		var b = pData.charCodeAt(pState.offset++) & 0xff;
		value = (value << 7) | (b & 0x7f);
		if ((b & 0x80) == 0)
			return value;
	}
	return -1;
}

// Parses a Standard MIDI File into timed events.
//
// Parameters:
//  pData: The MIDI or RMID file contents.
//
// Return value: An object with division, smpte, events, and duration, or
//               null if the file could not be parsed.
function ParseMIDIFile(pData)
{
	var smf = ExtractSMFData(pData);
	if (smf == null || smf.length < 14 || smf.substr(0, 4) != "MThd")
		return null;
	var headerLen = ReadU32BE(smf, 4);
	if (headerLen < 6 || 8 + headerLen > smf.length)
		return null;
	var trackCount = ReadU16BE(smf, 10);
	var division = ReadU16BE(smf, 12);
	var smpte = (division & 0x8000) != 0;
	var ticksPerSec = 0;
	if (smpte)
	{
		var fps = 256 - ((division >> 8) & 0xff);
		var ticksPerFrame = division & 0xff;
		if (fps <= 0 || ticksPerFrame <= 0)
			return null;
		ticksPerSec = fps * ticksPerFrame;
	}
	else if (division <= 0)
		return null;

	var events = [];
	var offset = 8 + headerLen;
	for (var track = 0; track < trackCount && offset + 8 <= smf.length; ++track)
	{
		if (smf.substr(offset, 4) != "MTrk")
			return null;
		var trackLen = ReadU32BE(smf, offset + 4);
		var trackEnd = offset + 8 + trackLen;
		if (trackEnd > smf.length)
			return null;
		var state = { offset: offset + 8 };
		var tick = 0;
		var running = 0;
		while (state.offset < trackEnd)
		{
			var delta = ReadMIDIVlq(smf, state);
			if (delta < 0)
				return null;
			tick += delta;
			if (state.offset >= trackEnd)
				break;
			var status = smf.charCodeAt(state.offset) & 0xff;
			if (status < 0x80)
			{
				if (running < 0x80)
					return null;
				status = running;
			}
			else
			{
				++state.offset;
				if (status < 0xf0)
					running = status;
			}

			if (status == 0xff)
			{
				if (state.offset >= trackEnd)
					return null;
				var metaType = smf.charCodeAt(state.offset++) & 0xff;
				var metaLen = ReadMIDIVlq(smf, state);
				if (metaLen < 0 || state.offset + metaLen > trackEnd)
					return null;
				var metaBytes = [];
				for (var m = 0; m < metaLen; ++m)
					metaBytes.push(smf.charCodeAt(state.offset++) & 0xff);
				events.push({ tick: tick, order: events.length, kind: "meta", metaType: metaType, bytes: metaBytes });
				if (metaType == 0x2f)
					break;
				continue;
			}
			if (status == 0xf0 || status == 0xf7)
			{
				var sysexLen = ReadMIDIVlq(smf, state);
				if (sysexLen < 0 || state.offset + sysexLen > trackEnd)
					return null;
				var sysexBytes = [status];
				for (var s = 0; s < sysexLen; ++s)
					sysexBytes.push(smf.charCodeAt(state.offset++) & 0xff);
				events.push({ tick: tick, order: events.length, kind: "sysex", bytes: sysexBytes });
				continue;
			}

			var cmd = status & 0xf0;
			var dataLen = (cmd == 0xc0 || cmd == 0xd0) ? 1 : 2;
			if (state.offset + dataLen > trackEnd)
				return null;
			var data1 = smf.charCodeAt(state.offset++) & 0xff;
			var data2 = (dataLen == 2 ? smf.charCodeAt(state.offset++) & 0xff : 0);
			events.push({
				tick: tick,
				order: events.length,
				kind: "midi",
				status: status,
				data1: data1,
				data2: data2
			});
		}
		offset = trackEnd;
	}

	events.sort(function(a, b) {
		if (a.tick != b.tick)
			return a.tick - b.tick;
		return a.order - b.order;
	});

	var parsed = {
		division: division,
		smpte: smpte,
		ticksPerSec: ticksPerSec,
		ticksPerQuarter: smpte ? 0 : division,
		events: events,
		duration: MIDIEventsDuration(events, smpte, ticksPerSec, division)
	};
	return parsed;
}

// Converts a MIDI tick position to seconds.
//
// Parameters:
//  pEvents: The parsed MIDI events.
//  pTick: The tick position.
//  pSmpte: Boolean - true if the file uses SMPTE timing.
//  pTicksPerSec: The SMPTE tick rate.
//  pTicksPerQuarter: The PPQN division.
//
// Return value: The time in seconds.
function MIDITickToSeconds(pEvents, pTick, pSmpte, pTicksPerSec, pTicksPerQuarter)
{
	if (pSmpte)
		return pTick / pTicksPerSec;

	var seconds = 0;
	var lastTick = 0;
	var tempo = 500000;
	for (var i = 0; i < pEvents.length; ++i)
	{
		var ev = pEvents[i];
		if (ev.tick > pTick)
			break;
		if (ev.tick > lastTick)
		{
			seconds += ((ev.tick - lastTick) * tempo) / (pTicksPerQuarter * 1000000);
			lastTick = ev.tick;
		}
		if (ev.kind == "meta" && ev.metaType == 0x51 && ev.bytes.length >= 3)
			tempo = (ev.bytes[0] << 16) | (ev.bytes[1] << 8) | ev.bytes[2];
	}
	if (pTick > lastTick)
		seconds += ((pTick - lastTick) * tempo) / (pTicksPerQuarter * 1000000);
	return seconds;
}

// Converts a time in seconds to a MIDI tick position.
//
// Parameters:
//  pEvents: The parsed MIDI events.
//  pSeconds: The time in seconds.
//  pSmpte: Boolean - true if the file uses SMPTE timing.
//  pTicksPerSec: The SMPTE tick rate.
//  pTicksPerQuarter: The PPQN division.
//
// Return value: The tick position.
function MIDISecondsToTick(pEvents, pSeconds, pSmpte, pTicksPerSec, pTicksPerQuarter)
{
	if (pSeconds <= 0)
		return 0;
	if (pSmpte)
		return Math.floor(pSeconds * pTicksPerSec);

	var seconds = 0;
	var lastTick = 0;
	var tempo = 500000;
	for (var i = 0; i < pEvents.length; ++i)
	{
		var ev = pEvents[i];
		var nextSeconds = seconds + ((ev.tick - lastTick) * tempo) / (pTicksPerQuarter * 1000000);
		if (nextSeconds >= pSeconds)
		{
			var remain = pSeconds - seconds;
			return lastTick + Math.floor((remain * pTicksPerQuarter * 1000000) / tempo);
		}
		seconds = nextSeconds;
		lastTick = ev.tick;
		if (ev.kind == "meta" && ev.metaType == 0x51 && ev.bytes.length >= 3)
			tempo = (ev.bytes[0] << 16) | (ev.bytes[1] << 8) | ev.bytes[2];
	}
	var tail = pSeconds - seconds;
	return lastTick + Math.floor((tail * pTicksPerQuarter * 1000000) / tempo);
}

// Returns the duration of parsed MIDI events, in seconds.
//
// Parameters:
//  pEvents: The parsed MIDI events.
//  pSmpte: Boolean - true if the file uses SMPTE timing.
//  pTicksPerSec: The SMPTE tick rate.
//  pTicksPerQuarter: The PPQN division.
//
// Return value: The duration in seconds.
function MIDIEventsDuration(pEvents, pSmpte, pTicksPerSec, pTicksPerQuarter)
{
	var lastTick = 0;
	for (var i = 0; i < pEvents.length; ++i)
	{
		if (pEvents[i].tick > lastTick)
			lastTick = pEvents[i].tick;
	}
	return MIDITickToSeconds(pEvents, lastTick, pSmpte, pTicksPerSec, pTicksPerQuarter);
}

// Builds a MIDI file that starts at the given time.
//
// Parameters:
//  pParsed: The parsed MIDI file from ParseMIDIFile().
//  pSeconds: The start time in seconds.
//
// Return value: The seeked MIDI file as a binary string, or null.
function BuildSeekedMIDI(pParsed, pSeconds)
{
	if (pParsed == null)
		return null;
	var targetTick = MIDISecondsToTick(pParsed.events, pSeconds, pParsed.smpte, pParsed.ticksPerSec, pParsed.ticksPerQuarter);
	var tempo = 500000;
	var programs = [];
	var controllers = [];
	var pitch = [];
	var notes = [];
	var ch;
	for (ch = 0; ch < 16; ++ch)
	{
		programs[ch] = -1;
		controllers[ch] = [];
		pitch[ch] = 8192;
		notes[ch] = [];
	}

	var i;
	for (i = 0; i < pParsed.events.length; ++i)
	{
		var ev = pParsed.events[i];
		if (ev.tick >= targetTick)
			break;
		if (ev.kind == "meta" && ev.metaType == 0x51 && ev.bytes.length >= 3)
			tempo = (ev.bytes[0] << 16) | (ev.bytes[1] << 8) | ev.bytes[2];
		if (ev.kind != "midi")
			continue;
		var channel = ev.status & 0x0f;
		var cmd = ev.status & 0xf0;
		if (cmd == 0xc0)
			programs[channel] = ev.data1;
		else if (cmd == 0xb0)
			controllers[channel][ev.data1] = ev.data2;
		else if (cmd == 0xe0)
			pitch[channel] = ev.data1 | (ev.data2 << 7);
		else if (cmd == 0x90 && ev.data2 > 0)
			notes[channel][ev.data1] = ev.data2;
		else if (cmd == 0x80 || (cmd == 0x90 && ev.data2 == 0))
			notes[channel][ev.data1] = 0;
	}

	var track = [];
	if (!pParsed.smpte)
	{
		PushVLQ(track, 0);
		track.push(0xff, 0x51, 0x03, (tempo >> 16) & 0xff, (tempo >> 8) & 0xff, tempo & 0xff);
	}
	for (ch = 0; ch < 16; ++ch)
	{
		if (programs[ch] >= 0)
		{
			PushVLQ(track, 0);
			track.push(0xc0 | ch, programs[ch]);
		}
		for (var ctrl = 0; ctrl < controllers[ch].length; ++ctrl)
		{
			if (typeof(controllers[ch][ctrl]) === "number")
			{
				PushVLQ(track, 0);
				track.push(0xb0 | ch, ctrl, controllers[ch][ctrl]);
			}
		}
		if (pitch[ch] != 8192)
		{
			PushVLQ(track, 0);
			track.push(0xe0 | ch, pitch[ch] & 0x7f, (pitch[ch] >> 7) & 0x7f);
		}
		for (var note = 0; note < 128; ++note)
		{
			if (notes[ch][note] > 0)
			{
				PushVLQ(track, 0);
				track.push(0x90 | ch, note, notes[ch][note]);
			}
		}
	}

	var lastTick = targetTick;
	var wrote = false;
	for (i = 0; i < pParsed.events.length; ++i)
	{
		var later = pParsed.events[i];
		if (later.tick < targetTick)
			continue;
		var delta = later.tick - lastTick;
		lastTick = later.tick;
		if (later.kind == "meta")
		{
			if (later.metaType == 0x2f)
				continue;
			PushVLQ(track, delta);
			track.push(0xff, later.metaType);
			PushVLQ(track, later.bytes.length);
			for (var mb = 0; mb < later.bytes.length; ++mb)
				track.push(later.bytes[mb]);
			wrote = true;
		}
		else if (later.kind == "sysex")
		{
			PushVLQ(track, delta);
			for (var sb = 0; sb < later.bytes.length; ++sb)
				track.push(later.bytes[sb]);
			wrote = true;
		}
		else if (later.kind == "midi")
		{
			PushVLQ(track, delta);
			track.push(later.status, later.data1);
			if ((later.status & 0xf0) != 0xc0 && (later.status & 0xf0) != 0xd0)
				track.push(later.data2);
			wrote = true;
		}
	}
	PushVLQ(track, 0);
	track.push(0xff, 0x2f, 0x00);
	if (!wrote && pSeconds > 0 && pParsed.duration > 0 && pSeconds >= pParsed.duration)
		return null;

	var out = [];
	out.push(0x4d, 0x54, 0x68, 0x64);
	PushU32BE(out, 6);
	PushU16BE(out, 0);
	PushU16BE(out, 1);
	PushU16BE(out, pParsed.division);
	out.push(0x4d, 0x54, 0x72, 0x6b);
	PushU32BE(out, track.length);
	for (i = 0; i < track.length; ++i)
		out.push(track[i]);
	return BytesToBinaryString(out);
}

// Returns the duration of a PCM WAV file from its header.
//
// Parameters:
//  pPath: The local WAV path.
//
// Return value: The duration in seconds, or 0 if it could not be read.
function GetWAVDuration(pPath)
{
	var data = ReadBinaryFile(pPath);
	if (data == null || data.length < 44 || data.substr(0, 4) != "RIFF" || data.substr(8, 4) != "WAVE")
		return 0;
	var offset = 12;
	var byteRate = 0;
	var dataSize = 0;
	while (offset + 8 <= data.length)
	{
		var chunkId = data.substr(offset, 4);
		var chunkSize = ReadU32LE(data, offset + 4);
		if (chunkId == "fmt " && offset + 16 <= data.length)
			byteRate = ReadU32LE(data, offset + 16);
		else if (chunkId == "data")
		{
			dataSize = chunkSize;
			break;
		}
		offset += 8 + chunkSize + (chunkSize & 1);
	}
	if (byteRate <= 0 || dataSize <= 0)
		return 0;
	return dataSize / byteRate;
}

// Returns the playback duration of a file, in seconds.
//
// Parameters:
//  pFile: The track object.
//
// Return value: The duration in seconds, or 0 if it is unknown.
function GetAudioDuration(pFile)
{
	var path = AbsoluteLocalPath(pFile.path);
	if (pFile.type == FILE_TYPE_MIDI)
	{
		var parsed = ParseMIDIFile(ReadBinaryFile(path));
		return (parsed == null ? 0 : parsed.duration);
	}

	var ffprobePath = GetConfiguredFFprobePath();
	if (ffprobePath != "")
	{
		var text = CaptureCommandOutput(ShellQuote(ffprobePath) + " -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 " + ShellQuote(path) + " 2>/dev/null");
		var duration = parseFloat(String(text).replace(/^\s+|\s+$/g, ""));
		if (!isNaN(duration) && duration > 0)
			return duration;
	}
	if (String(file_getext(pFile.name)).toLowerCase() == ".wav")
		return GetWAVDuration(path);
	return 0;
}

// Writes a WAV file that starts at the given time.  The configured ffmpeg
// executable is used when that path is set.  Uncompressed WAV files can
// also be sliced directly when ffmpeg is disabled.
//
// Parameters:
//  pPath: The source audio path.
//  pSeconds: The start time in seconds.
//  pOutPath: The WAV path to write.
//
// Return value: Boolean - true if a playable WAV was written.
function WriteSeekedWAV(pPath, pSeconds, pOutPath)
{
	var ffmpegPath = GetConfiguredFFmpegPath();
	if (ffmpegPath != "")
	{
		if (file_exists(pOutPath))
			file_remove(pOutPath);
		var cmd = ShellQuote(ffmpegPath) + " -nostdin -hide_banner -loglevel error -y -ss " + pSeconds
			+ " -i " + ShellQuote(pPath) + " -vn -acodec pcm_s16le -ar 22050 -ac 2 "
			+ ShellQuote(pOutPath);
		system.exec(cmd);
		return file_exists(pOutPath) && file_size(pOutPath) > 44;
	}
	return WriteSlicedWAV(pPath, pSeconds, pOutPath);
}

// Writes the remainder of an uncompressed WAV file from a start time.
//
// Parameters:
//  pPath: The source WAV path.
//  pSeconds: The start time in seconds.
//  pOutPath: The WAV path to write.
//
// Return value: Boolean - true if the sliced WAV was written.
function WriteSlicedWAV(pPath, pSeconds, pOutPath)
{
	var data = ReadBinaryFile(pPath);
	if (data == null || data.length < 44 || data.substr(0, 4) != "RIFF" || data.substr(8, 4) != "WAVE")
		return false;
	var offset = 12;
	var fmt = null;
	var dataAt = -1;
	var dataSize = 0;
	while (offset + 8 <= data.length)
	{
		var chunkId = data.substr(offset, 4);
		var chunkSize = ReadU32LE(data, offset + 4);
		if (chunkId == "fmt ")
			fmt = { at: offset + 8, size: chunkSize };
		else if (chunkId == "data")
		{
			dataAt = offset + 8;
			dataSize = chunkSize;
			break;
		}
		offset += 8 + chunkSize + (chunkSize & 1);
	}
	if (fmt == null || dataAt < 0 || fmt.size < 16)
		return false;
	var audioFormat = ReadU16LE(data, fmt.at);
	var channels = ReadU16LE(data, fmt.at + 2);
	var sampleRate = ReadU32LE(data, fmt.at + 4);
	var blockAlign = ReadU16LE(data, fmt.at + 12);
	if (audioFormat != 1 || channels < 1 || sampleRate < 1 || blockAlign < 1)
		return false;
	var startFrame = Math.floor(pSeconds * sampleRate);
	var startByte = startFrame * blockAlign;
	if (startByte >= dataSize)
		return false;
	var remain = dataSize - startByte;
	var header = [];
	var fmtBytes = data.substr(fmt.at, fmt.size);
	header.push(0x52, 0x49, 0x46, 0x46);
	var riffSize = 4 + 8 + fmt.size + (fmt.size & 1) + 8 + remain;
	header.push(riffSize & 0xff, (riffSize >> 8) & 0xff, (riffSize >> 16) & 0xff, (riffSize >> 24) & 0xff);
	header.push(0x57, 0x41, 0x56, 0x45, 0x66, 0x6d, 0x74, 0x20);
	header.push(fmt.size & 0xff, (fmt.size >> 8) & 0xff, (fmt.size >> 16) & 0xff, (fmt.size >> 24) & 0xff);
	var out = BytesToBinaryString(header) + fmtBytes;
	if (fmt.size & 1)
		out += "\x00";
	var dataHeader = [0x64, 0x61, 0x74, 0x61, remain & 0xff, (remain >> 8) & 0xff, (remain >> 16) & 0xff, (remain >> 24) & 0xff];
	out += BytesToBinaryString(dataHeader) + data.substr(dataAt + startByte, remain);
	return WriteBinaryFile(pOutPath, out);
}

// Moves playback of the current file to a new time.
//
// Parameters:
//  pFile: The track object being played.
//  pCacheName: The original cache filename for this track.
//  pSeconds: The target time in seconds.
//  pDuration: The track duration in seconds, or 0 if unknown.
//
// Return value: "ok" if playback restarted at the new time, "finished" if
//               the target is at or past the end, or "fail" if playback
//               was left unchanged.
function SeekPlayback(pFile, pCacheName, pSeconds, pDuration)
{
	var target = pSeconds;
	if (target < 0)
		target = 0;
	if (pDuration > 0 && target >= pDuration)
	{
		StopAllPlayback();
		return "finished";
	}

	var wasPaused = gPlaybackPaused;
	var playType = pFile.type;
	var cacheName = pCacheName;
	if (target <= 0)
	{
		playType = pFile.type;
		cacheName = pCacheName;
	}
	else if (pFile.type == FILE_TYPE_MIDI)
	{
		var seeked = BuildSeekedMIDI(ParseMIDIFile(ReadBinaryFile(pFile.path)), target);
		if (seeked == null)
			return (pDuration > 0 && target >= pDuration ? "finished" : "fail");
		var midiPath = SeekTempPath("mid");
		if (!WriteBinaryFile(midiPath, seeked))
			return "fail";
		cacheName = "mp_seek.mid";
		delete gUploadedCacheNames[cacheName];
		if (!UploadToCache(midiPath, cacheName))
			return "fail";
		playType = FILE_TYPE_MIDI;
	}
	else
	{
		if (!CanSeekFile(pFile))
			return "fail";
		var wavPath = SeekTempPath("wav");
		if (!WriteSeekedWAV(AbsoluteLocalPath(pFile.path), target, wavPath))
		{
			if (pDuration > 0 && target >= pDuration - 0.05)
			{
				StopAllPlayback();
				return "finished";
			}
			return "fail";
		}
		cacheName = "mp_seek.wav";
		delete gUploadedCacheNames[cacheName];
		if (!UploadToCache(wavPath, cacheName))
			return "fail";
		playType = FILE_TYPE_PCM;
	}

	StopAllPlayback();
	if (!StartPlaybackCache(playType, cacheName))
		return "fail";
	if (wasPaused)
	{
		gPlaybackPaused = true;
		SetChannelVolume(PlaybackChannel(playType), 0);
	}
	return "ok";
}

// Starts playback of a cached file on the matching SyncTERM audio channel.
//
// Parameters:
//  pFile: The file object being played.
//  pCacheName: The cache filename already stored on the terminal.
//
// Return value: Boolean - true if a playback command was sent.
function StartPlayback(pFile, pCacheName)
{
	return StartPlaybackCache(pFile.type, pCacheName);
}

// Starts playback of a cached file of the given type.
//
// Parameters:
//  pType: The file type returned by ClassifyFile().
//  pCacheName: The cache filename already stored on the terminal.
//
// Return value: Boolean - true if a playback command was sent.
function StartPlaybackCache(pType, pCacheName)
{
	gPlaybackPaused = false;
	gActivePlayType = pType;
	SetChannelVolume(MUSIC_CHAN, gPlaybackVolume);
	if (pType == FILE_TYPE_MIDI)
		console.write("\x1b_SyncTERM:A;QueueMIDI;" + pCacheName + "\x1b\\");
	else if (pType == FILE_TYPE_MOD)
		console.write("\x1b_SyncTERM:A;QueueModule;" + pCacheName + "\x1b\\");
	else if (pType == FILE_TYPE_PCM)
	{
		console.write("\x1b_SyncTERM:A;Load;S=" + PCM_SLOT + ";" + pCacheName + "\x1b\\");
		SetChannelVolume(PCM_CHAN, gPlaybackVolume);
		console.write("\x1b_SyncTERM:A;Queue;C=" + PCM_CHAN + ";S=" + PCM_SLOT + ";V=" + gPlaybackVolume + "\x1b\\");
	}
	else
		return false;

	var chan = PlaybackChannel(pType);
	console.write("\x1b_SyncTERM:A;Update;C=" + chan + "\x1b\\");
	console.write("\x1b[=7;" + chan + "n");
	return true;
}

// Returns the SyncTERM audio channel used for a file type.
//
// Parameters:
//  pType: The file type returned by ClassifyFile().
//
// Return value: PCM_CHAN for PCM files, otherwise MUSIC_CHAN.
function PlaybackChannel(pType)
{
	return (pType == FILE_TYPE_PCM ? PCM_CHAN : MUSIC_CHAN);
}

// Stops playback on the music and PCM channels and clears the pause state.
function StopAllPlayback()
{
	gPlaybackPaused = false;
	console.write("\x1b_SyncTERM:A;Flush;C=" + MUSIC_CHAN + "\x1b\\");
	console.write("\x1b_SyncTERM:A;Flush;C=" + PCM_CHAN + "\x1b\\");
}

// Sets the SyncTERM volume for one audio channel.  The volume is kept
// between 0 and 100.
//
// Parameters:
//  pChannel: The SyncTERM audio channel.
//  pVolume: The volume value to set.
function SetChannelVolume(pChannel, pVolume)
{
	var volume = parseInt(pVolume, 10);
	if (isNaN(volume))
		volume = DEFAULT_VOLUME;
	if (volume < 0)
		volume = 0;
	if (volume > 100)
		volume = 100;
	console.write("\x1b_SyncTERM:A;Volume;C=" + pChannel + ";V=" + volume + "\x1b\\");
}

// Raises or lowers the current playback volume and applies it if playback
// is not paused.
//
// Parameters:
//  pChannel: The SyncTERM audio channel.
//  pDelta: The amount to add to the current volume.  Use a negative value
//          to lower the volume.
function AdjustPlaybackVolume(pChannel, pDelta)
{
	gPlaybackVolume += pDelta;
	if (gPlaybackVolume < 0)
		gPlaybackVolume = 0;
	if (gPlaybackVolume > 100)
		gPlaybackVolume = 100;
	if (!gPlaybackPaused)
		SetChannelVolume(pChannel, gPlaybackVolume);
}

// Pauses or resumes playback by silencing or restoring the channel volume.
// SyncTERM does not provide a pause APC.
//
// Parameters:
//  pChannel: The SyncTERM audio channel.
function TogglePlaybackPause(pChannel)
{
	gPlaybackPaused = !gPlaybackPaused;
	SetChannelVolume(pChannel, gPlaybackPaused ? 0 : gPlaybackVolume);
}

// Animates the equalizer and handles playback keys until the track ends or
// the user presses Q or ESC.
//
// Parameters:
//  pFile: The track object being played.
//  pCacheName: The original cache filename for this track.
//  pPlaylistName: The playlist filename, or an empty string for a single
//                 file.
//  pTrackNum: The 1-based track number when a playlist is playing.
//  pTrackCount: The number of tracks in the playlist.
//
// Return value: "played" if the track finished, or "stop" if the user
//               stopped playback.
function AnimateWhilePlaying(pFile, pCacheName, pPlaylistName, pTrackNum, pTrackCount)
{
	var chan = PlaybackChannel(pFile.type);
	var leftBars = MakeEqState();
	var rightBars = MakeEqState();
	var startedAt = system.timer;
	var lastQueryAt = startedAt;
	var sawBusy = true;
	var inputBuf = "";
	var oldPassthru = console.ctrlkey_passthru;
	var playOffset = 0;
	var duration = GetAudioDuration(pFile);
	console.ctrlkey_passthru = -1;

	DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, "PLAYING");

	var result = "done";
	var pausedElapsed = 0;
	while (bbs.online && !js.terminated && !console.aborted)
	{
		if (!gPlaybackPaused)
		{
			StepEq(leftBars);
			StepEq(rightBars);
			DrawEqualizerBars(leftBars, rightBars);
			DrawVuMeters(leftBars, rightBars);
		}

		var localElapsed = gPlaybackPaused ? pausedElapsed : Math.max(0, system.timer - startedAt);
		var elapsed = playOffset + localElapsed;
		DrawPlayTime(elapsed);
		DrawPlaybackMeters();

		var keyInfo = ReadPlayInput(PLAY_POLL_MS, inputBuf, chan);
		inputBuf = keyInfo.leftover;
		if (keyInfo.quit)
		{
			result = "stop";
			break;
		}
		if (keyInfo.help)
		{
			ShowHelpScreen("play");
			DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, gPlaybackPaused ? "PAUSED" : "PLAYING");
			console.ctrlkey_passthru = -1;
		}
		if (keyInfo.volumeUp)
		{
			AdjustPlaybackVolume(chan, VOLUME_STEP);
			DrawPlaybackMeters();
		}
		if (keyInfo.volumeDown)
		{
			AdjustPlaybackVolume(chan, -VOLUME_STEP);
			DrawPlaybackMeters();
		}
		if (keyInfo.volumePageUp)
		{
			AdjustPlaybackVolume(chan, PAGE_VOLUME_STEP);
			DrawPlaybackMeters();
		}
		if (keyInfo.volumePageDown)
		{
			AdjustPlaybackVolume(chan, -PAGE_VOLUME_STEP);
			DrawPlaybackMeters();
		}
		if (keyInfo.defaultVolume)
		{
			gPlaybackVolume = DEFAULT_VOLUME;
			if (!gPlaybackPaused)
				SetChannelVolume(chan, gPlaybackVolume);
			DrawPlaybackMeters();
		}
		if (keyInfo.pause)
		{
			if (!gPlaybackPaused)
				pausedElapsed = Math.max(0, system.timer - startedAt);
			else
				startedAt = system.timer - pausedElapsed;
			TogglePlaybackPause(chan);
			DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, gPlaybackPaused ? "PAUSED" : "PLAYING");
		}
		if (keyInfo.seekEnd)
		{
			StopAllPlayback();
			if (duration > 0)
				DrawPlayTime(duration);
			break;
		}
		if (keyInfo.restart || keyInfo.seekBack || keyInfo.seekForward)
		{
			localElapsed = gPlaybackPaused ? pausedElapsed : Math.max(0, system.timer - startedAt);
			elapsed = playOffset + localElapsed;
			var target = elapsed;
			if (keyInfo.restart)
				target = 0;
			else if (keyInfo.seekBack)
				target = Math.max(0, elapsed - SEEK_STEP_SEC);
			else
				target = elapsed + SEEK_STEP_SEC;

			// Going to the beginning does not need an audio tool.  A later
			// or earlier position needs seek support for this file.
			if (target <= 0 || CanSeekFile(pFile) || (duration > 0 && target >= duration))
			{
				var seekResult = SeekPlayback(pFile, pCacheName, target, duration);
				if (seekResult == "finished")
					break;
				if (seekResult == "ok")
				{
					playOffset = target;
					startedAt = system.timer;
					pausedElapsed = 0;
					chan = PlaybackChannel(gActivePlayType);
					sawBusy = true;
					lastQueryAt = startedAt;
					DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, gPlaybackPaused ? "PAUSED" : "PLAYING");
					console.write("\x1b[=7;" + chan + "n");
				}
			}
		}
		if (keyInfo.busy)
			sawBusy = true;
		// An idle report ends the track only after playback has started.
		// A startup idle reply used to stop a module before it could play.
		if (keyInfo.idle && sawBusy)
			break;

		if ((system.timer - lastQueryAt) * 1000 >= STATE_QUERY_MS)
		{
			console.write("\x1b[=7;" + chan + "n");
			lastQueryAt = system.timer;
		}
	}

	console.ctrlkey_passthru = oldPassthru;
	StopAllPlayback();
	if (result == "stop")
	{
		DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, "STOPPED");
		mswait(250);
		DrainPendingInput(150);
		return "stop";
	}

	DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, "FINISHED");
	return "played";
}

// After a track finishes, keep the playback screen up until the user
// presses Q or ESC.  Playlist tracks still advance automatically before
// this wait is used for the last finished track.
//
// Parameters:
//  pFile: The track object that finished.
//  pPlaylistName: The playlist filename, or an empty string for a single
//                 file.
//  pTrackNum: The 1-based track number when a playlist is playing.
//  pTrackCount: The number of tracks in the playlist.
//  pStatus: The status text to show, such as "FINISHED".
function WaitForPlaybackExit(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus)
{
	var leftover = "";
	var oldPassthru = console.ctrlkey_passthru;
	var chan = PlaybackChannel(pFile.type);
	console.ctrlkey_passthru = -1;
	DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus);
	DrawPlaybackHelpLine(true);

	while (bbs.online && !js.terminated && !console.aborted)
	{
		var keyInfo = ReadPlayInput(200, leftover, chan);
		leftover = keyInfo.leftover;
		if (keyInfo.quit)
			break;
		if (keyInfo.help)
		{
			ShowHelpScreen("play");
			DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus);
			DrawPlaybackHelpLine(true);
			console.ctrlkey_passthru = -1;
		}
	}

	console.ctrlkey_passthru = oldPassthru;
	DrainPendingInput(150);
}

// Reads playback keys and SyncTERM channel-status replies for a short
// timeout.
//
// Parameters:
//  pTimeoutMs: How long to wait for input, in milliseconds.
//  pLeftover: Any unparsed input left from the previous read.
//  pChannel: The SyncTERM audio channel whose status replies should be
//            recognized.
//
// Return value: An object with quit, idle, busy, help, volume, pause,
//               restart, seek, and leftover properties.
function ReadPlayInput(pTimeoutMs, pLeftover, pChannel)
{
	var ret = {
		quit: false,
		idle: false,
		busy: false,
		sawIdleReport: false,
		help: false,
		volumeUp: false,
		volumeDown: false,
		volumePageUp: false,
		volumePageDown: false,
		defaultVolume: false,
		pause: false,
		restart: false,
		seekBack: false,
		seekForward: false,
		seekEnd: false,
		leftover: (typeof(pLeftover) === "string" ? pLeftover : "")
	};
	var deadline = system.timer + (pTimeoutMs / 1000);
	while (system.timer < deadline)
	{
		var waitMs = Math.max(1, Math.floor((deadline - system.timer) * 1000));
		var ch = console.inkey(K_NOECHO | K_NOSPIN, waitMs);
		if (ch == "")
			break;
		ret.leftover += ch;
		var parsed = ParsePlayInput(ret.leftover, pChannel);
		ret.leftover = parsed.leftover;
		if (parsed.quit)
			ret.quit = true;
		if (parsed.idle)
			ret.idle = true;
		if (parsed.busy)
			ret.busy = true;
		if (parsed.sawIdleReport)
			ret.sawIdleReport = true;
		if (parsed.help)
			ret.help = true;
		if (parsed.volumeUp)
			ret.volumeUp = true;
		if (parsed.volumeDown)
			ret.volumeDown = true;
		if (parsed.volumePageUp)
			ret.volumePageUp = true;
		if (parsed.volumePageDown)
			ret.volumePageDown = true;
		if (parsed.defaultVolume)
			ret.defaultVolume = true;
		if (parsed.pause)
			ret.pause = true;
		if (parsed.restart)
			ret.restart = true;
		if (parsed.seekBack)
			ret.seekBack = true;
		if (parsed.seekForward)
			ret.seekForward = true;
		if (parsed.seekEnd)
			ret.seekEnd = true;
		if (ret.quit || ret.idle || ret.help)
			break;
	}

	// A lone ESC with no following bytes is the user quitting.  If more
	// bytes arrive, parse the completed sequence before returning.
	if (ret.leftover == KEY_ESC || (ret.leftover.length > 0 && ret.leftover.charAt(0) == KEY_ESC))
	{
		var extra = console.inkey(K_NOECHO | K_NOSPIN, 40);
		if (extra == "")
		{
			if (ret.leftover == KEY_ESC)
			{
				ret.quit = true;
				ret.leftover = "";
			}
		}
		else
		{
			ret.leftover += extra;
			var completed = ParsePlayInput(ret.leftover, pChannel);
			ret.leftover = completed.leftover;
			if (completed.quit)
				ret.quit = true;
			if (completed.idle)
				ret.idle = true;
			if (completed.busy)
				ret.busy = true;
			if (completed.sawIdleReport)
				ret.sawIdleReport = true;
			if (completed.help)
				ret.help = true;
			if (completed.volumeUp)
				ret.volumeUp = true;
			if (completed.volumeDown)
				ret.volumeDown = true;
			if (completed.volumePageUp)
				ret.volumePageUp = true;
			if (completed.volumePageDown)
				ret.volumePageDown = true;
			if (completed.defaultVolume)
				ret.defaultVolume = true;
			if (completed.pause)
				ret.pause = true;
			if (completed.restart)
				ret.restart = true;
			if (completed.seekBack)
				ret.seekBack = true;
			if (completed.seekForward)
				ret.seekForward = true;
			if (completed.seekEnd)
				ret.seekEnd = true;
		}
	}
	return ret;
}

// Parses playback keys and SyncTERM CSI status replies from an input
// buffer.
//
// Parameters:
//  pBuf: The input text to parse.
//  pChannel: The SyncTERM audio channel whose status replies should be
//            recognized.
//
// Return value: An object with quit, idle, busy, help, volume, pause,
//               restart, seek, and leftover properties.
function ParsePlayInput(pBuf, pChannel)
{
	var ret = {
		quit: false,
		idle: false,
		busy: false,
		sawIdleReport: false,
		help: false,
		volumeUp: false,
		volumeDown: false,
		volumePageUp: false,
		volumePageDown: false,
		defaultVolume: false,
		pause: false,
		restart: false,
		seekBack: false,
		seekForward: false,
		seekEnd: false,
		leftover: pBuf
	};
	var i = 0;
	while (i < ret.leftover.length)
	{
		var ch = ret.leftover.charAt(i);
		if (ch == "q" || ch == "Q")
		{
			ret.quit = true;
			++i;
			continue;
		}
		if (ch == "?")
		{
			ret.help = true;
			++i;
			continue;
		}
		if (ch == "v" || ch == "V")
		{
			ret.defaultVolume = true;
			++i;
			continue;
		}
		if (ch == "p" || ch == "P")
		{
			ret.pause = true;
			++i;
			continue;
		}
		if (ch == KEY_UP)
		{
			ret.volumeUp = true;
			++i;
			continue;
		}
		if (ch == KEY_DOWN)
		{
			ret.volumeDown = true;
			++i;
			continue;
		}
		if (ch == KEY_PAGEUP)
		{
			ret.volumePageUp = true;
			++i;
			continue;
		}
		if (ch == KEY_PAGEDN)
		{
			ret.volumePageDown = true;
			++i;
			continue;
		}
		if (ch == KEY_HOME)
		{
			ret.restart = true;
			++i;
			continue;
		}
		if (ch == KEY_LEFT)
		{
			ret.seekBack = true;
			++i;
			continue;
		}
		if (ch == KEY_RIGHT)
		{
			ret.seekForward = true;
			++i;
			continue;
		}
		if (ch == KEY_END)
		{
			ret.seekEnd = true;
			++i;
			continue;
		}
		if (ch != KEY_ESC)
		{
			++i;
			continue;
		}
		if (i + 1 >= ret.leftover.length)
			break;
		if (ret.leftover.charAt(i + 1) == "O")
		{
			if (i + 2 >= ret.leftover.length)
				break;
			var appKey = ret.leftover.charAt(i + 2);
			if (appKey == "A")
				ret.volumeUp = true;
			else if (appKey == "B")
				ret.volumeDown = true;
			else if (appKey == "C")
				ret.seekForward = true;
			else if (appKey == "D")
				ret.seekBack = true;
			else if (appKey == "H")
				ret.restart = true;
			else if (appKey == "F" || appKey == "K")
				ret.seekEnd = true;
			i += 3;
			continue;
		}
		if (ret.leftover.charAt(i + 1) != "[")
		{
			ret.quit = true;
			i += 2;
			continue;
		}
		var end = i + 2;
		while (end < ret.leftover.length)
		{
			var c = ret.leftover.charAt(end);
			if ((c < "0" || c > "?") && (c < " " || c > "/"))
				break;
			++end;
		}
		if (end >= ret.leftover.length)
			break;
		var seq = ret.leftover.substring(i, end + 1);
		var idleMatch = seq.match(/^\x1b\[=7;([0-9]+);0n$/);
		var busyMatch = seq.match(/^\x1b\[=7;([0-9]+);1n$/);
		if (idleMatch && parseInt(idleMatch[1], 10) == pChannel)
		{
			ret.sawIdleReport = true;
			ret.idle = true;
		}
		else if (busyMatch && parseInt(busyMatch[1], 10) == pChannel)
			ret.busy = true;
		else if (seq == "\x1b[=7n")
		{
			ret.sawIdleReport = true;
			ret.idle = true;
		}
		else if (/^\x1b\[[0-9;]*A$/.test(seq) || seq == "\x1b[OA")
			ret.volumeUp = true;
		else if (/^\x1b\[[0-9;]*B$/.test(seq) || seq == "\x1b[OB")
			ret.volumeDown = true;
		else if (/^\x1b\[[0-9;]*C$/.test(seq) || seq == "\x1b[OC")
			ret.seekForward = true;
		else if (/^\x1b\[[0-9;]*D$/.test(seq) || seq == "\x1b[OD")
			ret.seekBack = true;
		else if (/^\x1b\[[0-9;]*H$/.test(seq) || seq == "\x1b[OH" || /^\x1b\[(1|7)(;[0-9]+)?~$/.test(seq))
			ret.restart = true;
		else if (/^\x1b\[[0-9;]*[KF]$/.test(seq) || seq == "\x1b[OK" || seq == "\x1b[OF" || /^\x1b\[(4|8)(;[0-9]+)?~$/.test(seq))
			ret.seekEnd = true;
		else if (/^\x1b\[[0-9;]*V$/.test(seq) || /^\x1b\[5(;[0-9]+)?~$/.test(seq))
			ret.volumePageUp = true;
		else if (/^\x1b\[[0-9;]*U$/.test(seq) || /^\x1b\[6(;[0-9]+)?~$/.test(seq))
			ret.volumePageDown = true;
		i = end + 1;
	}
	ret.leftover = ret.leftover.substr(i);
	return ret;
}

// Shows program information and hotkey help in a scrolling Frame, using the
// same Frame/ScrollBar pattern as SlyEdit's command-list help.
//
// Parameters:
//  pContext: "play" if help was opened during playback, otherwise "main".
function ShowHelpScreen(pContext)
{
	if (gUsingRIP)
	{
		ShowHelpScreenRIP(pContext);
		return;
	}
	var oldPassthru = console.ctrlkey_passthru;
	console.line_counter = 0;
	console.clear("N");

	console.gotoxy(1, 1);
	console.print(CenterText("\x01n\x01h\x01c" + AUDIO_PLAYER_NAME + " Help\x01n", console.screen_columns));
	console.gotoxy(1, 2);
	console.print(CenterText("\x01n\x01c" + system.name + "\x01n", console.screen_columns));

	var scrollTopRow = 4;
	var keyHelpText = "\x01n\x01h\x01cUp\x01b, \x01cDn\x01b, \x01cPgUp\x01b, \x01cPgDn\x01b, \x01cHOME\x01b, \x01cEND\x01b, \x01cESC\x01n\x01c/\x01hQ\x01y=\x01bClose";
	var padLen = Math.floor((console.screen_columns / 2) - (strip_ctrl(keyHelpText).length / 2)) - 1;
	if (padLen < 0)
		padLen = 0;
	var separatorLineColor = "\x01n\x01r";
	var separatorLine = separatorLineColor;
	var i;
	for (i = 0; i < padLen; ++i)
		separatorLine += CP437_BOX_DRAWINGS_HORIZONTAL_DOUBLE;
	separatorLine += CP437_BOX_DRAWINGS_VERTICAL_SINGLE_AND_LEFT_DOUBLE;
	separatorLine += keyHelpText + separatorLineColor + CP437_BOX_DRAWINGS_VERTICAL_SINGLE_AND_RIGHT_DOUBLE;
	var remainingLen = console.screen_columns - strip_ctrl(separatorLine).length;
	for (i = 0; i < remainingLen; ++i)
		separatorLine += CP437_BOX_DRAWINGS_HORIZONTAL_DOUBLE;
	console.gotoxy(1, scrollTopRow - 1);
	console.print(separatorLine);

	console.gotoxy(1, console.screen_rows);
	console.print(separatorLineColor);
	for (i = 0; i < console.screen_columns - 1; ++i)
		console.print(CP437_BOX_DRAWINGS_HORIZONTAL_DOUBLE);

	var textStr = GetHelpText(pContext);
	var frameHeight = console.screen_rows - scrollTopRow;
	if (frameHeight < 3)
		frameHeight = 3;
	var frameObj = new Frame(1, scrollTopRow, console.screen_columns, frameHeight, BG_BLACK);
	frameObj.attr &= ~HIGH;
	frameObj.v_scroll = true;
	frameObj.h_scroll = false;
	frameObj.scrollbars = true;
	var scrollbarObj = new ScrollBar(frameObj, {bg: BG_BLACK, fg: LIGHTGRAY, orientation: "vertical", autohide: false});
	frameObj.putmsg(textStr, "\x01n");
	DoHelpFrameInputLoop(frameObj, scrollbarObj, textStr);

	console.ctrlkey_passthru = oldPassthru;
}

// Shows the RIP help screen.  Help lines are drawn in the default RIP font.
// If the help text does not fit, a RIP scrollbar is shown.
//
// Parameters:
//  pContext: "play" if help was opened during playback, otherwise "main".
function ShowHelpScreenRIP(pContext)
{
	var lines = GetHelpLinesPlain(pContext);
	var textX = 24;
	var textY = 52;
	var textW = 576;
	var textH = 268;
	var lineH = 12;
	var visibleCount = Math.floor(textH / lineH);
	if (visibleCount < 1)
		visibleCount = 1;
	var needsScrollbar = (lines.length > visibleCount);
	var scrollbar = null;
	if (needsScrollbar)
	{
		textW -= 18;
		scrollbar = new RIPScrollbar(604, textY, 14, textH);
		scrollbar.totalItems = lines.length;
		scrollbar.visibleCount = visibleCount;
		scrollbar.topIndex = 0;
		scrollbar.computeLayout();
	}

	var topIndex = 0;
	var maxTop = lines.length - visibleCount;
	if (maxTop < 0)
		maxTop = 0;

	ClearRIPScreen();
	DrawRIPScreenBars();
	DrawRIPCenteredText(AUDIO_PLAYER_NAME + " Help", 18, RIP_FONT_COMPLEX, 1, RIP_COLOR_LT_CYAN);
	DrawRIPCenteredText("Up/Dn/PgUp/PgDn/Home/End  Q/Enter/ESC=Close", 38, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);

	var continueOn = true;
	while (continueOn && bbs.online && !js.terminated)
	{
		DrawRIPHelpPage(lines, topIndex, visibleCount, textX, textY, textW, lineH);
		if (scrollbar != null)
		{
			scrollbar.topIndex = topIndex;
			SendRIP(scrollbar.buildFullRIP() + RIPNoMore());
		}
		var userInput = console.getkey(K_NOECHO | K_NOSPIN | K_NOCRLF);
		if (typeof(userInput) === "string")
			userInput = userInput.toUpperCase();
		if (userInput == KEY_UP)
		{
			if (topIndex > 0)
				--topIndex;
		}
		else if (userInput == KEY_DOWN)
		{
			if (topIndex < maxTop)
				++topIndex;
		}
		else if (userInput == KEY_PAGEUP)
		{
			topIndex -= visibleCount;
			if (topIndex < 0)
				topIndex = 0;
		}
		else if (userInput == KEY_PAGEDN)
		{
			topIndex += visibleCount;
			if (topIndex > maxTop)
				topIndex = maxTop;
		}
		else if (userInput == KEY_HOME)
			topIndex = 0;
		else if (userInput == KEY_END)
			topIndex = maxTop;
		else if (userInput == "Q" || userInput == KEY_ENTER || userInput == KEY_ESC || userInput == "\x1b")
			continueOn = false;
	}
}

// Draws one page of RIP help lines.
//
// Parameters:
//  pLines: The help lines.
//  pTopIndex: The first visible line index.
//  pVisibleCount: The number of lines that fit on the page.
//  pX: The left pixel column of the text.
//  pY: The top pixel row of the text.
//  pWidth: The text area width in pixels.
//  pLineH: The line height in pixels.
function DrawRIPHelpPage(pLines, pTopIndex, pVisibleCount, pX, pY, pWidth, pLineH)
{
	var rip = RIPFillStyleNumeric(1, RIP_COLOR_BLACK) + RIPBarNumeric(pX, pY, pX + pWidth - 1, pY + (pVisibleCount * pLineH) - 1);
	rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
	rip += RIPColorNumeric(RIP_COLOR_WHITE);
	for (var i = 0; i < pVisibleCount; ++i)
	{
		var lineIdx = pTopIndex + i;
		var text = "";
		if (lineIdx < pLines.length)
			text = FitRIPTextToWidth(pLines[lineIdx], RIP_FONT_DEFAULT, 1, pWidth - 4);
		rip += RIPTextXYNumeric(pX, pY + (i * pLineH), text);
	}
	SendRIP(rip + RIPNoMore());
}

// Builds the help text as plain lines with Synchronet attribute codes
// removed, for RIP drawing.
//
// Parameters:
//  pContext: "play" if help was opened during playback, otherwise "main".
//
// Return value: An array of plain help lines.
function GetHelpLinesPlain(pContext)
{
	var rawLines = GetHelpText(pContext).split("\r\n");
	var lines = [];
	for (var i = 0; i < rawLines.length; ++i)
		lines.push(strip_ctrl(rawLines[i]));
	return lines;
}

// Builds the help text shown in the scrolling help screen.
//
// Parameters:
//  pContext: "play" if help was opened during playback, otherwise "main".
//
// Return value: The help text, including Synchronet attribute codes.
function GetHelpText(pContext)
{
	var lines = [];
	lines.push("\x01n\x01h\x01c" + AUDIO_PLAYER_NAME + "\x01n \x01cVersion \x01g" + AUDIO_PLAYER_VERSION + " \x01w\x01h(\x01b" + AUDIO_PLAYER_DATE + "\x01w)");
	lines.push("\x01n\x01cby Eric Oulashin");
	lines.push("");
	lines.push("\x01n\x01c" + AUDIO_PLAYER_NAME + " is a lightbar browser and");
	lines.push("player for MIDI files, tracker modules, M3U playlists, and PCM");
	lines.push("audio files.  It plays those files with SyncTERM 2.0 audio.");
	lines.push("");
	lines.push("\x01n\x01h\x01yMain menu\x01n");
	if (HasMultipleLibraries())
		lines.push("\x01n\x01h\x01cS\x01n\x01c / Show libraries List the audio libraries you can open");
	else
		lines.push("\x01n\x01h\x01cS\x01n\x01c / Show files     List the files this terminal can play");
	lines.push("\x01n\x01h\x01cV\x01n\x01c / Virtual MIDI Keyboard");
	lines.push("\x01n\x01c                  Play notes on a piano drawn for this terminal");
	lines.push("\x01n\x01h\x01cH\x01n\x01c / Help / \x01h?\x01n\x01c      Show this help screen");
	lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Quit " + AUDIO_PLAYER_SHORT_NAME);
	lines.push("");
	lines.push("\x01n\x01h\x01yVirtual MIDI Keyboard\x01n");
	lines.push("\x01n\x01cThe keyboard screen draws a horizontal piano that fits");
	lines.push("this terminal.  ANSI terminals use CP437 keys.  RIP terminals");
	lines.push("use RIP piano keys.  Each key is labeled with the keyboard");
	lines.push("key that plays it.  White keys start with A S D F G H J.");
	lines.push("Black keys start with W E T Y U.  The sound starts as");
	lines.push("Acoustic Grand Piano.  Played keys are shown in a different");
	lines.push("color until the note ends.  Notes are sent to SyncTERM as");
	lines.push("MIDI, on the music channel.  = switches to the drum channel");
	lines.push("and back.  Drum keys are labeled with short drum names.");
	lines.push("\x01n\x01h\x01c=\x01n\x01c                  Switch to the drum channel and back");
	lines.push("\x01n\x01h\x01c/\x01n\x01c                  Choose a MIDI sound from the list");
	lines.push("\x01n\x01h\x01c[ and ]\x01n\x01c            Previous or next MIDI sound");
	lines.push("\x01n\x01h\x01cLeft / Right\x01n\x01c       Shift the piano by one octave");
	lines.push("\x01n\x01h\x01cHome\x01n\x01c               Return to C4, or the bass drum");
	lines.push("\x01n\x01h\x01cUp / Down\x01n\x01c          Raise or lower the volume by 10");
	lines.push("\x01n\x01h\x01cPgUp / PgDn\x01n\x01c        Raise or lower the volume by 20");
	lines.push("\x01n\x01h\x01cV\x01n\x01c                  Restore the default volume (50%)");
	lines.push("\x01n\x01h\x01c?\x01n\x01c                  Show this help screen");
	lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Return to the main menu");
	lines.push("");
	if (HasMultipleLibraries())
	{
		lines.push("\x01n\x01h\x01yLibrary list\x01n");
		lines.push("\x01n\x01h\x01cEnter\x01n\x01c              Open the highlighted library");
		lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Return to the main menu");
		lines.push("");
	}
	lines.push("\x01n\x01h\x01yFile list\x01n");
	lines.push("\x01n\x01h\x01cEnter\x01n\x01c              Play a file, or open a subdirectory");
	lines.push("\x01n\x01h\x01cLeft / Right\x01n\x01c       Scroll the highlighted filename");
	lines.push("\x01n\x01h\x01c/\x01n\x01c                  Search for a filename or directory name");
	lines.push("\x01n\x01h\x01cN\x01n\x01c                  Find the next search match");
	lines.push("\x01n\x01cA subdirectory is shown with a trailing slash and DIR.");
	lines.push("\x01n\x01cA long name ends with > until it is scrolled into view.");
	lines.push("\x01n\x01h\x01cB\x01n\x01c                  Go back one directory");
	lines.push("\x01n\x01h\x01cH\x01n\x01c                  Return to the library's first directory");
	if (HasMultipleLibraries())
		lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Return to the library list from the first directory");
	else
		lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Return to the main menu from the first directory");
	lines.push("\x01n\x01h\x01cQ\x01n\x01c                  Return to the main menu from a subdirectory");
	lines.push("\x01n\x01h\x01cESC\x01n\x01c                Go back one directory from a subdirectory");
	lines.push("");
	lines.push("\x01n\x01h\x01yPlayback\x01n");
	lines.push("\x01n\x01h\x01cUp / Down\x01n\x01c          Raise or lower the volume by 10");
	lines.push("\x01n\x01h\x01cPgUp / PgDn\x01n\x01c        Raise or lower the volume by 20");
	lines.push("\x01n\x01h\x01cHome\x01n\x01c               Restart the current file from the beginning");
	lines.push("\x01n\x01h\x01cEnd\x01n\x01c                Go to the end of the current file");
	lines.push("\x01n\x01h\x01cLeft / Right\x01n\x01c       Move back or forward 5 seconds");
	lines.push("\x01n\x01cLeft and Right need the [AUDIO_TOOLS] executables for");
	lines.push("modules and compressed audio.  MIDI files and WAV files");
	lines.push("can still be moved without those tools.");
	lines.push("\x01n\x01h\x01cV\x01n\x01c                  Restore the default volume (50%)");
	lines.push("\x01n\x01h\x01cP\x01n\x01c                  Pause or resume playback");
	lines.push("\x01n\x01h\x01c?\x01n\x01c                  Show this help screen");
	lines.push("\x01n\x01h\x01cQ\x01n\x01c / ESC            Stop playback and return to the file list");
	lines.push("\x01n\x01cWhen a file finishes, the playback screen stays up until");
	lines.push("you press Q or ESC.");
	lines.push("");
	lines.push("\x01n\x01cSyncTERM can change channel volume while a file is playing.");
	lines.push("Pause silences the current channel and holds the player until");
	lines.push("you press P again.");
	if (pContext == "play")
	{
		lines.push("");
		lines.push("\x01n\x01cClose this help screen to return to the equalizer display.");
	}
	var textStr = "";
	for (var i = 0; i < lines.length; ++i)
		textStr += lines[i] + "\r\n";
	return textStr;
}

// Handles scrolling keys for the help Frame until the user closes it.
//
// Parameters:
//  pFrame: The help Frame object.
//  pScrollbar: The help ScrollBar object.
//  pFrameContentStr: The help text currently stored in the Frame.
function DoHelpFrameInputLoop(pFrame, pScrollbar, pFrameContentStr)
{
	var frameContentTopYOffset = 0;
	var maxFrameYOffset = pFrameContentStr.split("\r\n").length - pFrame.height;
	if (maxFrameYOffset < 0)
		maxFrameYOffset = 0;
	var userInput = "";
	var continueOn = true;
	do
	{
		pFrame.scrollTo(0, frameContentTopYOffset);
		pFrame.invalidate();
		pScrollbar.cycle();
		pFrame.cycle();
		pFrame.draw();
		userInput = getKeyWithESCChars(K_NOECHO | K_NOSPIN | K_NOCRLF, 30000);
		if (typeof(userInput) === "string")
			userInput = userInput.toUpperCase();
		if (userInput == KEY_UP)
		{
			if (frameContentTopYOffset > 0)
				--frameContentTopYOffset;
		}
		else if (userInput == KEY_DOWN)
		{
			if (frameContentTopYOffset < maxFrameYOffset)
				++frameContentTopYOffset;
		}
		else if (userInput == KEY_PAGEUP)
		{
			frameContentTopYOffset -= pFrame.height;
			if (frameContentTopYOffset < 0)
				frameContentTopYOffset = 0;
		}
		else if (userInput == KEY_PAGEDN)
		{
			frameContentTopYOffset += pFrame.height;
			if (frameContentTopYOffset > maxFrameYOffset)
				frameContentTopYOffset = maxFrameYOffset;
		}
		else if (userInput == KEY_HOME)
			frameContentTopYOffset = 0;
		else if (userInput == KEY_END)
			frameContentTopYOffset = maxFrameYOffset;

		continueOn = (userInput != "Q" && userInput != KEY_ENTER && userInput != KEY_ESC);
	} while (continueOn && bbs.online && !js.terminated);
}

// Draws the playback screen, including the filename, type, size, timestamp,
// status, volume, and hotkey help line.
//
// Parameters:
//  pFile: The track object being displayed.
//  pPlaylistName: The playlist filename, or an empty string for a single
//                 file.
//  pTrackNum: The 1-based track number when a playlist is playing.
//  pTrackCount: The number of tracks in the playlist.
//  pStatus: The status text to display.
function DrawEqualizerScreen(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus)
{
	if (gUsingRIP)
	{
		DrawEqualizerScreenRIP(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	DisplayTopScreenBorder();

	console.gotoxy(1, 2);
	console.print(CenterText("\x01n\x01h\x01m" + CP437_BEAMED_EIGHTH_NOTES + "  \x01cHI-FI STEREO MUSIC DECK  \x01m" + CP437_EIGHTH_NOTE + "\x01n", console.screen_columns));

	DrawDeckFrame();

	var title = pFile.name;
	if (title.length > 46)
		title = title.substr(0, 45) + "\x1b";
	console.gotoxy(4, 4);
	console.print("\x01n\x01b\x01hNow playing: \x01w" + title);
	console.gotoxy(4, 5);
	console.print("\x01n\x01b\x01hType: \x01c" + pFile.type + "   \x01bSize: \x01c" + FileSizeText(pFile.size));
	console.gotoxy(4, 6);
	console.print("\x01n\x01b\x01hTimestamp: \x01c" + FileTimestampText(pFile.time));
	if (pPlaylistName && pPlaylistName.length > 0)
	{
		console.gotoxy(4, 7);
		console.print("\x01n\x01b\x01hPlaylist: \x01w" + pPlaylistName + "  \x01bTrack \x01w" + pTrackNum + "\x01b of \x01w" + pTrackCount);
	}

	console.gotoxy(4, 20);
	console.print("\x01n\x01b\x01hStatus: \x01g" + pStatus + "\x01n");
	DrawPlaybackMeters();
	DrawPlaybackHelpLine(pStatus == "FINISHED");
	console.gotoxy(1, gBottomBorderRow);
	DisplayBottomScreenBorder();
}

// Draws the current playback volume on the equalizer screen.
function DrawPlaybackMeters()
{
	if (gUsingRIP)
	{
		DrawPlaybackMetersRIP();
		return;
	}
	console.gotoxy(40, 20);
	console.print("\x01n\x01b\x01hVolume: \x01w" + gPlaybackVolume + "%\x01n   ");
}

// Draws the playback hotkey help line.
//
// Parameters:
//  pFinished: Boolean - If true, the help line shows Q/ESC=Back.  Otherwise
//             it shows the volume, pause, help, and stop keys.
function DrawPlaybackHelpLine(pFinished)
{
	if (gUsingRIP)
	{
		DrawPlaybackHelpLineRIP(pFinished);
		return;
	}
	console.gotoxy(1, 21);
	if (pFinished)
	{
		console.print(CenterText("\x01n\x01h\x01k?\x01n\x01c=Help  \x01h\x01kQ/ESC\x01n\x01c=Back\x01n", console.screen_columns));
		return;
	}
	var pauseLabel = gPlaybackPaused ? "Resume" : "Pause";
	console.print(CenterText("\x01n\x01h\x01kUp/Dn\x01n\x01c=Vol \x01h\x01kPg\x01n\x01c=Vol20 \x01h\x01kHome\x01n\x01c=Start \x01h\x01kEnd\x01n\x01c=End \x01h\x01kL/R\x01n\x01c=5s \x01h\x01kV\x01n\x01c=50% \x01h\x01kP\x01n\x01c=" + pauseLabel + " \x01h\x01k?\x01n\x01c=Help \x01h\x01kQ\x01n\x01c=Stop\x01n", console.screen_columns));
}

// Draws the left and right speaker cabinets and the stereo label.
// The stereo label sits below the left audio level bar and above Status,
// left-aligned with both.
function DrawDeckFrame()
{
	var left = 3;
	var right = 43;
	var top = 8;
	DrawSpeakerCabinet(left, top, "LEFT");
	DrawSpeakerCabinet(right, top, "RIGHT");

	console.gotoxy(4, 19);
	console.print("\x01n\x01h\x01y" + CP437_BEAMED_EIGHTH_NOTES + " STEREO " + CP437_EIGHTH_NOTE + "\x01n");
}

// Draws one speaker cabinet on the equalizer screen.
//
// Parameters:
//  pX: The left column of the cabinet.
//  pY: The top row of the cabinet.
//  pLabel: The cabinet label, such as "LEFT" or "RIGHT".
function DrawSpeakerCabinet(pX, pY, pLabel)
{
	var width = 34;
	console.gotoxy(pX, pY);
	console.print("\x01n\x01b\x01h" + CP437_BOX_DRAWINGS_UPPER_LEFT_DOUBLE + strRepeat(CP437_BOX_DRAWINGS_HORIZONTAL_DOUBLE, width - 2) + CP437_BOX_DRAWINGS_UPPER_RIGHT_DOUBLE);
	for (var row = 1; row <= EQ_HEIGHT; ++row)
	{
		console.gotoxy(pX, pY + row);
		console.print("\x01n\x01b\x01h" + CP437_BOX_DRAWINGS_DOUBLE_VERTICAL + strRepeat(" ", width - 2) + CP437_BOX_DRAWINGS_DOUBLE_VERTICAL);
	}
	console.gotoxy(pX, pY + EQ_HEIGHT + 1);
	console.print("\x01n\x01b\x01h" + CP437_BOX_DRAWINGS_LOWER_LEFT_DOUBLE + strRepeat(CP437_BOX_DRAWINGS_HORIZONTAL_DOUBLE, width - 2) + CP437_BOX_DRAWINGS_LOWER_RIGHT_DOUBLE);
	console.gotoxy(pX + 2, pY);
	console.print("\x01n\x01h\x01c " + pLabel + " \x01n");
}

// Creates the initial equalizer bar state for one channel.
//
// Return value: An array of bar objects with height and target properties.
function MakeEqState()
{
	var bars = [];
	for (var i = 0; i < EQ_BANDS; ++i)
	{
		bars.push({
			height: 1 + Math.floor(Math.random() * EQ_HEIGHT),
			target: 1 + Math.floor(Math.random() * EQ_HEIGHT)
		});
	}
	return bars;
}

// Moves each equalizer bar one step toward its current target height.
//
// Parameters:
//  pBars: The equalizer bar array to update.
function StepEq(pBars)
{
	for (var i = 0; i < pBars.length; ++i)
	{
		if (Math.random() < 0.35)
			pBars[i].target = 1 + Math.floor(Math.random() * EQ_HEIGHT);
		if (pBars[i].height < pBars[i].target)
			++pBars[i].height;
		else if (pBars[i].height > pBars[i].target)
			--pBars[i].height;
	}
}

// Draws the left and right equalizer bars.
//
// Parameters:
//  pLeftBars: The left-channel bar array.
//  pRightBars: The right-channel bar array.
function DrawEqualizerBars(pLeftBars, pRightBars)
{
	if (gUsingRIP)
	{
		DrawEqualizerBarsRIP(pLeftBars, pRightBars);
		return;
	}
	DrawOneEq(4, 9, pLeftBars);
	DrawOneEq(44, 9, pRightBars);
}

// Draws one equalizer display.
//
// Parameters:
//  pX: The left column of the first bar.
//  pY: The top row of the equalizer.
//  pBars: The bar array to draw.
function DrawOneEq(pX, pY, pBars)
{
	var colors = ["\x01n\x01g", "\x01n\x01g\x01h", "\x01n\x01c", "\x01n\x01c\x01h", "\x01n\x01y", "\x01n\x01y\x01h", "\x01n\x01r\x01h"];
	for (var band = 0; band < pBars.length; ++band)
	{
		var x = pX + (band * 2);
		for (var row = 0; row < EQ_HEIGHT; ++row)
		{
			var levelFromBottom = EQ_HEIGHT - row;
			console.gotoxy(x, pY + row);
			if (levelFromBottom <= pBars[band].height)
			{
				var colorIdx = Math.min(colors.length - 1, Math.floor((levelFromBottom - 1) * colors.length / EQ_HEIGHT));
				console.print(colors[colorIdx] + CP437_FULL_BLOCK + "\x01n");
			}
			else
				console.print("\x01n\x01k\x01h" + CP437_LIGHT_SHADE + "\x01n");
		}
	}
}

// Draws the left and right VU meters from the current equalizer heights.
//
// Parameters:
//  pLeftBars: The left-channel bar array.
//  pRightBars: The right-channel bar array.
function DrawVuMeters(pLeftBars, pRightBars)
{
	if (gUsingRIP)
	{
		DrawVuMetersRIP(pLeftBars, pRightBars);
		return;
	}
	DrawOneVu(4, 18, AverageHeight(pLeftBars));
	DrawOneVu(44, 18, AverageHeight(pRightBars));
}

// Draws one VU meter.
//
// Parameters:
//  pX: The left column of the meter.
//  pY: The row of the meter.
//  pLevel: The current average equalizer height.
function DrawOneVu(pX, pY, pLevel)
{
	var width = 30;
	var filled = Math.max(1, Math.round((pLevel / EQ_HEIGHT) * width));
	var meter = "";
	for (var i = 0; i < width; ++i)
	{
		if (i < filled)
			meter += (i > width * 0.8 ? "\x01n\x01r\x01h" : (i > width * 0.55 ? "\x01n\x01y\x01h" : "\x01n\x01g\x01h")) + CP437_FULL_BLOCK;
		else
			meter += "\x01n\x01k\x01h" + CP437_LIGHT_SHADE;
	}
	console.gotoxy(pX, pY);
	console.print(meter + "\x01n");
}

// Returns the average height of an equalizer bar array.
//
// Parameters:
//  pBars: The equalizer bar array.
//
// Return value: The average bar height.
function AverageHeight(pBars)
{
	var total = 0;
	for (var i = 0; i < pBars.length; ++i)
		total += pBars[i].height;
	return total / pBars.length;
}

// Draws the elapsed playback time on the equalizer screen.
//
// Parameters:
//  pSeconds: The elapsed time in seconds.
function DrawPlayTime(pSeconds)
{
	var total = Math.floor(pSeconds);
	var mins = Math.floor(total / 60);
	var secs = total % 60;
	if (gUsingRIP)
	{
		DrawPlayTimeRIP(mins, secs);
		return;
	}
	var text = "\x01n\x01b\x01hTime: \x01w" + mins + ":" + (secs < 10 ? "0" : "") + secs;
	console.gotoxy(60, 20);
	console.print(text + "\x01n");
}

// Draws the RIP playback screen.  The static chrome is drawn once, then
// later updates redraw only the fields that change.
//
// Parameters:
//  pFile: The track object being displayed.
//  pPlaylistName: The playlist filename, or an empty string for a single
//                 file.
//  pTrackNum: The 1-based track number when a playlist is playing.
//  pTrackCount: The number of tracks in the playlist.
//  pStatus: The status text to display.
function DrawEqualizerScreenRIP(pFile, pPlaylistName, pTrackNum, pTrackCount, pStatus)
{
	ClearRIPScreen();
	DrawRIPScreenBars();
	DrawRIPCenteredText("HI-FI STEREO", 18, RIP_FONT_COMPLEX, 1, RIP_COLOR_LT_MAGENTA);

	var title = pFile.name;
	if (title.length > 42)
		title = title.substr(0, 41) + "...";
	DrawRIPText("Now playing: " + title, 24, 38, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
	DrawRIPText("Type: " + pFile.type + "    Size: " + FileSizeText(pFile.size), 24, 50, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
	DrawRIPText("Timestamp: " + FileTimestampText(pFile.time), 24, 62, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
	if (pPlaylistName && pPlaylistName.length > 0)
		DrawRIPText("Playlist: " + pPlaylistName + "   Track " + pTrackNum + " of " + pTrackCount, 24, 74, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);

	DrawRIPSpeakerCabinet(28, RIP_EQ_CABINET_Y, 270, RIP_EQ_CABINET_H, "LEFT");
	DrawRIPSpeakerCabinet(342, RIP_EQ_CABINET_Y, 270, RIP_EQ_CABINET_H, "RIGHT");
	DrawRIPCenteredText("STEREO", 250, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);

	gRIPPlayDraw.leftHeights = [];
	gRIPPlayDraw.rightHeights = [];
	gRIPPlayDraw.leftVu = -1;
	gRIPPlayDraw.rightVu = -1;
	gRIPPlayDraw.lastTimeText = "";
	gRIPPlayDraw.lastVolume = -1;

	DrawRIPText("Status: " + pStatus, 24, 272, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_GREEN);
	DrawPlaybackMetersRIP();
	DrawPlaybackHelpLineRIP(pStatus == "FINISHED");
}

// Draws one RIP speaker cabinet.
//
// Parameters:
//  pX: The left pixel column of the cabinet.
//  pY: The top pixel row of the cabinet.
//  pW: The cabinet width in pixels.
//  pH: The cabinet height in pixels.
//  pLabel: The cabinet label, such as "LEFT" or "RIGHT".
function DrawRIPSpeakerCabinet(pX, pY, pW, pH, pLabel)
{
	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_DK_GRAY)
	        + RIPBarNumeric(pX, pY, pX + pW - 1, pY + pH - 1)
	        + RIPFillStyleNumeric(1, RIP_COLOR_LT_CYAN)
	        + RIPBarNumeric(pX, pY, pX + pW - 1, pY + 1)
	        + RIPBarNumeric(pX, pY, pX + 1, pY + pH - 1)
	        + RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(pX + 8, pY + 18, pX + pW - 9, pY + pH - 28)
	        + RIPFillStyleNumeric(1, RIP_COLOR_BLUE)
	        + RIPBarNumeric(pX, pY + pH - 2, pX + pW - 1, pY + pH - 1)
	        + RIPBarNumeric(pX + pW - 2, pY, pX + pW - 1, pY + pH - 1)
	        + RIPNoMore());
	DrawRIPText(pLabel, pX + 10, pY + 4, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
}

// Draws the RIP playback volume if it changed since the last update.
function DrawPlaybackMetersRIP()
{
	if (gRIPPlayDraw.lastVolume == gPlaybackVolume)
		return;
	gRIPPlayDraw.lastVolume = gPlaybackVolume;
	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(250, 270, 430, 284)
	        + RIPNoMore());
	DrawRIPText("Volume: " + gPlaybackVolume + "%", 250, 272, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
}

// Draws the RIP playback hotkey help line.
//
// Parameters:
//  pFinished: Boolean - If true, the help line shows Q/ESC=Back.
function DrawPlaybackHelpLineRIP(pFinished)
{
	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(16, 298, 624, 316)
	        + RIPNoMore());
	if (pFinished)
		DrawRIPCenteredText("?=Help   Q/ESC=Back", 302, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
	else
	{
		var pauseLabel = gPlaybackPaused ? "Resume" : "Pause";
		DrawRIPCenteredText("Up/Dn=Vol Pg=Vol20 Home=Start End=End L/R=5s V=50% P=" + pauseLabel + " ?=Help Q=Stop", 302, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
	}
}

// Draws the RIP equalizer bars.  Only bars whose height changed are
// redrawn, so the playback animation stays small and fast.
//
// Parameters:
//  pLeftBars: The left-channel bar array.
//  pRightBars: The right-channel bar array.
function DrawEqualizerBarsRIP(pLeftBars, pRightBars)
{
	DrawOneEqRIP(40, 112, RIP_EQ_INNER_BOTTOM, pLeftBars, gRIPPlayDraw.leftHeights);
	DrawOneEqRIP(354, 112, RIP_EQ_INNER_BOTTOM, pRightBars, gRIPPlayDraw.rightHeights);
}

// Draws one RIP equalizer display, updating only changed bars.
//
// Parameters:
//  pX: The left pixel column of the first bar.
//  pY: The top pixel row of the equalizer area.
//  pBottom: The bottom pixel row of the cabinet rectangle.
//  pBars: The bar array to draw.
//  pPrevHeights: The previously drawn bar heights.  This array is updated.
function DrawOneEqRIP(pX, pY, pBottom, pBars, pPrevHeights)
{
	var colors = [RIP_COLOR_GREEN, RIP_COLOR_LT_GREEN, RIP_COLOR_CYAN, RIP_COLOR_LT_CYAN, RIP_COLOR_YELLOW, RIP_COLOR_LT_RED, RIP_COLOR_RED];
	var barW = 14;
	var gap = 4;
	var bottom = pBottom;
	var maxH = bottom - pY;
	var rip = "";
	for (var band = 0; band < pBars.length; ++band)
	{
		var height = pBars[band].height;
		if (pPrevHeights[band] === height)
			continue;
		pPrevHeights[band] = height;
		var x = pX + (band * (barW + gap));
		rip += RIPFillStyleNumeric(1, RIP_COLOR_BLACK);
		rip += RIPBarNumeric(x, pY, x + barW - 1, bottom);
		var filled = Math.max(1, Math.round((height / EQ_HEIGHT) * maxH));
		var colorIdx = Math.min(colors.length - 1, Math.floor((height - 1) * colors.length / EQ_HEIGHT));
		rip += RIPFillStyleNumeric(1, colors[colorIdx]);
		rip += RIPBarNumeric(x, bottom - filled + 1, x + barW - 1, bottom);
	}
	if (rip.length > 0)
		SendRIP(rip + RIPNoMore());
}

// Draws the RIP VU meters if the average bar heights changed.
//
// Parameters:
//  pLeftBars: The left-channel bar array.
//  pRightBars: The right-channel bar array.
function DrawVuMetersRIP(pLeftBars, pRightBars)
{
	var leftLevel = AverageHeight(pLeftBars);
	var rightLevel = AverageHeight(pRightBars);
	if (gRIPPlayDraw.leftVu != leftLevel)
	{
		gRIPPlayDraw.leftVu = leftLevel;
		DrawOneVuRIP(40, 222, leftLevel);
	}
	if (gRIPPlayDraw.rightVu != rightLevel)
	{
		gRIPPlayDraw.rightVu = rightLevel;
		DrawOneVuRIP(354, 222, rightLevel);
	}
}

// Draws one RIP VU meter.
//
// Parameters:
//  pX: The left pixel column of the meter.
//  pY: The top pixel row of the meter.
//  pLevel: The current average equalizer height.
function DrawOneVuRIP(pX, pY, pLevel)
{
	var width = 214;
	var filled = Math.max(4, Math.round((pLevel / EQ_HEIGHT) * width));
	var color = RIP_COLOR_LT_GREEN;
	if (pLevel > EQ_HEIGHT * 0.8)
		color = RIP_COLOR_LT_RED;
	else if (pLevel > EQ_HEIGHT * 0.55)
		color = RIP_COLOR_YELLOW;
	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(pX, pY, pX + width - 1, pY + 10)
	        + RIPFillStyleNumeric(1, color)
	        + RIPBarNumeric(pX, pY, pX + filled - 1, pY + 10)
	        + RIPNoMore());
}

// Draws the RIP elapsed playback time if the displayed second changed.
//
// Parameters:
//  pMins: The elapsed minutes.
//  pSecs: The elapsed seconds.
function DrawPlayTimeRIP(pMins, pSecs)
{
	var text = "Time: " + pMins + ":" + (pSecs < 10 ? "0" : "") + pSecs;
	if (gRIPPlayDraw.lastTimeText == text)
		return;
	gRIPPlayDraw.lastTimeText = text;
	SendRIP(RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
	        + RIPBarNumeric(470, 270, 620, 284)
	        + RIPNoMore());
	DrawRIPText(text, 470, 272, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
}

// Displays a playback error message and pauses.
//
// Parameters:
//  pMsg: The error message to display.
function ShowPlayError(pMsg)
{
	if (gUsingRIP)
	{
		ShowRIPMessage([pMsg]);
		return;
	}
	console.attributes = "N";
	console.gotoxy(1, 22);
	console.print("\x01n\x01h\x01y" + pMsg + "\x01n");
	console.crlf();
	console.pause();
}

// Finds a file by listing its directory with directory() and matching the
// filename without regard to case.
//
// Parameters:
//  pPath: The requested path/filename.
//
// Return value: The real path/filename from directory(), or an empty string
//               if no match is found.
function FindFileByDirectoryListing(pPath)
{
	if (typeof(pPath) !== "string" || pPath.length == 0)
		return "";

	var path = String(pPath).replace(/\\/g, "/");
	var slash = path.lastIndexOf("/");
	var dir = (slash >= 0 ? path.substr(0, slash + 1) : "");
	var wanted = (slash >= 0 ? path.substr(slash + 1) : path);
	if (wanted.length == 0)
		return "";

	var entries = ListDirectory((dir.length > 0 ? dir : "./") + "*");
	var wantedLower = wanted.toLowerCase();
	for (var i = 0; i < entries.length; ++i)
	{
		if (file_isdir(entries[i]))
			continue;
		if (file_getname(entries[i]).toLowerCase() == wantedLower)
			return entries[i];
	}
	return "";
}

// Removes trailing slash characters from a path.
//
// Parameters:
//  pPath: The path to clean.
//
// Return value: The path without a trailing slash.
function StripTrailingSlash(pPath)
{
	var path = String(pPath);
	while (path.length > 1 && (path.charAt(path.length - 1) == "/" || path.charAt(path.length - 1) == "\\"))
		path = path.substr(0, path.length - 1);
	return path;
}

// Formats a file timestamp as YYYY-MM-DD HH:mm.
//
// Parameters:
//  pTime: The file timestamp in time_t format.
//
// Return value: The formatted timestamp, or "unknown" if the timestamp is
//               missing or invalid.
function FileTimestampText(pTime)
{
	var timestamp = parseInt(pTime, 10);
	if (isNaN(timestamp) || timestamp < 0)
		return "unknown";
	if (typeof(strftime) === "function")
		return strftime("%Y-%m-%d %H:%M", timestamp);
	var dateObj = new Date(timestamp * 1000);
	var year = dateObj.getFullYear();
	var month = dateObj.getMonth() + 1;
	var day = dateObj.getDate();
	var hour = dateObj.getHours();
	var minute = dateObj.getMinutes();
	return year + "-" + (month < 10 ? "0" : "") + month + "-" + (day < 10 ? "0" : "") + day
		+ " " + (hour < 10 ? "0" : "") + hour + ":" + (minute < 10 ? "0" : "") + minute;
}

// Formats a file size for display.
//
// Parameters:
//  pSize: The file size in bytes.
//
// Return value: A short size string such as "92B" or "12K".
function FileSizeText(pSize)
{
	if (typeof(file_size_str) === "function")
		return file_size_str(pSize);
	if (pSize < 1024)
		return pSize + "B";
	return Math.round(pSize / 1024) + "K";
}

// Runs the virtual MIDI keyboard until the user leaves it.
//
// Return value: MAIN_MENU.
function DoVirtualKeyboard()
{
	if (!gAudioCaps.midi)
	{
		ShowKeyboardNeedsMidi();
		return MAIN_MENU;
	}

	StopAllPlayback();
	ReadKeyboardActions.leftover = "";
	ReadKeyboardActions.partialWaits = 0;
	var oldPassthru = console.ctrlkey_passthru;
	console.ctrlkey_passthru = -1;
	console.line_counter = 0;
	var state = {
		program: 0,
		baseNote: KEYBOARD_HOME_NOTE,
		melodicBase: KEYBOARD_HOME_NOTE,
		drumBase: KEYBOARD_DRUM_HOME_NOTE,
		drums: false,
		lastText: ""
	};
	var model = null;
	var layoutKey = "";
	var fullDraw = true;

	while (bbs.online && !js.terminated && !console.aborted)
	{
		var whiteCount = KeyboardWhiteKeyCount();
		state.baseNote = ClampKeyboardBase(state.baseNote, whiteCount);
		var nextLayout = (gUsingRIP ? "rip:" : "ansi:")
			+ console.screen_columns + "x" + console.screen_rows + ":"
			+ whiteCount + ":" + state.baseNote
			+ (state.drums ? ":d" : ":m");
		if (model == null || nextLayout != layoutKey)
		{
			model = BuildKeyboardModel(state.baseNote, whiteCount, state.drums);
			layoutKey = nextLayout;
			fullDraw = true;
		}
		if (fullDraw)
		{
			DrawKeyboardScreen(model, state);
			fullDraw = false;
		}
		ReleaseExpiredKeyboardKeys(model);

		var actions = ReadKeyboardActions(40, model);
		var actionIdx;
		for (actionIdx = 0; actionIdx < actions.length; ++actionIdx)
		{
			var action = actions[actionIdx];
			if (action == "quit")
			{
				StopAllPlayback();
				console.ctrlkey_passthru = oldPassthru;
				return MAIN_MENU;
			}
			if (action == "help")
			{
				ShowHelpScreen("main");
				console.ctrlkey_passthru = -1;
				fullDraw = true;
				break;
			}
			if (action == "volume-up")
				AdjustPlaybackVolume(MUSIC_CHAN, VOLUME_STEP);
			else if (action == "volume-down")
				AdjustPlaybackVolume(MUSIC_CHAN, -VOLUME_STEP);
			else if (action == "volume-page-up")
				AdjustPlaybackVolume(MUSIC_CHAN, PAGE_VOLUME_STEP);
			else if (action == "volume-page-down")
				AdjustPlaybackVolume(MUSIC_CHAN, -PAGE_VOLUME_STEP);
			else if (action == "volume-default")
			{
				gPlaybackVolume = DEFAULT_VOLUME;
				SetChannelVolume(MUSIC_CHAN, gPlaybackVolume);
			}
			else if (action == "sound-prev")
			{
				state.program -= 1;
				if (state.program < 0)
					state.program = GMInstrumentCount() - 1;
			}
			else if (action == "sound-next")
			{
				state.program += 1;
				if (state.program >= GMInstrumentCount())
					state.program = 0;
			}
			else if (action == "sound-menu")
			{
				ChooseKeyboardSound(model, state);
				break;
			}
			else if (action == "toggle-drums")
			{
				if (state.drums)
					state.drumBase = state.baseNote;
				else
					state.melodicBase = state.baseNote;
				state.drums = !state.drums;
				state.baseNote = (state.drums ? state.drumBase : state.melodicBase);
				state.lastText = "";
				console.write("\x1b_SyncTERM:A;Flush;C=" + MUSIC_CHAN + "\x1b\\");
				fullDraw = true;
				break;
			}
			else if (action == "octave-down")
				state.baseNote -= 12;
			else if (action == "octave-up")
				state.baseNote += 12;
			else if (action == "octave-home")
				state.baseNote = (state.drums ? KEYBOARD_DRUM_HOME_NOTE : KEYBOARD_HOME_NOTE);
			else if (action != null && action.type == "note")
				PressKeyboardKey(model, state, action.key);

			if (action == "octave-down" || action == "octave-up" || action == "octave-home")
			{
				fullDraw = true;
				break;
			}
			if (action == "volume-up" || action == "volume-down"
				|| action == "volume-page-up" || action == "volume-page-down"
				|| action == "volume-default" || action == "sound-prev"
				|| action == "sound-next")
				DrawKeyboardStatus(model, state);
		}
	}

	StopAllPlayback();
	console.ctrlkey_passthru = oldPassthru;
	return MAIN_MENU;
}

// Opens a lightbar list of General MIDI sounds.  The list covers the lower
// part of the piano.  After the user chooses a sound or cancels, the rows
// from the list downward are drawn again.  The title above the list stays.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.  Its program is updated when the
//          user chooses a sound.
function ChooseKeyboardSound(pModel, pState)
{
	var place = KeyboardSoundMenuPlace();
	var oldPassthru = console.ctrlkey_passthru;
	console.line_counter = 0;
	// Let Synchronet translate arrow keys for the lightbar menu.  The piano
	// screen passes those keys through so it can read them itself.
	console.ctrlkey_passthru = 0;
	PrintCenteredRow(place.promptRow, "\x01n\x01h\x01cChoose a sound    \x01n\x01cEnter selects    ESC cancels");

	var menu = new DDLightbarMenu(place.x, place.topRow, place.width, place.height);
	menu.scrollbarEnabled = true;
	menu.ampersandHotkeysInItems = false;
	menu.colors.itemColor = "\x01n\x01w";
	menu.colors.selectedItemColor = "\x01n\x01" + "4\x01w\x01h";
	var program;
	var soundCount = GMInstrumentCount();
	for (program = 0; program < soundCount; ++program)
		menu.Add(GMInstrumentName(program), program);
	menu.SetSelectedItemIdx(pState.program);
	menu.AddAdditionalQuitKeys("qQ");
	var choice = menu.GetVal(true);
	console.ctrlkey_passthru = oldPassthru;
	if (typeof(choice) === "number")
		pState.program = choice;
	RestoreKeyboardFromRow(pModel, pState, place.promptRow);
}

// Chooses where the sound list is drawn.  It starts under the status lines
// and stays short of the last screen row.
//
// Return value: An object with x, width, promptRow, topRow, height, and
//               bottomRow.  Rows and x are 1-based.
function KeyboardSoundMenuPlace()
{
	var cols = console.screen_columns;
	if (typeof(cols) !== "number" || cols < 20)
		cols = 80;
	var rows = console.screen_rows;
	if (typeof(rows) !== "number" || rows < 8)
		rows = 24;
	var nameWidth = 0;
	var program;
	var soundCount = GMInstrumentCount();
	for (program = 0; program < soundCount; ++program)
	{
		var nameLen = GMInstrumentName(program).length;
		if (nameLen > nameWidth)
			nameWidth = nameLen;
	}
	var width = nameWidth + 1;
	if (width > cols - 2)
		width = cols - 2;
	if (width < 16)
		width = 16;
	var x = Math.floor((cols - width) / 2) + 1;
	if (x < 1)
		x = 1;
	var promptRow = 5;
	var topRow = promptRow + 1;
	var height = rows - topRow;
	if (height > 14)
		height = 14;
	if (height < 4)
	{
		height = rows - 3;
		if (height < 3)
			height = 3;
		topRow = rows - height;
		promptRow = topRow - 1;
		if (promptRow < 1)
			promptRow = 1;
	}
	return {
		x: x,
		width: width,
		promptRow: promptRow,
		topRow: topRow,
		height: height,
		bottomRow: topRow + height - 1
	};
}

// Draws the keyboard again from one row downward, after the sound list
// closes.  Rows above that stay as they are.  The sound and volume lines
// are updated because the selected sound may have changed.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
//  pTopRow: The first 1-based row to draw again.
function RestoreKeyboardFromRow(pModel, pState, pTopRow)
{
	if (gUsingRIP)
	{
		RestoreRIPKeyboardFromRow(pModel, pState, pTopRow);
		return;
	}
	var rows = console.screen_rows;
	var y;
	for (y = pTopRow; y <= rows; ++y)
	{
		console.gotoxy(1, y);
		console.cleartoeol("\x01n");
	}
	DrawAnsiPiano(pModel, pTopRow);
	DrawAnsiKeyboardHelp(pModel);
	DrawKeyboardStatus(pModel, pState);
}

// Fills the RIP area from one text row downward and draws the piano keys,
// help, and status that belong in that area.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
//  pTopRow: The first 1-based text row to draw again.
function RestoreRIPKeyboardFromRow(pModel, pState, pTopRow)
{
	var row;
	var rowCount = console.screen_rows;
	if (typeof(rowCount) !== "number" || rowCount < pTopRow)
		rowCount = pTopRow;
	for (row = pTopRow; row <= rowCount; ++row)
	{
		console.gotoxy(1, row);
		console.cleartoeol("\x01n");
	}
	var cellH = KeyboardRIPCellHeight();
	var y0 = (pTopRow - 1) * cellH;
	if (y0 < 36)
		y0 = 36;
	var y1 = gRIP.BOTTOM_BAR_Y - 1;
	SendRIP(RIPKillMouseFields()
		+ RIPViewportNumeric(0, 0, gRIP.SCREEN_W - 1, gRIP.SCREEN_H - 1)
		+ RIPWriteMode(0)
		+ RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
		+ RIPBarNumeric(0, y0, gRIP.SCREEN_W - 1, y1)
		+ RIPNoMore());
	var i;
	for (i = 0; i < pModel.whiteKeys.length; ++i)
	{
		if (pModel.whiteKeys[i].y1 >= y0)
			DrawRIPKeyboardKey(pModel.whiteKeys[i]);
	}
	for (i = 0; i < pModel.blackKeys.length; ++i)
	{
		if (pModel.blackKeys[i].y1 >= y0 && pModel.blackKeys[i].y0 <= y1)
			DrawRIPKeyboardKey(pModel.blackKeys[i]);
	}
	if ((286 + 8) >= y0)
		DrawRIPCenteredText("= Drums    / Sound    Left/Right Octave    Up/Down Volume    PgUp/PgDn Volume", 286, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);
	if ((302 + 8) >= y0)
		DrawRIPCenteredText("V Default volume    ? Help    Q/ESC Back    Labeled keys play notes", 302, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_GRAY);
	DrawRIPKeyboardStatus(pModel, pState);
}

// Returns the RIP text-cell height for the 640x350 screen.
//
// Return value: The cell height in pixels.
function KeyboardRIPCellHeight()
{
	var rows = console.screen_rows;
	if (typeof(rows) !== "number" || rows < 1)
		rows = 25;
	var cellH = Math.floor(gRIP.SCREEN_H / rows);
	if (cellH < 8)
		cellH = 8;
	return cellH;
}

// Tells the user this terminal cannot play the virtual keyboard.
function ShowKeyboardNeedsMidi()
{
	if (gUsingRIP)
	{
		ShowRIPMessage([
			"Virtual MIDI Keyboard needs SyncTERM MIDI.",
			"This terminal did not report MIDI support."
		]);
		return;
	}
	console.attributes = "N";
	console.clear("N");
	console.crlf();
	console.print("\x01n\x01h\x01yVirtual MIDI Keyboard\x01n");
	console.crlf();
	console.crlf();
	console.print("\x01n\x01wThis screen plays notes through SyncTERM MIDI.\x01n");
	console.crlf();
	console.print("\x01n\x01wThis terminal did not report MIDI support.\x01n");
	console.crlf();
	console.crlf();
	console.pause();
}

// Highlights one piano key and plays its MIDI note.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
//  pKey: The piano key to play.
function PressKeyboardKey(pModel, pState, pKey)
{
	pKey.litUntil = system.timer + 0.5;
	RedrawKeyboardKey(pModel, pKey);
	var playedName = (pKey.playedName != null ? pKey.playedName : pKey.noteName);
	pState.lastText = playedName;
	DrawKeyboardStatus(pModel, pState);
	var program = (pState.drums ? 0 : pState.program);
	var channel = (pState.drums ? KEYBOARD_DRUM_CHANNEL : 0);
	if (!PlayKeyboardNote(program, pKey.midi, channel))
	{
		pState.lastText = playedName + " (not played)";
		DrawKeyboardStatus(pModel, pState);
	}
}

// Restores piano keys whose highlight time has passed.
//
// Parameters:
//  pModel: The keyboard model.
function ReleaseExpiredKeyboardKeys(pModel)
{
	var now = system.timer;
	var i;
	for (i = 0; i < pModel.keys.length; ++i)
	{
		var key = pModel.keys[i];
		if (key.litUntil > 0 && key.litUntil <= now)
		{
			key.litUntil = 0;
			RedrawKeyboardKey(pModel, key);
		}
	}
}

// Draws the whole keyboard screen for the active terminal type.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
function DrawKeyboardScreen(pModel, pState)
{
	if (gUsingRIP)
		DrawRIPKeyboardScreen(pModel, pState);
	else
		DrawAnsiKeyboardScreen(pModel, pState);
}

// Redraws the sound, volume, range, and last-note lines.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
function DrawKeyboardStatus(pModel, pState)
{
	if (gUsingRIP)
		DrawRIPKeyboardStatus(pModel, pState);
	else
	{
		PrintCenteredRow(2, KeyboardSoundText(pState));
		PrintCenteredRow(3, KeyboardInfoText(pModel, pState));
	}
}

// Redraws one piano key in its current highlight color.  On RIP, a white
// key is redrawn first and any black key that overlaps it is drawn again
// so the black key stays on top.
//
// Parameters:
//  pModel: The keyboard model.
//  pKey: The piano key to redraw.
function RedrawKeyboardKey(pModel, pKey)
{
	if (gUsingRIP)
	{
		DrawRIPKeyboardKey(pKey);
		if (!pKey.black)
		{
			var i;
			for (i = 0; i < pModel.blackKeys.length; ++i)
			{
				var black = pModel.blackKeys[i];
				if (black.x0 <= pKey.x1 && black.x1 >= pKey.x0)
					DrawRIPKeyboardKey(black);
			}
		}
		return;
	}
	DrawAnsiKeyboardKey(pKey);
}

// Draws the ANSI/CP437 keyboard screen.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
function DrawAnsiKeyboardScreen(pModel, pState)
{
	console.clear("N");
	PrintCenteredRow(1, "\x01n\x01h\x01cVirtual MIDI Keyboard");
	DrawKeyboardStatus(pModel, pState);
	DrawAnsiPiano(pModel);
	DrawAnsiKeyboardHelp(pModel);
}

// Draws the two help lines at the bottom of the ANSI keyboard screen.
//
// Parameters:
//  pModel: The keyboard model.  The piano position keeps the help below it.
function DrawAnsiKeyboardHelp(pModel)
{
	var helpY = console.screen_rows - 1;
	if (pModel != null && helpY < pModel.originY + pModel.pianoRows)
		helpY = pModel.originY + pModel.pianoRows;
	if (helpY >= console.screen_rows)
		helpY = console.screen_rows - 1;
	if (helpY < 1)
		helpY = 1;
	PrintCenteredRow(helpY, "\x01n\x01h\x01c=\x01n\x01c Drums   \x01h/\x01n\x01c Sound   \x01hLeft/Right\x01n\x01c Octave   \x01hUp/Dn\x01n\x01c Volume   \x01hPgUp/PgDn\x01n\x01c Volume");
	if (helpY + 1 <= console.screen_rows)
		PrintCenteredRow(helpY + 1, "\x01n\x01h\x01cV\x01n\x01c Default volume   \x01h?\x01n\x01c Help   \x01hQ/ESC\x01n\x01c Back   Play the labeled keys");
}

// Draws the RIP keyboard screen.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
function DrawRIPKeyboardScreen(pModel, pState)
{
	ClearRIPScreen();
	DrawRIPScreenBars();
	DrawRIPCenteredLabel("Virtual MIDI Keyboard", 16, 22, RIP_FONT_COMPLEX, 1, RIP_COLOR_LT_CYAN);
	DrawRIPKeyboardStatus(pModel, pState);
	var i;
	for (i = 0; i < pModel.whiteKeys.length; ++i)
		DrawRIPKeyboardKey(pModel.whiteKeys[i]);
	for (i = 0; i < pModel.blackKeys.length; ++i)
		DrawRIPKeyboardKey(pModel.blackKeys[i]);
	DrawRIPCenteredText("= Drums    / Sound    Left/Right Octave    Up/Down Volume    PgUp/PgDn Volume", 286, RIP_FONT_DEFAULT, 1, RIP_COLOR_YELLOW);
	DrawRIPCenteredText("V Default volume    ? Help    Q/ESC Back    Labeled keys play notes", 302, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_GRAY);
}

// Clears and redraws the RIP sound and volume lines.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
function DrawRIPKeyboardStatus(pModel, pState)
{
	SendRIP(RIPWriteMode(0)
		+ RIPFillStyleNumeric(1, RIP_COLOR_BLACK)
		+ RIPBarNumeric(8, 38, 631, 70)
		+ RIPNoMore());
	DrawRIPCenteredText(KeyboardSoundPlain(pState), 42, RIP_FONT_DEFAULT, 1, RIP_COLOR_LT_CYAN);
	DrawRIPCenteredText(KeyboardInfoPlain(pModel, pState), 56, RIP_FONT_DEFAULT, 1, RIP_COLOR_WHITE);
}

// Draws one RIP piano key.  A played white key is yellow.  A played black
// key is light red with a yellow edge.
//
// Parameters:
//  pKey: The piano key to draw.
function DrawRIPKeyboardKey(pKey)
{
	var lit = (pKey.litUntil > system.timer);
	var rip = RIPWriteMode(0);
	if (pKey.black)
	{
		var border = (lit ? RIP_COLOR_YELLOW : RIP_COLOR_DK_GRAY);
		var fill = (lit ? RIP_COLOR_LT_RED : RIP_COLOR_BLACK);
		rip += RIPFillStyleNumeric(1, border);
		rip += RIPBarNumeric(pKey.x0, pKey.y0, pKey.x1, pKey.y1);
		if ((pKey.x1 - pKey.x0) > 2 && (pKey.y1 - pKey.y0) > 2)
		{
			rip += RIPFillStyleNumeric(1, fill);
			rip += RIPBarNumeric(pKey.x0 + 1, pKey.y0 + 1, pKey.x1 - 1, pKey.y1 - 1);
		}
	}
	else
	{
		var whiteFill = (lit ? RIP_COLOR_YELLOW : RIP_COLOR_WHITE);
		var edge = (lit ? RIP_COLOR_BROWN : RIP_COLOR_LT_GRAY);
		rip += RIPFillStyleNumeric(1, whiteFill);
		rip += RIPBarNumeric(pKey.x0, pKey.y0, pKey.bodyX1, pKey.y1);
		if (pKey.x1 > pKey.bodyX1)
		{
			rip += RIPFillStyleNumeric(1, edge);
			rip += RIPBarNumeric(pKey.bodyX1 + 1, pKey.y0, pKey.x1, pKey.y1);
		}
	}

	rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
	if (pKey.black)
		rip += RIPColorNumeric(lit ? RIP_COLOR_YELLOW : RIP_COLOR_WHITE);
	else
		rip += RIPColorNumeric(RIP_COLOR_BLACK);

	var bodyLeft = pKey.x0 + (pKey.black ? 1 : 0);
	var bodyRight = (pKey.black ? pKey.x1 - 1 : pKey.bodyX1);
	var bodyW = bodyRight - bodyLeft + 1;
	if (bodyW < 8)
		bodyW = 8;
	var note = RIPSafeText(pKey.noteName);
	var label = RIPSafeText(pKey.keyLabel);
	if (bodyW >= (note.length * 8))
	{
		var noteX = bodyLeft + Math.floor((bodyW - (note.length * 8)) / 2);
		var noteY = pKey.y1 - (pKey.black ? 20 : 22);
		if (noteY < pKey.y0 + 2)
			noteY = pKey.y0 + 2;
		rip += RIPTextXYNumeric(noteX, noteY, note);
	}
	if (bodyW >= (label.length * 8))
	{
		var labelX = bodyLeft + Math.floor((bodyW - (label.length * 8)) / 2);
		var labelY = pKey.y1 - 10;
		if (labelY < pKey.y0 + 2)
			labelY = pKey.y0 + 2;
		rip += RIPTextXYNumeric(labelX, labelY, label);
	}
	SendRIP(rip + RIPNoMore());
}

// Draws the ANSI/CP437 piano from the model's character grid.
//
// Parameters:
//  pModel: The keyboard model.
//  pMinRow: Optional 1-based screen row.  Piano rows above this are left
//           alone so a closed menu does not redraw the whole piano.
function DrawAnsiPiano(pModel, pMinRow)
{
	var minRow = (typeof(pMinRow) === "number" ? pMinRow : 1);
	var gapAttr = "\x01n\x010";
	var r;
	var c;
	for (r = 0; r < pModel.pianoRows; ++r)
	{
		if ((pModel.originY + r) < minRow)
			continue;
		console.gotoxy(pModel.originX, pModel.originY + r);
		var runAttr = "";
		var runText = "";
		for (c = 0; c < pModel.gridW; ++c)
		{
			var cell = pModel.grid[r][c];
			var attr;
			var ch;
			if (cell == null)
			{
				attr = gapAttr;
				ch = " ";
			}
			else
			{
				attr = AnsiKeyboardAttr(cell.key.black, cell.key.litUntil > system.timer);
				ch = cell.ch;
			}
			if (attr != runAttr)
			{
				if (runText.length > 0)
					console.print(runAttr + runText);
				runAttr = attr;
				runText = "";
			}
			runText += ch;
		}
		if (runText.length > 0)
			console.print(runAttr + runText);
	}
	console.attributes = "N";
}

// Redraws one ANSI/CP437 piano key.
//
// Parameters:
//  pKey: The piano key to draw.
function DrawAnsiKeyboardKey(pKey)
{
	var attr = AnsiKeyboardAttr(pKey.black, pKey.litUntil > system.timer);
	var i = 0;
	while (i < pKey.cells.length)
	{
		var y = pKey.cells[i].y;
		var x = pKey.cells[i].x;
		var text = "";
		while (i < pKey.cells.length && pKey.cells[i].y == y && pKey.cells[i].x == (x + text.length))
		{
			text += pKey.cells[i].ch;
			++i;
		}
		console.gotoxy(x, y);
		console.print(attr + text);
	}
	console.attributes = "N";
}

// Returns the Synchronet attribute string for one piano key.
//
// Parameters:
//  pBlack: Boolean - true for a black key.
//  pLit: Boolean - true while the key is being played.
//
// Return value: The attribute string.
function AnsiKeyboardAttr(pBlack, pLit)
{
	// Played black keys use a red background.  Played white keys use a
	// yellow background.  Resting keys stay black and white.
	if (pBlack)
		return (pLit ? "\x01n\x01h\x011\x01w" : "\x01n\x01h\x010\x01w");
	return (pLit ? "\x01n\x01h\x013\x01k" : "\x01n\x017\x01k");
}

// Prints one centered screen row.  The rest of the row is cleared so a
// shorter status line does not leave the previous text behind.
//
// Parameters:
//  pY: The 1-based row.
//  pText: The text to print, including Synchronet attribute codes.
function PrintCenteredRow(pY, pText)
{
	var cols = console.screen_columns;
	if (typeof(cols) !== "number" || cols < 1)
		cols = 80;
	var text = pText;
	var visible = strip_ctrl(text).length;
	var field = cols - 1;
	if (field < 1)
		field = cols;
	if (visible > field)
	{
		text = "\x01n\x01h\x01c" + strip_ctrl(text).substr(0, field);
		visible = field;
	}
	var left = Math.floor((cols - visible) / 2);
	if (left < 1)
		left = 1;
	console.gotoxy(1, pY);
	console.cleartoeol("\x01n");
	console.gotoxy(left, pY);
	console.print(text);
}

// Builds the ANSI sound line.
//
// Parameters:
//  pState: The keyboard session state.
//
// Return value: The sound line, including Synchronet attribute codes.
function KeyboardSoundText(pState)
{
	var name = GMInstrumentName(pState.program);
	var text;
	if (pState.drums)
		text = "\x01n\x01h\x01cSound: \x01wDrums  \x01c=\x01n\x01c " + name;
	else
		text = "\x01n\x01h\x01cSound: \x01w" + name + "  \x01c=\x01n\x01c drums  \x01h/\x01n\x01c choose";
	if (strip_ctrl(text).length > console.screen_columns)
		text = "\x01n\x01h\x01cSound: \x01w" + (pState.drums ? "Drums" : name);
	return text;
}

// Builds the ANSI volume and range line.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
//
// Return value: The info line, including Synchronet attribute codes.
function KeyboardInfoText(pModel, pState)
{
	var last = (pState.lastText == "" ? "--" : pState.lastText);
	return "\x01n\x01h\x01cVolume: \x01w" + gPlaybackVolume
		+ "%  \x01cRange: \x01w" + MidiNoteName(pModel.low) + "-" + MidiNoteName(pModel.high)
		+ "  \x01cLast: \x01w" + last;
}

// Builds the RIP sound line.
//
// Parameters:
//  pState: The keyboard session state.
//
// Return value: The plain sound line.
function KeyboardSoundPlain(pState)
{
	var name = GMInstrumentName(pState.program);
	if (pState.drums)
		return "Sound: Drums    = " + name;
	return "Sound: " + name + "    = drums    / choose";
}

// Builds the RIP volume and range line.
//
// Parameters:
//  pModel: The keyboard model.
//  pState: The keyboard session state.
//
// Return value: The plain info line.
function KeyboardInfoPlain(pModel, pState)
{
	var last = (pState.lastText == "" ? "--" : pState.lastText);
	return "Volume: " + gPlaybackVolume + "%    Range: " + MidiNoteName(pModel.low)
		+ "-" + MidiNoteName(pModel.high) + "    Last: " + last;
}

// Builds the piano, key map, and on-screen layout for one octave window.
//
// Parameters:
//  pBaseNote: The MIDI note number of the leftmost white key.
//  pWhiteCount: The number of white keys to show.
//  pDrums: Boolean - true when the keys play the drum channel.  Drum keys
//          are labeled with short drum names.
//
// Return value: The keyboard model.
function BuildKeyboardModel(pBaseNote, pWhiteCount, pDrums)
{
	var whiteChars = "asdfghjkl;'zxcbnm,.ri";
	var blackChars = "wetyuop23567890";
	var whiteCount = pWhiteCount;
	if (whiteCount > whiteChars.length)
		whiteCount = whiteChars.length;
	if (whiteCount < 1)
		whiteCount = 1;
	var base = ClampKeyboardBase(pBaseNote, whiteCount);
	var whiteKeys = [];
	var blackKeys = [];
	var keys = [];
	var byChar = {};
	var i;
	for (i = 0; i < whiteCount; ++i)
	{
		var midi = base + WhiteKeyMidiOffset(i);
		var ch = whiteChars.charAt(i);
		var key = MakeKeyboardKey(midi, false, i, ch);
		ApplyDrumKeyName(key, pDrums);
		whiteKeys.push(key);
		keys.push(key);
		RememberKeyboardChar(byChar, ch, key);
	}
	var blackOrdinal = 0;
	for (i = 0; i < whiteCount; ++i)
	{
		if (!WhiteKeyHasBlack(i, whiteCount))
			continue;
		if (blackOrdinal >= blackChars.length)
			break;
		var blackChar = blackChars.charAt(blackOrdinal);
		blackOrdinal += 1;
		var blackMidi = whiteKeys[i].midi + 1;
		var blackKey = MakeKeyboardKey(blackMidi, true, i, blackChar);
		ApplyDrumKeyName(blackKey, pDrums);
		blackKeys.push(blackKey);
		keys.push(blackKey);
		RememberKeyboardChar(byChar, blackChar, blackKey);
	}

	var model = {
		base: base,
		whiteCount: whiteCount,
		whiteKeys: whiteKeys,
		blackKeys: blackKeys,
		keys: keys,
		byChar: byChar,
		low: whiteKeys[0].midi,
		high: whiteKeys[whiteKeys.length - 1].midi
	};
	if (gUsingRIP)
		LayoutRIPKeyboard(model);
	else
		LayoutAnsiKeyboard(model);
	return model;
}

// Creates one piano-key object.
//
// Parameters:
//  pMidi: The MIDI note number.
//  pBlack: Boolean - true for a black key.
//  pWhiteIndex: The white-key index this key belongs to.  For a black key
//               this is the white key to its left.
//  pChar: The keyboard character that plays the key.
//
// Return value: The key object.
function MakeKeyboardKey(pMidi, pBlack, pWhiteIndex, pChar)
{
	var label = pChar;
	if (pChar >= "a" && pChar <= "z")
		label = pChar.toUpperCase();
	return {
		midi: pMidi,
		black: pBlack,
		whiteIndex: pWhiteIndex,
		noteName: MidiNoteName(pMidi),
		playedName: MidiNoteName(pMidi),
		keyChar: pChar,
		keyLabel: label,
		cells: [],
		litUntil: 0
	};
}

// Records a keyboard character, and its uppercase letter, in the key map.
//
// Parameters:
//  pMap: The character-to-key map.
//  pChar: The character to record.
//  pKey: The piano key that character plays.
function RememberKeyboardChar(pMap, pChar, pKey)
{
	pMap[pChar] = pKey;
	if (pChar >= "a" && pChar <= "z")
		pMap[pChar.toUpperCase()] = pKey;
}

// Lays out CP437 piano cells.  White keys are four columns wide with a
// one-column gap.  Black keys sit across that gap.
//
// Parameters:
//  pModel: The keyboard model to update.
function LayoutAnsiKeyboard(pModel)
{
	var pianoRows = 7;
	if (typeof(console.screen_rows) !== "number" || console.screen_rows < 20)
		pianoRows = 6;
	var inner = 4;
	var stride = 5;
	var gridW = inner;
	if (pModel.whiteCount > 1)
		gridW = ((pModel.whiteCount - 1) * stride) + inner;
	var cols = console.screen_columns;
	if (typeof(cols) !== "number" || cols < 1)
		cols = 80;
	var originX = Math.floor((cols - gridW) / 2) + 1;
	if (originX < 1)
		originX = 1;
	var helpTop = console.screen_rows - 1;
	if (typeof(helpTop) !== "number" || helpTop < 6)
		helpTop = 23;
	var originY = 5;
	if ((originY + pianoRows) >= helpTop)
		originY = helpTop - pianoRows - 1;
	if (originY < 4)
		originY = 4;

	var grid = [];
	var r;
	var c;
	for (r = 0; r < pianoRows; ++r)
	{
		grid[r] = [];
		for (c = 0; c < gridW; ++c)
			grid[r][c] = null;
	}
	pModel.grid = grid;
	pModel.originX = originX;
	pModel.originY = originY;
	pModel.gridW = gridW;
	pModel.pianoRows = pianoRows;

	var nameRow = pianoRows - 3;
	var charRow = pianoRows - 2;
	if (nameRow < 0)
		nameRow = 0;
	if (charRow >= pianoRows)
		charRow = pianoRows - 1;

	function PutKeyboardCell(pRelX, pRelY, pCh, pKey)
	{
		if (pRelX < 0 || pRelX >= gridW || pRelY < 0 || pRelY >= pianoRows)
			return;
		var absX = originX + pRelX;
		var absY = originY + pRelY;
		var existing = grid[pRelY][pRelX];
		if (existing != null && existing.key != pKey)
		{
			var oldCells = existing.key.cells;
			var ci;
			for (ci = oldCells.length - 1; ci >= 0; --ci)
			{
				if (oldCells[ci].x == absX && oldCells[ci].y == absY)
					oldCells.splice(ci, 1);
			}
		}
		grid[pRelY][pRelX] = { ch: pCh, key: pKey };
		pKey.cells.push({ x: absX, y: absY, ch: pCh });
	}

	var i;
	for (i = 0; i < pModel.whiteKeys.length; ++i)
	{
		var key = pModel.whiteKeys[i];
		var x0 = i * stride;
		var nameChars = CenterKeyboardLabel(inner, key.noteName);
		var charChars = CenterKeyboardLabel(inner, key.keyLabel);
		for (r = 0; r < pianoRows; ++r)
		{
			for (c = 0; c < inner; ++c)
			{
				var ch = " ";
				if (r == nameRow)
					ch = nameChars[c];
				else if (r == charRow)
					ch = charChars[c];
				PutKeyboardCell(x0 + c, r, ch, key);
			}
		}
	}
	var blackRows = (pianoRows >= 6 ? 3 : 2);
	for (i = 0; i < pModel.blackKeys.length; ++i)
	{
		var black = pModel.blackKeys[i];
		var gapCol = (black.whiteIndex * stride) + inner;
		var bx = gapCol - 1;
		var noteChars = CenterKeyboardLabel(3, black.noteName);
		var keyChars = CenterKeyboardLabel(3, black.keyLabel);
		var br;
		var bc;
		for (br = 0; br < blackRows; ++br)
		{
			for (bc = 0; bc < 3; ++bc)
			{
				var bch = " ";
				if (br == 0)
					bch = noteChars[bc];
				else if (br == 1)
					bch = keyChars[bc];
				PutKeyboardCell(bx + bc, br, bch, black);
			}
		}
	}
}

// Lays out RIP piano rectangles across the 640-pixel RIP screen.
//
// Parameters:
//  pModel: The keyboard model to update.
function LayoutRIPKeyboard(pModel)
{
	var margin = 16;
	var avail = gRIP.SCREEN_W - (margin * 2);
	var keyW = Math.floor(avail / pModel.whiteCount);
	if (keyW < 8)
		keyW = 8;
	var pianoW = keyW * pModel.whiteCount;
	var origin = Math.floor((gRIP.SCREEN_W - pianoW) / 2);
	var top = 78;
	var bottom = 268;
	var blackBottom = top + Math.floor((bottom - top) * 0.58);
	var gap = (keyW >= 16 ? 2 : 1);
	var i;
	for (i = 0; i < pModel.whiteKeys.length; ++i)
	{
		var key = pModel.whiteKeys[i];
		key.x0 = origin + (i * keyW);
		key.x1 = key.x0 + keyW - 1;
		key.y0 = top;
		key.y1 = bottom;
		key.bodyX1 = key.x1 - gap;
		if (key.bodyX1 <= key.x0)
			key.bodyX1 = key.x1;
	}
	for (i = 0; i < pModel.blackKeys.length; ++i)
	{
		var black = pModel.blackKeys[i];
		var boundary = origin + ((black.whiteIndex + 1) * keyW);
		var blackW = Math.floor(keyW * 0.62);
		if (blackW < 6)
			blackW = 6;
		if (blackW > keyW - 2)
			blackW = keyW - 2;
		black.x0 = boundary - Math.floor(blackW / 2);
		black.x1 = black.x0 + blackW - 1;
		black.y0 = top;
		black.y1 = blackBottom;
		black.bodyX1 = black.x1;
	}
}

// Centers a label in a character cell and returns one character per column.
//
// Parameters:
//  pWidth: The number of columns.
//  pText: The label.
//
// Return value: An array of single-character strings.
function CenterKeyboardLabel(pWidth, pText)
{
	var text = String(pText);
	if (text.length > pWidth)
		text = text.substr(0, pWidth);
	var chars = [];
	var i;
	for (i = 0; i < pWidth; ++i)
		chars.push(" ");
	var left = Math.floor((pWidth - text.length) / 2);
	for (i = 0; i < text.length; ++i)
		chars[left + i] = text.charAt(i);
	return chars;
}

// Returns how many white keys fit.  Each white key is five columns wide.
// RIP screens and terminals of 105 columns or more show 21 keys, which is
// three octaves ending on B.  75 to 104 columns show 15 keys, two octaves
// plus the ending C.  40 to 74 columns show 8 keys, one octave plus the
// ending C.  Narrower terminals show as many keys as fit, at least one,
// so 32 to 39 columns show 6 or 7 keys.
//
// Return value: The white-key count.
function KeyboardWhiteKeyCount()
{
	var count;
	if (gUsingRIP)
		count = 21;
	else
	{
		var cols = console.screen_columns;
		if (typeof(cols) !== "number" || cols < 5)
			cols = 80;
		count = Math.floor(cols / 5);
	}
	if (count >= 21)
		return 21;
	if (count >= 15)
		return 15;
	if (count >= 8)
		return 8;
	if (count < 1)
		return 1;
	return count;
}

// Keeps the left edge of the piano on a C, inside the MIDI piano range.
//
// Parameters:
//  pBaseNote: The requested MIDI note for the leftmost white key.
//  pWhiteCount: The number of white keys on screen.
//
// Return value: The clamped MIDI note number.
function ClampKeyboardBase(pBaseNote, pWhiteCount)
{
	var base = parseInt(pBaseNote, 10);
	if (isNaN(base))
		base = 60;
	var maxOffset = WhiteKeyMidiOffset(pWhiteCount - 1);
	var maxBase = 108 - maxOffset;
	if (maxBase < 0)
		maxBase = 0;
	maxBase = maxBase - (maxBase % 12);
	if (base < 24)
		base = 24;
	base = base - (base % 12);
	if (base > maxBase)
		base = maxBase;
	if (base < 0)
		base = 0;
	return base;
}

// Returns the semitone offset of a white key from the leftmost C.
//
// Parameters:
//  pWhiteIndex: The zero-based white-key index.
//
// Return value: The semitone offset.
function WhiteKeyMidiOffset(pWhiteIndex)
{
	var semitone = [0, 2, 4, 5, 7, 9, 11];
	var octave = Math.floor(pWhiteIndex / 7);
	var degree = pWhiteIndex % 7;
	return (octave * 12) + semitone[degree];
}

// Returns whether a black key sits to the right of a white key.
//
// Parameters:
//  pWhiteIndex: The zero-based white-key index.
//  pWhiteCount: The number of white keys on screen.
//
// Return value: Boolean - true when the next key is a black key.
function WhiteKeyHasBlack(pWhiteIndex, pWhiteCount)
{
	if (pWhiteIndex < 0 || pWhiteIndex >= (pWhiteCount - 1))
		return false;
	var degree = pWhiteIndex % 7;
	return (degree != 2 && degree != 6);
}

// Labels a key with its drum name when the drum channel is selected.
//
// Parameters:
//  pKey: The piano key to label.
//  pDrums: Boolean - true when the key plays the drum channel.
function ApplyDrumKeyName(pKey, pDrums)
{
	if (!pDrums)
		return;
	var drum = DrumNoteInfo(pKey.midi);
	if (drum == null)
		return;
	pKey.noteName = drum.label;
	pKey.playedName = drum.name;
}

// Returns the General MIDI drum for a note on channel 10.  Notes outside
// the standard kit have no drum name.
//
// Parameters:
//  pNote: The MIDI note number.
//
// Return value: An object with label and name, or null.
function DrumNoteInfo(pNote)
{
	if (typeof(DrumNoteInfo.notes) === "undefined")
	{
		DrumNoteInfo.notes = [
			{ label: "ABD", name: "Acoustic Bass Drum" },
			{ label: "BD1", name: "Bass Drum 1" },
			{ label: "STK", name: "Side Stick" },
			{ label: "ASN", name: "Acoustic Snare" },
			{ label: "CLP", name: "Hand Clap" },
			{ label: "ESN", name: "Electric Snare" },
			{ label: "LFT", name: "Low Floor Tom" },
			{ label: "CHH", name: "Closed Hi-Hat" },
			{ label: "HFT", name: "High Floor Tom" },
			{ label: "PHH", name: "Pedal Hi-Hat" },
			{ label: "LTM", name: "Low Tom" },
			{ label: "OHH", name: "Open Hi-Hat" },
			{ label: "LMT", name: "Low-Mid Tom" },
			{ label: "HMT", name: "Hi-Mid Tom" },
			{ label: "CC1", name: "Crash Cymbal 1" },
			{ label: "HTM", name: "High Tom" },
			{ label: "RC1", name: "Ride Cymbal 1" },
			{ label: "CHN", name: "Chinese Cymbal" },
			{ label: "RBL", name: "Ride Bell" },
			{ label: "TMB", name: "Tambourine" },
			{ label: "SPL", name: "Splash Cymbal" },
			{ label: "CWB", name: "Cowbell" },
			{ label: "CC2", name: "Crash Cymbal 2" },
			{ label: "VBS", name: "Vibraslap" },
			{ label: "RC2", name: "Ride Cymbal 2" },
			{ label: "HBG", name: "Hi Bongo" },
			{ label: "LBG", name: "Low Bongo" },
			{ label: "MHC", name: "Mute Hi Conga" },
			{ label: "OHC", name: "Open Hi Conga" },
			{ label: "LCG", name: "Low Conga" },
			{ label: "HTB", name: "High Timbale" },
			{ label: "LTB", name: "Low Timbale" },
			{ label: "HAG", name: "High Agogo" },
			{ label: "LAG", name: "Low Agogo" },
			{ label: "CBS", name: "Cabasa" },
			{ label: "MRC", name: "Maracas" },
			{ label: "SWH", name: "Short Whistle" },
			{ label: "LWH", name: "Long Whistle" },
			{ label: "SGR", name: "Short Guiro" },
			{ label: "LGR", name: "Long Guiro" },
			{ label: "CLV", name: "Claves" },
			{ label: "HWB", name: "Hi Wood Block" },
			{ label: "LWB", name: "Low Wood Block" },
			{ label: "MCU", name: "Mute Cuica" },
			{ label: "OCU", name: "Open Cuica" },
			{ label: "MTR", name: "Mute Triangle" },
			{ label: "OTR", name: "Open Triangle" }
		];
	}
	var note = parseInt(pNote, 10);
	var index = note - 35;
	if (index < 0 || index >= DrumNoteInfo.notes.length)
		return null;
	return DrumNoteInfo.notes[index];
}

// Returns the note name for a MIDI note number.  Middle C is C4.
//
// Parameters:
//  pNote: The MIDI note number.
//
// Return value: The note name, such as "C4" or "F#5".
function MidiNoteName(pNote)
{
	var names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
	var note = parseInt(pNote, 10);
	if (isNaN(note))
		note = 60;
	var pitch = note % 12;
	if (pitch < 0)
		pitch += 12;
	var octave = Math.floor(note / 12) - 1;
	return names[pitch] + octave;
}

// Returns one General MIDI instrument name.  Program 0 is Acoustic Grand
// Piano, which is the keyboard's initial sound.
//
// Parameters:
//  pProgram: The zero-based General MIDI program number.
//
// Return value: The instrument name.
function GMInstrumentName(pProgram)
{
	if (typeof(GMInstrumentName.names) === "undefined")
	{
		GMInstrumentName.names = [
			"Acoustic Grand Piano",
			"Bright Acoustic Piano",
			"Electric Grand Piano",
			"Honky-tonk Piano",
			"Electric Piano 1",
			"Electric Piano 2",
			"Harpsichord",
			"Clavinet",
			"Celesta",
			"Glockenspiel",
			"Music Box",
			"Vibraphone",
			"Marimba",
			"Xylophone",
			"Tubular Bells",
			"Dulcimer",
			"Drawbar Organ",
			"Percussive Organ",
			"Rock Organ",
			"Church Organ",
			"Reed Organ",
			"Accordion",
			"Harmonica",
			"Tango Accordion",
			"Acoustic Guitar (nylon)",
			"Acoustic Guitar (steel)",
			"Electric Guitar (jazz)",
			"Electric Guitar (clean)",
			"Electric Guitar (muted)",
			"Overdriven Guitar",
			"Distortion Guitar",
			"Guitar Harmonics",
			"Acoustic Bass",
			"Electric Bass (finger)",
			"Electric Bass (pick)",
			"Fretless Bass",
			"Slap Bass 1",
			"Slap Bass 2",
			"Synth Bass 1",
			"Synth Bass 2",
			"Violin",
			"Viola",
			"Cello",
			"Contrabass",
			"Tremolo Strings",
			"Pizzicato Strings",
			"Orchestral Harp",
			"Timpani",
			"String Ensemble 1",
			"String Ensemble 2",
			"Synth Strings 1",
			"Synth Strings 2",
			"Choir Aahs",
			"Voice Oohs",
			"Synth Voice",
			"Orchestra Hit",
			"Trumpet",
			"Trombone",
			"Tuba",
			"Muted Trumpet",
			"French Horn",
			"Brass Section",
			"Synth Brass 1",
			"Synth Brass 2",
			"Soprano Sax",
			"Alto Sax",
			"Tenor Sax",
			"Baritone Sax",
			"Oboe",
			"English Horn",
			"Bassoon",
			"Clarinet",
			"Piccolo",
			"Flute",
			"Recorder",
			"Pan Flute",
			"Blown Bottle",
			"Shakuhachi",
			"Whistle",
			"Ocarina",
			"Lead 1 (square)",
			"Lead 2 (sawtooth)",
			"Lead 3 (calliope)",
			"Lead 4 (chiff)",
			"Lead 5 (charang)",
			"Lead 6 (voice)",
			"Lead 7 (fifths)",
			"Lead 8 (bass + lead)",
			"Pad 1 (new age)",
			"Pad 2 (warm)",
			"Pad 3 (polysynth)",
			"Pad 4 (choir)",
			"Pad 5 (bowed)",
			"Pad 6 (metallic)",
			"Pad 7 (halo)",
			"Pad 8 (sweep)",
			"FX 1 (rain)",
			"FX 2 (soundtrack)",
			"FX 3 (crystal)",
			"FX 4 (atmosphere)",
			"FX 5 (brightness)",
			"FX 6 (goblins)",
			"FX 7 (echoes)",
			"FX 8 (sci-fi)",
			"Sitar",
			"Banjo",
			"Shamisen",
			"Koto",
			"Kalimba",
			"Bag Pipe",
			"Fiddle",
			"Shanai",
			"Tinkle Bell",
			"Agogo",
			"Steel Drums",
			"Woodblock",
			"Taiko Drum",
			"Melodic Tom",
			"Synth Drum",
			"Reverse Cymbal",
			"Guitar Fret Noise",
			"Breath Noise",
			"Seashore",
			"Bird Tweet",
			"Telephone Ring",
			"Helicopter",
			"Applause",
			"Gunshot"
		];
	}
	var program = parseInt(pProgram, 10);
	if (isNaN(program) || program < 0 || program >= GMInstrumentName.names.length)
		program = 0;
	return GMInstrumentName.names[program];
}

// Returns how many General MIDI sounds the keyboard can select.
//
// Return value: The instrument count.
function GMInstrumentCount()
{
	GMInstrumentName(0);
	return GMInstrumentName.names.length;
}

// Plays one MIDI note on SyncTERM music channel 0.  The note is a short
// Standard MIDI File with a program change, so the selected sound is used.
// Channel 0 plays queued music one item after another, so the previous
// note is flushed first.  The keyboard is monophonic: a new key cuts the
// previous note short, and chords are not played together.
//
// Parameters:
//  pProgram: The zero-based General MIDI program number.
//  pNote: The MIDI note number.
//  pChannel: The MIDI channel, from 0 to 15.  Channel 9 is the drum channel.
//
// Return value: Boolean - true if the note was sent.
function PlayKeyboardNote(pProgram, pNote, pChannel)
{
	if (!gAudioCaps.midi)
		return false;
	if (gPlaybackVolume <= 0)
		return true;
	if (!SendKeyboardNoteToCache(pProgram, pNote, pChannel))
		return false;
	var cacheName = KeyboardCacheName(pProgram, pNote, pChannel);
	console.write("\x1b_SyncTERM:A;Flush;C=" + MUSIC_CHAN + "\x1b\\");
	SetChannelVolume(MUSIC_CHAN, gPlaybackVolume);
	console.write("\x1b_SyncTERM:A;QueueMIDI;" + cacheName + "\x1b\\");
	return true;
}

// Writes one note to the SyncTERM cache when that note is not already there.
//
// Parameters:
//  pProgram: The zero-based General MIDI program number.
//  pNote: The MIDI note number.
//  pChannel: The MIDI channel stored in the file.
//
// Return value: Boolean - true if the cache file is ready to queue.
function SendKeyboardNoteToCache(pProgram, pNote, pChannel)
{
	var cacheName = KeyboardCacheName(pProgram, pNote, pChannel);
	if (gUploadedCacheNames[cacheName] === true)
		return true;
	if (gSyncTERMCache == null || !gSyncTERMCache.supported)
		return false;
	if (typeof(base64_encode) !== "function")
		return false;
	var data = BuildKeyboardNoteSMF(pProgram, pNote, 112, pChannel);
	if (data == null || data.length == 0)
		return false;
	var encoded = base64_encode(data);
	if (typeof(encoded) !== "string" || encoded.length == 0)
		return false;
	encoded = encoded.replace(/[\r\n]/g, "");
	console.write("\x1b_SyncTERM:C;S;" + cacheName + ";" + encoded + "\x1b\\");
	gUploadedCacheNames[cacheName] = true;
	return true;
}

// Builds the SyncTERM cache filename for one keyboard note.
//
// Parameters:
//  pProgram: The zero-based General MIDI program number.
//  pNote: The MIDI note number.
//  pChannel: The MIDI channel stored in the file.
//
// Return value: The cache filename.
function KeyboardCacheName(pProgram, pNote, pChannel)
{
	return "mp_kb_" + KeyboardPad3(pChannel) + "_" + KeyboardPad3(pProgram) + "_" + KeyboardPad3(pNote) + ".mid";
}

// Formats a number as three digits.
//
// Parameters:
//  pNumber: The number to format.
//
// Return value: The three-digit text.
function KeyboardPad3(pNumber)
{
	var text = String(parseInt(pNumber, 10));
	if (text == "NaN")
		text = "0";
	while (text.length < 3)
		text = "0" + text;
	return text;
}

// Builds a one-note Standard MIDI File.  The file selects the requested
// program, plays the note for a quarter note at 120 beats per minute, and
// then releases it.
//
// Parameters:
//  pProgram: The zero-based General MIDI program number.
//  pNote: The MIDI note number.
//  pVelocity: The note velocity, from 1 to 127.
//  pChannel: The MIDI channel, from 0 to 15.  Channel 9 is the drum channel.
//
// Return value: The MIDI file as a binary string.
function BuildKeyboardNoteSMF(pProgram, pNote, pVelocity, pChannel)
{
	var program = parseInt(pProgram, 10);
	var note = parseInt(pNote, 10);
	var velocity = parseInt(pVelocity, 10);
	var channel = parseInt(pChannel, 10);
	if (isNaN(program) || program < 0)
		program = 0;
	if (program > 127)
		program = 127;
	if (isNaN(note) || note < 0)
		note = 60;
	if (note > 127)
		note = 127;
	if (isNaN(velocity) || velocity < 1)
		velocity = 1;
	if (velocity > 127)
		velocity = 127;
	if (isNaN(channel) || channel < 0)
		channel = 0;
	if (channel > 15)
		channel = 15;

	var track = [];
	PushVLQ(track, 0);
	track.push(0xff, 0x51, 0x03, 0x07, 0xa1, 0x20);
	PushVLQ(track, 0);
	track.push(0xc0 | channel, program);
	PushVLQ(track, 0);
	track.push(0x90 | channel, note, velocity);
	PushVLQ(track, 480);
	track.push(0x80 | channel, note, 0);
	PushVLQ(track, 0);
	track.push(0xff, 0x2f, 0x00);

	var out = [];
	out.push(0x4d, 0x54, 0x68, 0x64);
	PushU32BE(out, 6);
	PushU16BE(out, 0);
	PushU16BE(out, 1);
	PushU16BE(out, 480);
	out.push(0x4d, 0x54, 0x72, 0x6b);
	PushU32BE(out, track.length);
	var i;
	for (i = 0; i < track.length; ++i)
		out.push(track[i]);
	return BytesToBinaryString(out);
}

// Reads keyboard actions.  K_EXTKEYS asks Synchronet to translate arrow,
// Home, PageUp, and PageDown sequences, including ESC [ 5 ~ and ESC [ 6 ~,
// even while control keys are passed through.  Without that flag, an
// unfinished escape sequence is kept until its final byte arrives.  A lone
// ESC quits only after two empty reads, so a slow cursor sequence is not
// treated as Escape.
//
// Parameters:
//  pTimeoutMs: How long to wait for the first key, in milliseconds.
//  pModel: The keyboard model used to match note keys.
//
// Return value: An array of action strings, or note action objects.
function ReadKeyboardActions(pTimeoutMs, pModel)
{
	if (typeof(ReadKeyboardActions.leftover) !== "string")
		ReadKeyboardActions.leftover = "";
	if (typeof(ReadKeyboardActions.partialWaits) !== "number")
		ReadKeyboardActions.partialWaits = 0;
	var mode = K_NOECHO | K_NOSPIN;
	var extKeys = (typeof(K_EXTKEYS) === "number");
	if (extKeys)
		mode |= K_EXTKEYS;
	var chunk = console.inkey(mode, pTimeoutMs);
	var gotKey = (chunk != null && chunk !== "");
	if (gotKey)
	{
		ReadKeyboardActions.leftover += String(chunk);
		ReadKeyboardActions.partialWaits = 0;
	}
	if (ReadKeyboardActions.leftover.length == 0)
		return [];

	var parsed = ParseKeyboardActions(ReadKeyboardActions.leftover, pModel);
	if (extKeys)
	{
		// inkey() already waited out an incomplete sequence.  A lone ESC
		// that comes back is the Escape key.  The bytes after a sequence
		// Synchronet did not translate are returned by the next inkey().
		if (parsed.leftover == "\x1b")
			parsed.actions.push("quit");
		parsed.leftover = "";
		ReadKeyboardActions.partialWaits = 0;
	}
	else if (parsed.leftover.length > 0 && !gotKey)
	{
		ReadKeyboardActions.partialWaits += 1;
		// One extra empty read confirms Escape.  A longer fragment, such
		// as ESC [ 5, is kept through several empty reads so the final
		// byte is not played as its own key.
		var limit = (parsed.leftover == "\x1b" ? 2 : 8);
		if (ReadKeyboardActions.partialWaits >= limit)
		{
			if (parsed.leftover == "\x1b")
				parsed.actions.push("quit");
			parsed.leftover = "";
			ReadKeyboardActions.partialWaits = 0;
		}
	}
	else if (parsed.leftover.length == 0)
		ReadKeyboardActions.partialWaits = 0;
	ReadKeyboardActions.leftover = parsed.leftover;
	return parsed.actions;
}

// Turns keyboard input into keyboard actions.
//
// Parameters:
//  pBuf: The input text.
//  pModel: The keyboard model used to match note keys.
//
// Return value: An object with an actions array and any unfinished escape
//               sequence in leftover.
function ParseKeyboardActions(pBuf, pModel)
{
	var actions = [];
	var i = 0;
	while (i < pBuf.length)
	{
		var ch = pBuf.charAt(i);
		if (ch == "\x1b")
		{
			var rest = pBuf.substr(i);
			var seq = rest.match(/^\x1b(?:\[[0-9;]*[A-Za-z~]|O[A-DH])/);
			if (seq != null)
			{
				var mapped = MapKeyboardSequence(seq[0]);
				if (mapped != "")
					actions.push(mapped);
				i += seq[0].length;
				continue;
			}
			// ESC, ESC[, ESC[5, or ESC O can still grow into a cursor key.
			if (/^\x1b(\[[0-9;]*|O)?$/.test(rest))
				return { actions: actions, leftover: rest };
			actions.push("quit");
			++i;
			continue;
		}
		if (ch == KEY_UP)
			actions.push("volume-up");
		else if (ch == KEY_DOWN)
			actions.push("volume-down");
		else if (ch == KEY_LEFT)
			actions.push("octave-down");
		else if (ch == KEY_RIGHT)
			actions.push("octave-up");
		else if (ch == KEY_PAGEUP)
			actions.push("volume-page-up");
		else if (ch == KEY_PAGEDN)
			actions.push("volume-page-down");
		else if (ch == KEY_HOME)
			actions.push("octave-home");
		else if (ch == "q" || ch == "Q")
			actions.push("quit");
		else if (ch == "[")
			actions.push("sound-prev");
		else if (ch == "]")
			actions.push("sound-next");
	else if (ch == "/")
		actions.push("sound-menu");
	else if (ch == "=")
		actions.push("toggle-drums");
		else if (ch == "v" || ch == "V")
			actions.push("volume-default");
		else if (ch == "?")
			actions.push("help");
		else if (pModel.byChar[ch] != null)
			actions.push({ type: "note", key: pModel.byChar[ch] });
		++i;
	}
	return { actions: actions, leftover: "" };
}

// Maps one terminal cursor sequence to a keyboard action.
//
// Parameters:
//  pSeq: The escape sequence.
//
// Return value: The action name, or an empty string if it is not used.
function MapKeyboardSequence(pSeq)
{
	if (/^\x1b(\[|O)A$/.test(pSeq))
		return "volume-up";
	if (/^\x1b(\[|O)B$/.test(pSeq))
		return "volume-down";
	if (/^\x1b(\[|O)C$/.test(pSeq))
		return "octave-up";
	if (/^\x1b(\[|O)D$/.test(pSeq))
		return "octave-down";
	if (/^\x1b\[[0-9;]*H$/.test(pSeq) || pSeq == "\x1b[OH" || pSeq == "\x1bOH" || /^\x1b\[1(;[0-9]+)?~$/.test(pSeq))
		return "octave-home";
	if (/^\x1b\[[0-9;]*V$/.test(pSeq) || /^\x1b\[5(;[0-9]+)?~$/.test(pSeq))
		return "volume-page-up";
	if (/^\x1b\[[0-9;]*U$/.test(pSeq) || /^\x1b\[6(;[0-9]+)?~$/.test(pSeq))
		return "volume-page-down";
	return "";
}


// Converts a boolean value to Yes or No.
//
// Parameters:
//  pVal: The value to convert.
//
// Return value: "Yes" if pVal is true, otherwise "No".
function YesNo(pVal)
{
	return pVal ? "Yes" : "No";
}

// Returns the starting column that centers text on the screen.
//
// Parameters:
//  pText: The text to center.  Attribute codes are ignored when measuring
//         the length.
//
// Return value: The 1-based column number.
function CenterX(pText)
{
	var x = Math.floor((console.screen_columns / 2) - (strip_ctrl(pText).length / 2));
	return (x < 1 ? 1 : x);
}

// Centers text in a field by adding leading spaces.
//
// Parameters:
//  pText: The text to center.  Attribute codes are ignored when measuring
//         the length.
//  pFieldLen: The field width.
//
// Return value: The centered text, or the original text if it is already
//               at least as wide as the field.
function CenterText(pText, pFieldLen)
{
	var textLen = strip_ctrl(pText).length;
	if (pFieldLen < textLen)
		return pText.substring(0, pFieldLen);
	var numSpaces = pFieldLen - textLen;
	var leftSpaces = Math.floor(numSpaces / 2);
	return strRepeat(" ", leftSpaces) + pText;
}

// Repeats a string a given number of times.
//
// Parameters:
//  pStr: The string to repeat.
//  pNumTimes: The number of times to repeat the string.
//
// Return value: The repeated string, or an empty string if the arguments
//               are invalid.
function strRepeat(pStr, pNumTimes)
{
	if (typeof(pStr) !== "string" || typeof(pNumTimes) !== "number")
		return "";
	if (pStr.length == 0 || pNumTimes < 1)
		return "";
	var repeatedStr = "";
	for (var i = 0; i < pNumTimes; ++i)
		repeatedStr += pStr;
	return repeatedStr;
}
