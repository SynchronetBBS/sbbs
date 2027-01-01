/* This contains the RIP user interface for SlyVote, for terminals that support
 * RIPscrip graphics (such as SyncTERM in RIP mode).  The look is inspired by
 * BeOS and Haiku: Yellow window tabs, beveled gray controls, and a blue desktop.
 *
 * This file is only loaded by slyvote.js, when the user's terminal supports RIP.  It
 * has the user interface; reading & saving polls and votes is done by the functions
 * in slyvote.js, which are also used for the ANSI interface.
 *
 * How the drawing works:
 *  - Text areas (lists, text fields, the poll results) are RIPUIGrid objects.  A
 *    grid remembers which character is in each cell on the screen, so when its
 *    text changes, only the cells that are different are sent.
 *  - When a window closes, only what was behind it is drawn again.
 *  - There are only 1 or 2 mouse fields on the screen at a time.  They send the
 *    mouse coordinates, and the script figures out what was clicked.
 *
 * Some RIPscrip/SyncTERM details that affect the code below:
 *  - The terminal may stretch the 350 rows of RIP graphics to a taller screen (such
 *    as 480 rows), which can leave an unpainted row between two bars that only
 *    touch.  Therefore, stacked bars of the same color overlap by a row.
 *  - The "off" pixels of a line pattern are left alone, so shading is done with
 *    patterned lines rather than fill patterns.
 *  - A black outline of a filled polygon isn't drawn, so it's sent separately.
 *  - Characters above 127 aren't reliable in RIP text (see RIPUIPen.glyphs()).
 *
 * The general parts of this file (the pen, grid, windows, lists, and text fields) are
 * from SlyEdit's RIP interface (slyedit_rip.js).
 */

"use strict";

if (typeof(require) === "function")
{
	require("sbbsdefs.js", "K_NOCRLF");
	require("smbdefs.js", "SMB_POLL_ANSWER");
	require("text.js", "AreYouThere");
	require("rip_lib.js", "RIPWindow");
	require("rip_scrollbar.js", "RIPScrollbar");
}
else
{
	load("sbbsdefs.js");
	load("smbdefs.js");
	load("text.js");
	load("rip_lib.js");
	load("rip_scrollbar.js");
}

///////////////////////////////////////////////////////////////////////////////////
// Colors & the palette

var RIPUI_BLACK   = RIP_COLOR_BLACK;
var RIPUI_BLUE    = RIP_COLOR_BLUE;       // Changed to a softer blue
var RIPUI_GREEN   = RIP_COLOR_GREEN;
var RIPUI_CYAN    = RIP_COLOR_CYAN;
var RIPUI_RED     = RIP_COLOR_RED;
var RIPUI_MAGENTA = RIP_COLOR_MAGENTA;
var RIPUI_BROWN   = RIP_COLOR_BROWN;
var RIPUI_GRAY    = RIP_COLOR_LT_GRAY;
var RIPUI_DKGRAY  = RIP_COLOR_DK_GRAY;
var RIPUI_SKY     = RIP_COLOR_LT_BLUE;    // Changed to sky blue
var RIPUI_LTGREEN = RIP_COLOR_LT_GREEN;
var RIPUI_LTCYAN  = RIP_COLOR_LT_CYAN;
var RIPUI_LTRED   = RIP_COLOR_LT_RED;
var RIPUI_AMBER   = RIP_COLOR_LT_MAGENTA; // Changed to amber
var RIPUI_YELLOW  = RIP_COLOR_YELLOW;
var RIPUI_WHITE   = RIP_COLOR_WHITE;

// Values from the 64-color EGA palette for the colors that are changed
var RIPUI_PALETTE = {
	blue: 17, sky: 43, amber: 38,          // 0055AA, 55AAFF, FFAA00
	origBlue: 1, origSky: 57, origAmber: 61
};

// Character attributes for the grids: The text color + the background color * 16
var RIPUI_ATTR_PAGE  = RIPUI_BLACK + RIPUI_WHITE * 16;
var RIPUI_ATTR_SEL   = RIPUI_WHITE + RIPUI_BLUE * 16;
var RIPUI_ATTR_DIM   = RIPUI_DKGRAY + RIPUI_WHITE * 16;
var RIPUI_ATTR_PANEL = RIPUI_BLACK + RIPUI_GRAY * 16;

///////////////////////////////////////////////////////////////////////////////////
// Sizes & positions (in pixels; the RIP screen is 640x350)

var RIPUI_TAB_H       = 16;  // The height of the title tab of a window
var RIPUI_BUTTON_H    = 20;
var RIPUI_ROW_H       = 10;  // The height of a row of text in a text field
var RIPUI_SCROLLBAR_W = 14;
var RIPUI_MIN_Y       = 18;  // Windows don't cover the Deskbar, which is above this
var RIPUI_MAX_Y       = 347; // The bottom of a window, not including its shadow

// The main window
var RIPUI_MAIN = { title: "SlyVote " + SLYVOTE_VERSION, x0: 20, y0: 18, bodyY: 34, x1: 619, y1: 340 };

// What the mouse fields send first.  This isn't used by anything else in SlyVote.
var RIPUI_CLICK_PREFIX = "\x1f"; // Ctrl-_

// The input mode for windows
var RIPUI_KEY_MODE = K_NOCRLF|K_NOSPIN|K_NOECHO;

var RIPUI_BACKSPACE = "\x08";
var RIPUI_CHECK_MARK = "\xfb";

// The state of the RIP user interface
var gRIPUI = {
	active: false,           // Whether the RIP screen is displayed now
	needPaint: true,         // Whether everything has to be drawn
	showMain: false,         // Whether the main window is displayed (false while a sub-board hasn't been chosen)
	pen: null,               // The RIPUIPen that is used for everything
	buttons: [],             // The buttons in the main window
	focus: 0,                // The index of the button in the main window with the keyboard focus
	status: null,            // The RIPUIGrid for the status bar
	statusMsg: "",           // A message to display in the status bar
	windows: [],             // The open windows, with the top one last
	lateDraws: [],           // Controls that have to be drawn when there is no more input waiting (see ripUIDrawControl())
	cursorRow: -1,           // Where the last RIP commands left the text cursor
	cursorColumn: -1,
	shownTray: "",           // What is displayed in some parts of the screen
	shownCounts: "",
	subBoardHasPolls: {},    // Whether the sub-boards have polls, by internal code
	oldSysStatus: 0,
	oldCtrlKeyPassthru: 0
};

///////////////////////////////////////////////////////////////////////////////////
// RIPUIPen: Collects RIP drawing commands

// Line patterns for shading, by coverage in quarters.  Even and odd rows use
// different patterns so that the dots don't line up in columns.
var RIPUI_BLEND_PATTERNS = [ null, [0x1111, 0x4444], [0x5555, 0xAAAA], [0xEEEE, 0xBBBB] ];

// The CP437 characters from 128 to 255 in the 8x8 font: 8 bytes for each, from the top row to
// the bottom.  See RIPUIPen.glyphs().
var RIPUI_FONT_HIGH =
	"78ccc0cc78180c7800cc00cccccc7e001c0078ccfcc078007ec33c063e663f00cc00780c7ccc7e00e000780c7ccc7e00" +
	"3030780c7ccc7e00000078c0c0780c387ec33c667e603c00cc0078ccfcc07800e00078ccfcc07800cc00703030307800" +
	"7cc6381818183c00e000703030307800c6386cc6fec6c60030300078ccfccc001c00fc607860fc0000007f0c7fcc7f00" +
	"3e6cccfeccccce0078cc0078cccc780000cc0078cccc780000e00078cccc780078cc00cccccc7e0000e000cccccc7e00" +
	"00cc00cccc7c0cf8c3183c66663c1800cc00cccccccc780018187ec0c07e1818386c64f060e6fc00cccc78fc30fc3030" +
	"f8ccccfac6cfc6c70e1b183c1818d8701c00780c7ccc7e003800703030307800001c0078cccc7800001c00cccccc7e00" +
	"00f800f8cccccc00fc00ccecfcdccc003c6c6c3e007e0000386c6c38007c000030003060c0cc7800000000fcc0c00000" +
	"000000fc0c0c0000c3c6ccde3366cc0fc3c6ccdb376fcf031818001818181800003366cc6633000000cc663366cc0000" +
	"228822882288228855aa55aa55aa55aadb77dbeedb77dbee181818181818181818181818f81818181818f818f8181818" +
	"36363636f636363600000000fe3636360000f818f81818183636f606f636363636363636363636360000fe06f6363636" +
	"3636f606fe00000036363636fe0000001818f818f800000000000000f8181818181818181f00000018181818ff000000" +
	"00000000ff181818181818181f18181800000000ff00000018181818ff18181818181f181f1818183636363637363636" +
	"363637303f00000000003f30373636363636f700ff0000000000ff00f736363636363730373636360000ff00ff000000" +
	"3636f700f73636361818ff00ff00000036363636ff0000000000ff00ff18181800000000ff363636363636363f000000" +
	"18181f181f00000000001f181f181818000000003f36363636363636ff3636361818ff18ff18181818181818f8000000" +
	"000000001f181818ffffffffffffffff00000000fffffffff0f0f0f0f0f0f0f00f0f0f0f0f0f0f0fffffffff00000000" +
	"000076dcc8dc76000078ccf8ccf8c0c000fcccc0c0c0c00000fe6c6c6c6c6c00fccc603060ccfc0000007ed8d8d87000" +
	"00666666667c60c00076dc1818181800fc3078cccc7830fc386cc6fec66c3800386cc6c66c6cee001c30187ccccc7800" +
	"00007edbdb7e0000060c7edbdb7e60c03860c0f8c060380078cccccccccccc0000fc00fc00fc00003030fc303000fc00" +
	"603018306000fc00183060301800fc000e1b1b18181818181818181818d8d870303000fc003030000076dc0076dc0000" +
	"386c6c3800000000000000181800000000000000180000000f0c0c0cec6c3c1c786c6c6c6c0000007018306078000000" +
	"00003c3c3c3c00000000000000000000";

// The CP437 symbols from 0 to 31 & 127, such as arrows.  Since these codes are also control
// characters, they're represented by RIPUI_SYMBOL_BASE + the code.  These are used for avatars.
var RIPUI_SYMBOL_BASE = 0xe000;
var RIPUI_FONT_LOW =
	"00000000000000007e81a581bd99817e7effdbffc3e7ff7e6cfefefe7c38100010387cfe7c381000387c38fefe7c387c" +
	"1010387cfe7c387c0000183c3c180000ffffe7c3c3e7ffff003c664242663c00ffc399bdbd99c3ff0f070f7dcccccc78" +
	"3c6666663c187e183f333f303070f0e07f637f636367e6c0995a3ce7e73c5a9980e0f8fef8e08000020e3efe3e0e0200" +
	"183c7e18187e3c1866666666660066007fdbdb7b1b1b1b003e63386c6c38cc78000000007e7e7e00183c7e187e3c18ff" +
	"183c7e1818181800181818187e3c180000180cfe0c180000003060fe603000000000c0c0c0fe0000002466ff66240000" +
	"00183c7effff000000ffff7e3c1800000010386cc6c6fe00";

// Constructor for a pen, which builds a string of RIP commands.  It keeps track of
// the terminal's drawing color, fill color, etc. (also after the commands are
// sent), so that they are only sent when they change.
function RIPUIPen()
{
	this.rip = "";
	this.charWidth = 8; // The width of the characters that text() writes, in pixels
	this.forget();
}

// Forgets the color, fill, etc., so that they will be sent again.  This is for when
// something else might have changed them.
RIPUIPen.prototype.forget = function()
{
	this.curColor = -1;
	this.curFill = -1;
	this.curPattern = -1;
	this.fontIsSet = false;
};

// Appends RIP commands that don't change the color, fill, line style, or font
//
// Parameters:
//  pRIP: A string of RIP commands
RIPUIPen.prototype.raw = function(pRIP)
{
	this.rip += pRIP;
};

// Appends RIP commands from another library, which may change any of those
//
// Parameters:
//  pRIP: A string of RIP commands
RIPUIPen.prototype.foreign = function(pRIP)
{
	this.rip += pRIP;
	this.forget();
};

// Sets the color for lines & text
//
// Parameters:
//  pColor: The color number (0-15)
RIPUIPen.prototype.setColor = function(pColor)
{
	if (this.curColor !== pColor)
	{
		this.rip += RIPColorNumeric(pColor);
		this.curColor = pColor;
	}
};

// Sets the color for filled shapes
//
// Parameters:
//  pColor: The color number (0-15)
RIPUIPen.prototype.setFill = function(pColor)
{
	if (this.curFill !== pColor)
	{
		this.rip += RIPFillStyleNumeric(1, pColor);
		this.curFill = pColor;
	}
};

// Sets the line pattern
//
// Parameters:
//  pPattern: A 16-bit line pattern, or 0xFFFF for a solid line
RIPUIPen.prototype.setPattern = function(pPattern)
{
	if (this.curPattern !== pPattern)
	{
		if (pPattern === 0xFFFF)
			this.rip += RIPLineStyleNumeric(0, 0, 1);
		else
			this.rip += RIPLineStyleNumeric(4, pPattern, 1);
		this.curPattern = pPattern;
	}
};

// Draws a filled rectangle, without an outline
//
// Parameters:
//  pColor: The color number
//  pX0, pY0, pX1, pY1: The corners (inclusive)
RIPUIPen.prototype.bar = function(pColor, pX0, pY0, pX1, pY1)
{
	if (pX1 < pX0 || pY1 < pY0)
		return;
	this.setFill(pColor);
	this.rip += RIPBarNumeric(pX0, pY0, pX1, pY1);
};

// Draws a line
//
// Parameters:
//  pColor: The color number
//  pX0, pY0, pX1, pY1: The end points
RIPUIPen.prototype.line = function(pColor, pX0, pY0, pX1, pY1)
{
	this.setPattern(0xFFFF);
	this.setColor(pColor);
	this.rip += RIPLineNumeric(pX0, pY0, pX1, pY1);
};

// Draws the outline of a rectangle
//
// Parameters:
//  pColor: The color number
//  pX0, pY0, pX1, pY1: The corners
RIPUIPen.prototype.frame = function(pColor, pX0, pY0, pX1, pY1)
{
	this.setPattern(0xFFFF);
	this.setColor(pColor);
	this.rip += RIPRectangleNumeric(pX0, pY0, pX1, pY1);
};

// Draws a one-pixel bevel
//
// Parameters:
//  pTopLeft: The color for the top & left
//  pBottomRight: The color for the bottom & right
//  pX0, pY0, pX1, pY1: The corners
RIPUIPen.prototype.bevel = function(pTopLeft, pBottomRight, pX0, pY0, pX1, pY1)
{
	this.line(pTopLeft, pX0, pY0, pX1, pY0);
	this.line(pTopLeft, pX0, pY0, pX0, pY1);
	this.line(pBottomRight, pX0, pY1, pX1, pY1);
	this.line(pBottomRight, pX1, pY0, pX1, pY1);
};

// Lays a color over what is already on the screen, covering some of the pixels
//
// Parameters:
//  pColor: The color number
//  pQuarters: How much to cover, in quarters (1-3)
//  pX0, pY0, pX1, pY1: The corners
RIPUIPen.prototype.blend = function(pColor, pQuarters, pX0, pY0, pX1, pY1)
{
	if (pQuarters <= 0 || pX1 < pX0)
		return;
	this.setColor(pColor);
	// The rows that share a pattern are sent together, to have fewer style changes
	for (var parity = 0; parity < 2; ++parity)
	{
		for (var y = pY0; y <= pY1; ++y)
		{
			if ((y & 1) !== parity)
				continue;
			this.setPattern(RIPUI_BLEND_PATTERNS[pQuarters][parity]);
			this.rip += RIPLineNumeric(pX0, y, pX1, y);
		}
	}
};

// Draws a vertical gradient between 2 colors.  Each step is filled down to the
// bottom & the next step is drawn over it, so that there aren't gaps between them.
//
// Parameters:
//  pTopColor, pBottomColor: The color numbers
//  pX0, pY0, pX1, pY1: The corners
RIPUIPen.prototype.gradient = function(pTopColor, pBottomColor, pX0, pY0, pX1, pY1)
{
	var height = pY1 - pY0 + 1;
	for (var step = 0; step <= 4; ++step)
	{
		var top = pY0 + Math.floor(step * height / 5);
		var bottom = pY0 + Math.floor((step + 1) * height / 5) - 1;
		if (bottom < top)
			continue;
		if (step === 0 || step === 4)
			this.bar(step === 0 ? pTopColor : pBottomColor, pX0, top, pX1, pY1);
		else
			this.blend(pBottomColor, step, pX0, top, pX1, bottom);
	}
};

// Draws a filled polygon
//
// Parameters:
//  pFill: The fill color
//  pOutline: The outline color, or null for no outline
//  pCoords: An array with the points: [x0, y0, x1, y1, ...]
RIPUIPen.prototype.polygon = function(pFill, pOutline, pCoords)
{
	var points = [];
	for (var i = 0; i + 1 < pCoords.length; i += 2)
		points.push({ x: pCoords[i], y: pCoords[i+1] });
	this.setPattern(0xFFFF);
	this.setFill(pFill);
	this.setColor(pFill);
	this.rip += RIPFillPolygonNumeric(points);
	if (typeof(pOutline) === "number")
	{
		this.setColor(pOutline);
		this.rip += RIPPolygonNumeric(points);
	}
};

// Draws a filled oval.  The outline is another oval behind it, because SyncTERM
// doesn't always draw the outline.
//
// Parameters:
//  pFill: The fill color
//  pOutline: The outline color, or null for no outline
//  pX, pY: The center
//  pRadX, pRadY: The radiuses
RIPUIPen.prototype.oval = function(pFill, pOutline, pX, pY, pRadX, pRadY)
{
	this.setPattern(0xFFFF);
	var inset = 0;
	if (typeof(pOutline) === "number")
	{
		this.setFill(pOutline);
		this.setColor(pOutline);
		this.rip += RIPFilledOvalNumeric(pX, pY, pRadX, pRadY);
		inset = 1;
		if (pRadX < 2 || pRadY < 2)
			return;
	}
	this.setFill(pFill);
	this.setColor(pFill);
	this.rip += RIPFilledOvalNumeric(pX, pY, pRadX - inset, pRadY - inset);
};

// Writes text in the 8x8 font.  The background isn't changed.
//
// Parameters:
//  pColor: The color number
//  pX, pY: The upper-left corner
//  pText: The text (CP437)
//  pBold: Optional boolean - Whether to draw it bold (twice, a pixel apart)
//  pCellY, pCellH: Optional - The top & height of the row that the text is in, if it's higher
//                  than the text.  Line & block characters fill the row, to connect with the
//                  ones above & below them.
RIPUIPen.prototype.text = function(pColor, pX, pY, pText, pBold, pCellY, pCellH)
{
	if (!/[^\x00-\x7f]/.test(pText))
	{
		this.asciiText(pColor, pX, pY, pText, pBold);
		return;
	}
	var cellY = (typeof(pCellY) === "number" ? pCellY : pY);
	var cellH = (typeof(pCellH) === "number" ? pCellH : 8);
	var x = pX;
	var parts = pText.match(/[\x00-\x7f]+|[\xb0-\xb2]+|[^\x00-\x7f\xb0-\xb2]+/g);
	for (var i = 0; i < parts.length; ++i)
	{
		var ch = parts[i].charAt(0);
		if (ch < "\x80")
		{
			if (/[^ ]/.test(parts[i]))
				this.asciiText(pColor, x, pY, parts[i], pBold);
		}
		else if (ch >= "\xb0" && ch <= "\xb2")
			this.shades(pColor, x, cellY, parts[i], cellH);
		else
			this.glyphs(pColor, x, pY, parts[i], pBold, cellY, cellH);
		x += parts[i].length * this.charWidth;
	}
};

// Helper for text(): Writes text that only has ASCII characters
//
// Parameters:
//  pColor: The color number
//  pX, pY: The upper-left corner
//  pText: The text
//  pBold: Boolean - Whether to draw it bold
RIPUIPen.prototype.asciiText = function(pColor, pX, pY, pText, pBold)
{
	if (pText.length === 0)
		return;
	if (!this.fontIsSet)
	{
		this.rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
		this.fontIsSet = true;
	}
	this.setColor(pColor);
	// Some characters have to be in separate commands:
	// - SyncTERM (like RIPterm) ends a command at a vertical bar that comes right after a
	//   backslash, even if they're escaped
	// - With RIPv3, $name$ is replaced by the value of a variable, and (( and << can make the
	//   terminal ask the user for input
	var parts = pText.replace(/\\(?=\|)|\((?=\()|<(?=<)|\$(?=[^$]*\$)/g, "$&\0").split("\0");
	var x = pX;
	for (var i = 0; i < parts.length; ++i)
	{
		// A backslash, vertical bar, and exclamation mark are special in RIP text
		var text = parts[i].replace(/([\\|!])/g, "\\$1");
		if (/[^ ]/.test(text))
		{
			this.rip += RIPTextXYNumeric(x, pY, text);
			if (pBold)
				this.rip += RIPTextXYNumeric(x + 1, pY, text);
		}
		x += parts[i].length * this.charWidth;
	}
};

// Helper for text(): Draws characters above 127 as filled rectangles instead of RIP text.
// RIP text can't be relied on for these:
// - With RIPv3, SyncTERM 2.0 uses a font that has them in a different order than CP437
//   (and it doesn't have some of them), so line characters appear as letters
// - If SyncTERM 2.0 is set to UTF-8, RIP text has to be UTF-8, and a command with any
//   invalid characters is ignored; other RIP terminals only support CP437
//
// Parameters:
//  pColor: The color number
//  pX, pY: The upper-left corner
//  pText: The characters
//  pBold: Boolean - Whether to draw them bold
//  pCellY, pCellH: The top & height of the row that the text is in
RIPUIPen.prototype.glyphs = function(pColor, pX, pY, pText, pBold, pCellY, pCellH)
{
	var scale = this.charWidth / 8;
	var open = {};  // The rectangles that can be extended to the next column, by their top & bottom
	var rects = []; // [x0, x1, top & bottom]
	var numCols = pText.length * 8;
	var columns = null;
	for (var x = 0; x < numCols; ++x)
	{
		if (x % 8 === 0)
			columns = ripUIGlyphColumns(pText.charCodeAt(x / 8), pY - pCellY, pCellH);
		var column = columns[x % 8];
		for (var i = 0; i < column.length; ++i)
		{
			var key = column[i].key;
			if (open.hasOwnProperty(key) && open[key].x1 === x - 1)
				open[key].x1 = x;
			else
			{
				open[key] = { x0: x, x1: x, y0: column[i].y0, y1: column[i].y1 };
				rects.push(open[key]);
			}
		}
	}
	for (var i = 0; i < rects.length; ++i)
	{
		this.bar(pColor, pX + rects[i].x0 * scale, pCellY + rects[i].y0 * scale,
		         pX + (rects[i].x1 + 1) * scale - 1 + (pBold ? 1 : 0), pCellY + (rects[i].y1 + 1) * scale - 1);
	}
};

// Helper for text(): Draws shade characters (176-178)
//
// Parameters:
//  pColor: The color number
//  pX, pY: The upper-left corner
//  pText: The characters
//  pHeight: The height
RIPUIPen.prototype.shades = function(pColor, pX, pY, pText, pHeight)
{
	var start = 0;
	for (var i = 1; i <= pText.length; ++i)
	{
		if (i < pText.length && pText.charAt(i) === pText.charAt(start))
			continue;
		this.blend(pColor, pText.charCodeAt(start) - 175, pX + start * this.charWidth, pY,
		           pX + i * this.charWidth - 1, pY + pHeight - 1);
		start = i;
	}
};

// Gets a row of pixels of a character in the 8x8 font
//
// Parameters:
//  pCode: The CP437 character code (128-255), or RIPUI_SYMBOL_BASE + 0-31 or 127
//  pRow: The row (0-7)
//
// Return value: The pixels, where 0x80 is the one at the left
function ripUIFontRow(pCode, pRow)
{
	if (pCode >= RIPUI_SYMBOL_BASE)
	{
		var idx = Math.min(32, pCode - RIPUI_SYMBOL_BASE); // 127 is after 31
		return parseInt(RIPUI_FONT_LOW.substr((idx * 8 + pRow) * 2, 2), 16);
	}
	return parseInt(RIPUI_FONT_HIGH.substr(((pCode - 128) * 8 + pRow) * 2, 2), 16);
}

// Helper for RIPUIPen.glyphs(): Gets the shape of a character
//
// Parameters:
//  pCode: The character code (see ripUIFontRow())
//  pTop: The number of pixels above the character in its row
//  pHeight: The height of the row
//
// Return value: An array with 8 elements, one for each column of pixels.  Each is an array of
//               objects for the vertical lines in the column: y0 and y1 (which are relative to
//               the top of the row) and key (a string for comparing them).
function ripUIGlyphColumns(pCode, pTop, pHeight)
{
	var cacheKey = pCode + "," + pTop + "," + pHeight;
	if (ripUIGlyphColumns.cache.hasOwnProperty(cacheKey))
		return ripUIGlyphColumns.cache[cacheKey];
	// Get the pixels for each row.  Line & block characters are extended to the top & bottom.
	var fillsRow = (pCode >= 0xb0 && pCode <= 0xdf);
	var rowBits = [];
	for (var y = 0; y < pHeight; ++y)
	{
		var fontRow = y - pTop;
		if (fillsRow)
			fontRow = Math.max(0, Math.min(7, fontRow));
		rowBits.push(fontRow >= 0 && fontRow <= 7 ? ripUIFontRow(pCode, fontRow) : 0);
	}
	var columns = [];
	for (var x = 0; x < 8; ++x)
	{
		var mask = 0x80 >> x;
		var lines = [];
		var start = -1;
		for (var y = 0; y <= pHeight; ++y)
		{
			var isSet = (y < pHeight && (rowBits[y] & mask) !== 0);
			if (isSet && start < 0)
				start = y;
			else if (!isSet && start >= 0)
			{
				lines.push({ y0: start, y1: y - 1, key: start + "-" + (y - 1) });
				start = -1;
			}
		}
		columns.push(lines);
	}
	ripUIGlyphColumns.cache[cacheKey] = columns;
	return columns;
}
ripUIGlyphColumns.cache = {};

// Writes double-size (16x16) text
//
// Parameters:
//  pColor: The color number
//  pX, pY: The upper-left corner
//  pText: The text
RIPUIPen.prototype.bigText = function(pColor, pX, pY, pText)
{
	this.rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 2, 0);
	this.fontIsSet = true;
	this.charWidth = 16;
	this.text(pColor, pX, pY, pText, false);
	this.charWidth = 8;
	this.rip += RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
};

// Sends the collected commands to the terminal
RIPUIPen.prototype.flush = function()
{
	if (this.rip.length === 0)
		return;
	// The \r puts the ! in column 1.  Putting the text cursor at the upper-left
	// keeps the text window from scrolling (which would scroll the graphics too).
	// The commands only have ASCII characters (see glyphs()), so it doesn't matter which
	// character set the terminal uses.
	console.write("\r!" + this.rip + RIPGotoXYNumeric(0, 0) + RIPNoMore() + "\r\n");
	this.rip = "";
	console.line_counter = 0;
	gRIPUI.cursorRow = console.current_row;
	gRIPUI.cursorColumn = console.current_column;
};

///////////////////////////////////////////////////////////////////////////////////
// RIPUIGrid: Text in rows & columns, which only sends what changes

// Characters that go below the baseline.  In RIPv3's font, these can reach the gap below the row
// (see RIPUIGrid.coverGap()).
var RIPUI_DESCENDERS = /[gjpqyQ,;_()\[\]{}|$@\/\\]/;

// Constructor for a text grid
//
// Parameters:
//  pX, pY: The upper-left corner
//  pCols, pRows: The size in characters
//  pRowHeight: The height of a row in pixels.  The text is 8 pixels high.
//  pBackColor: The color number of the background
function RIPUIGrid(pX, pY, pCols, pRows, pRowHeight, pBackColor)
{
	this.x = pX;
	this.y = pY;
	this.cols = pCols;
	this.rows = pRows;
	this.rowH = pRowHeight;
	this.connectRows = true; // Whether line & block characters connect with the rows above & below
	this.textY = Math.floor((pRowHeight - 7) / 2); // The text's offset within a row
	this.maxX = pX + pCols * 8 - 1;
	this.cursor = null; // The cursor that is on the screen: { row, col, block }
	this.setBackColor(pBackColor);
	this.reset();
}

// Changes the background color.  reset() should be called after this.
//
// Parameters:
//  pBackColor: The color number
RIPUIGrid.prototype.setBackColor = function(pBackColor)
{
	this.back = pBackColor;
	this.cursorColor = (pBackColor === RIPUI_BLACK ? RIPUI_YELLOW : RIPUI_BLUE);
	this.blankChars = strRepeat(" ", this.cols);
	this.blankAttrs = strRepeat(String.fromCharCode(pBackColor * 16), this.cols);
};

// Marks the whole grid as blank on the screen.  This is for after its area has been
// filled with the background color.
RIPUIGrid.prototype.reset = function()
{
	this.shown = []; // What is on the screen.  \0 is for an unknown character.
	this.want = [];  // What should be on the screen
	for (var i = 0; i < this.rows; ++i)
	{
		this.shown.push({ c: this.blankChars, a: this.blankAttrs });
		this.want.push({ c: this.blankChars, a: this.blankAttrs });
	}
	this.cursor = null;
	this.marginRow = -1; // A row with a part of an old cursor to the left of it, or -1
};

// Shows text in a row, by drawing only the cells that are different
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow: The row number (0-based)
//  pChars: The text.  Its length must be the number of columns in the grid.
//  pAttrs: A string of the same length, with the attributes (see RIPUI_ATTR_*)
RIPUIGrid.prototype.setRow = function(pPen, pRow, pChars, pAttrs)
{
	var want = this.want[pRow];
	want.c = pChars;
	want.a = pAttrs;
	this.drawRow(pPen, pRow);
};

// Shows text with the same attribute for the whole row
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow: The row number (0-based)
//  pText: The text, which can have any length
//  pAttr: The attribute
RIPUIGrid.prototype.setRowText = function(pPen, pRow, pText, pAttr)
{
	this.setRow(pPen, pRow, ripUIPad(pText, this.cols), strRepeat(String.fromCharCode(pAttr), this.cols));
};

// Draws the cells of a row that are different from what is on the screen
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow: The row number (0-based)
RIPUIGrid.prototype.drawRow = function(pPen, pRow)
{
	var shown = this.shown[pRow];
	var want = this.want[pRow];
	if (shown.c === want.c && shown.a === want.a)
		return;
	if (this.cursor !== null && this.cursor.row === pRow)
		this.forgetCursorCells();

	var oldC = shown.c, oldA = shown.a, newC = want.c, newA = want.a;
	// Skip what is the same at the start & end
	var first = 0;
	while (oldC.charAt(first) === newC.charAt(first) && oldA.charAt(first) === newA.charAt(first))
		++first;
	var last = this.cols - 1;
	while (oldC.charAt(last) === newC.charAt(last) && oldA.charAt(last) === newA.charAt(last))
		--last;

	var y = this.y + pRow * this.rowH;
	var col, i;
	// Find the cells that have to be filled with the background, which are the ones
	// that have an old character in them or another background
	var fill = [];
	for (col = first; col <= last; ++col)
	{
		var newBack = newA.charCodeAt(col) >> 4;
		fill[col] = (oldA.charCodeAt(col) >> 4 !== newBack ||
		             (oldC.charAt(col) !== " " && oldC.charAt(col) !== newC.charAt(col)));
	}
	// Fill them, using one bar for cells that are near each other
	var MAX_GAP = 6;
	col = first;
	while (col <= last)
	{
		if (!fill[col])
		{
			++col;
			continue;
		}
		var back = newA.charCodeAt(col) >> 4;
		var end = col;
		for (i = col + 1; i <= last && i - end <= MAX_GAP && newA.charCodeAt(i) >> 4 === back; ++i)
		{
			if (fill[i])
				end = i;
		}
		for (i = col; i <= end; ++i)
			fill[i] = true;
		pPen.bar(back, this.x + col * 8, y, Math.min(this.maxX, this.x + end * 8 + 7), y + this.rowH - 1);
		// If the background changed & the rows above & below have the same one here, then cover
		// the gaps between them.  The gaps can also have parts of old characters.
		var oldText = oldC.substring(col, end + 1);
		var coverBoth = ((back !== this.back && this.backIsDifferent(oldA, back, col, end)) || /[\xb3-\xdf]/.test(oldText));
		if (coverBoth)
			this.coverGap(pPen, pRow, pRow - 1, back, col, end);
		if (coverBoth || RIPUI_DESCENDERS.test(oldText))
			this.coverGap(pPen, pRow, pRow + 1, back, col, end);
		col = end + 1;
	}
	// Write the text
	col = first;
	while (col <= last)
	{
		if (!this.needsText(oldC, oldA, newC, newA, fill, col))
		{
			++col;
			continue;
		}
		var color = newA.charCodeAt(col) & 0x0f;
		var textEnd = col;
		for (i = col + 1; i <= last && i - textEnd <= MAX_GAP; ++i)
		{
			// Spaces can be in the text with any color
			if (newC.charAt(i) === " ")
				continue;
			if ((newA.charCodeAt(i) & 0x0f) !== color)
				break;
			if (this.needsText(oldC, oldA, newC, newA, fill, i))
				textEnd = i;
		}
		pPen.text(color, this.x + col * 8, y + this.textY, newC.substring(col, textEnd + 1), false,
		          this.connectRows ? y : y + this.textY, this.connectRows ? this.rowH : 8);
		col = textEnd + 1;
	}
	shown.c = newC;
	shown.a = newA;
	this.joinLines(pPen, pRow, first, last);
	this.joinLines(pPen, pRow + 1, first, last);
};

// Helper for drawRow(): Connects line & block characters with the ones in the row above, since
// there can be a gap between the rows (see coverGap())
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow: The lower row
//  pCol, pEnd: The first & last column
RIPUIGrid.prototype.joinLines = function(pPen, pRow, pCol, pEnd)
{
	if (!this.connectRows || pRow < 1 || pRow >= this.rows)
		return;
	var upper = this.shown[pRow-1];
	var lower = this.shown[pRow];
	var joinable = /[\xb3-\xdf]/;
	if (!joinable.test(upper.c) || !joinable.test(lower.c))
		return;
	var y = this.y + pRow * this.rowH;
	var start = -1; // The start of a line of pixels to draw, relative to the grid
	var lineColor = -1;
	for (var col = pCol; col <= pEnd + 1; ++col)
	{
		var bits = 0;
		var color = -1;
		if (col <= pEnd && joinable.test(upper.c.charAt(col)) && joinable.test(lower.c.charAt(col)))
		{
			color = lower.a.charCodeAt(col) & 0x0f;
			if (color === (upper.a.charCodeAt(col) & 0x0f))
				bits = ripUIFontRow(upper.c.charCodeAt(col), 7) & ripUIFontRow(lower.c.charCodeAt(col), 0);
		}
		if (bits === 0 && start < 0)
			continue;
		for (var i = 0; i < 8; ++i)
		{
			var isSet = ((bits & (0x80 >> i)) !== 0);
			if (start >= 0 && (!isSet || color !== lineColor))
			{
				pPen.bar(lineColor, this.x + start, y - 1, this.x + col * 8 + i - 1, y);
				start = -1;
			}
			if (isSet && start < 0)
			{
				start = col * 8 + i;
				lineColor = color;
			}
		}
	}
};

// Helper for drawRow(): Returns whether any of the cells from pCol to pEnd have a background
// color other than pBack
RIPUIGrid.prototype.backIsDifferent = function(pAttrs, pBack, pCol, pEnd)
{
	for (var col = pCol; col <= pEnd; ++col)
	{
		if (pAttrs.charCodeAt(col) >> 4 !== pBack)
			return true;
	}
	return false;
};

// Helper for drawRow(): On a screen with more than 350 lines, there can be a gap between 2 rows.
// This covers it if both rows have the same background.
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow: The row that is being drawn
//  pOtherRow: The row above or below it
//  pBack: The background color
//  pCol, pEnd: The first & last column
RIPUIGrid.prototype.coverGap = function(pPen, pRow, pOtherRow, pBack, pCol, pEnd)
{
	if (pOtherRow < 0 || pOtherRow >= this.rows)
		return;
	var other = this.shown[pOtherRow];
	if (other.a.charCodeAt(pCol) >> 4 !== pBack || other.a.charCodeAt(pEnd) >> 4 !== pBack)
		return;
	var gapY = this.y + Math.max(pRow, pOtherRow) * this.rowH;
	pPen.bar(pBack, this.x + pCol * 8, gapY - 1, Math.min(this.maxX, this.x + pEnd * 8 + 7), gapY);
	// That covered a line of pixels of the other row, where line characters & the lower parts
	// of some letters can be
	var col = pCol;
	while (col <= pEnd)
	{
		var ch = other.c.charAt(col);
		if (ch === " " || ch === "\0" || other.a.charCodeAt(col) >> 4 !== pBack)
		{
			++col;
			continue;
		}
		var color = other.a.charCodeAt(col) & 0x0f;
		var end = col;
		while (end < pEnd && other.a.charCodeAt(end + 1) === other.a.charCodeAt(col) && !/[ \0]/.test(other.c.charAt(end + 1)))
			++end;
		var text = other.c.substring(col, end + 1);
		if (/[\xb0-\xdf]/.test(text) || (pOtherRow < pRow && (/[^\x00-\x7f]/.test(text) || RIPUI_DESCENDERS.test(text))))
		{
			var y = this.y + pOtherRow * this.rowH;
			pPen.text(color, this.x + col * 8, y + this.textY, text, false,
			          this.connectRows ? y : y + this.textY, this.connectRows ? this.rowH : 8);
		}
		col = end + 1;
	}
};

// Helper for drawRow(): Returns whether the character in a cell has to be written
RIPUIGrid.prototype.needsText = function(pOldC, pOldA, pNewC, pNewA, pFill, pCol)
{
	var ch = pNewC.charAt(pCol);
	return (ch !== " " && (pFill[pCol] || ch !== pOldC.charAt(pCol) ||
	                       (pNewA.charCodeAt(pCol) & 0x0f) !== (pOldA.charCodeAt(pCol) & 0x0f)));
};

// Marks the cells with the cursor as unknown, so that they'll be drawn again
RIPUIGrid.prototype.forgetCursorCells = function()
{
	if (this.cursor === null)
		return;
	var shown = this.shown[this.cursor.row];
	// The insert cursor is between 2 cells
	var start = Math.max(0, this.cursor.col - (this.cursor.block ? 0 : 1));
	var end = Math.min(this.cols - 1, this.cursor.col);
	shown.c = shown.c.substring(0, start) + strRepeat("\0", end - start + 1) + shown.c.substring(end + 1);
	if (this.cursor.col === 0 && !this.cursor.block)
		this.marginRow = this.cursor.row;
	this.cursor = null;
};

// Moves, shows, or hides the cursor
//
// Parameters:
//  pPen: A RIPUIPen
//  pRow, pCol: The position (0-based), or -1 for the row to hide the cursor
//  pBlock: Boolean - True for a block below the character (for overwrite mode), or false for
//          a vertical line before it (for insert mode)
RIPUIGrid.prototype.setCursor = function(pPen, pRow, pCol, pBlock)
{
	var old = this.cursor;
	if (old !== null && old.row === pRow && old.col === pCol && old.block === pBlock)
		return;
	if (old !== null)
	{
		this.forgetCursorCells();
		this.drawRow(pPen, old.row);
	}
	if (this.marginRow >= 0)
	{
		// The cursor was at the start of a row, so part of it was to the left of the grid
		var marginY = this.y + this.marginRow * this.rowH;
		pPen.bar(this.back, this.x - 1, marginY, this.x - 1, marginY + this.rowH - 1);
		this.marginRow = -1;
	}
	if (pRow < 0 || pRow >= this.rows)
		return;
	var x = this.x + pCol * 8;
	var y = this.y + pRow * this.rowH;
	if (pBlock)
		pPen.bar(this.cursorColor, x, y + this.rowH - 2, Math.min(this.maxX, x + 7), y + this.rowH - 1);
	else
		pPen.bar(this.cursorColor, x - 1, y, x, y + this.rowH - 1);
	this.cursor = { row: pRow, col: pCol, block: pBlock };
};

// Redraws a part of the grid that was covered by something else
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The corners of the part that was covered.  The part outside
//                      of the grid should have been taken care of already.
RIPUIGrid.prototype.uncover = function(pPen, pX0, pY0, pX1, pY1)
{
	var col0 = Math.max(0, Math.floor((pX0 - this.x) / 8));
	var col1 = Math.min(this.cols - 1, Math.floor((pX1 - this.x) / 8));
	var row0 = Math.max(0, Math.floor((pY0 - this.y) / this.rowH));
	var row1 = Math.min(this.rows - 1, Math.floor((pY1 - this.y) / this.rowH));
	if (col0 > col1 || row0 > row1)
		return;
	pPen.bar(this.back, this.x + col0 * 8, this.y + row0 * this.rowH,
	         Math.min(this.maxX, this.x + col1 * 8 + 7), this.y + (row1 + 1) * this.rowH - 1);
	var oldCursor = null;
	// Mark all of the rows as blank before drawing any, since drawRow() looks at the rows next to it
	for (var row = row0; row <= row1; ++row)
	{
		if (this.cursor !== null && this.cursor.row === row)
		{
			oldCursor = this.cursor;
			this.forgetCursorCells();
		}
		var shown = this.shown[row];
		shown.c = shown.c.substring(0, col0) + this.blankChars.substring(col0, col1 + 1) + shown.c.substring(col1 + 1);
		shown.a = shown.a.substring(0, col0) + this.blankAttrs.substring(col0, col1 + 1) + shown.a.substring(col1 + 1);
	}
	for (var row = row0; row <= row1; ++row)
		this.drawRow(pPen, row);
	if (oldCursor !== null)
	{
		this.marginRow = -1;
		this.setCursor(pPen, oldCursor.row, oldCursor.col, oldCursor.block);
	}
};

// Gets the row & column for a position on the screen
//
// Parameters:
//  pX, pY: The position
//
// Return value: An object with row and col, or null if it's outside of the grid
RIPUIGrid.prototype.cellAt = function(pX, pY)
{
	var row = Math.floor((pY - this.y) / this.rowH);
	// A click on the right half of a character goes to the position after it
	var col = Math.max(0, Math.min(this.cols - 1, Math.floor((pX - this.x + 4) / 8)));
	if (row < 0 || row >= this.rows || pX < this.x - 4 || pX > this.maxX + 4)
		return null;
	return { row: row, col: col };
};

///////////////////////////////////////////////////////////////////////////////////
// Text functions

// The Unicode characters for the CP437 characters from 128 to 255
var RIPUI_CP437_TO_UNICODE =
	"\xc7\xfc\xe9\xe2\xe4\xe0\xe5\xe7\xea\xeb\xe8\xef\xee\xec\xc4\xc5\xc9\xe6\xc6\xf4\xf6\xf2\xfb\xf9\xff\xd6\xdc\xa2\xa3\xa5\u20a7\u0192" +
	"\xe1\xed\xf3\xfa\xf1\xd1\xaa\xba\xbf\u2310\xac\xbd\xbc\xa1\xab\xbb" +
	"\u2591\u2592\u2593\u2502\u2524\u2561\u2562\u2556\u2555\u2563\u2551\u2557\u255d\u255c\u255b\u2510" +
	"\u2514\u2534\u252c\u251c\u2500\u253c\u255e\u255f\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u2567" +
	"\u2568\u2564\u2565\u2559\u2558\u2552\u2553\u256b\u256a\u2518\u250c\u2588\u2584\u258c\u2590\u2580" +
	"\u03b1\xdf\u0393\u03c0\u03a3\u03c3\xb5\u03c4\u03a6\u0398\u03a9\u03b4\u221e\u03c6\u03b5\u2229" +
	"\u2261\xb1\u2265\u2264\u2320\u2321\xf7\u2248\xb0\u2219\xb7\u221a\u207f\xb2\u25a0\xa0";
// Other common Unicode characters, and what to display for them
var RIPUI_UNICODE_SUBSTITUTES = {
	"\u2018": "'", "\u2019": "'", "\u201a": "'", "\u201c": "\"", "\u201d": "\"", "\u201e": "\"", "\u2010": "-", "\u2011": "-",
	"\u2012": "-", "\u2013": "-", "\u2014": "-", "\u2015": "-", "\u2026": "...", "\u2022": "\xfe", "\u2122": "(TM)", "\u20ac": "EUR",
	"\xa9": "(C)", "\xae": "(R)", "\xd7": "x", "\u2713": "\xfb", "\u2714": "\xfb", "\u200b": "", "\ufeff": "", "\ufe0f": ""
};

// Makes text a certain length, by adding spaces or removing the end
//
// Parameters:
//  pText: The text
//  pWidth: The length
//
// Return value: The text with that length
function ripUIPad(pText, pWidth)
{
	var text = ripUIPlainText(pText);
	if (text.length > pWidth)
		return text.substr(0, pWidth);
	return text + strRepeat(" ", pWidth - text.length);
}

// Makes text that can be displayed: Removes attribute codes & replaces control characters
// with spaces.  Text from messages should be converted with ripUIMsgText() first.
//
// Parameters:
//  pText: The text (CP437)
//
// Return value: The converted text
function ripUIPlainText(pText)
{
	var text = (typeof(pText) === "string" ? pText : String(pText));
	if (/[\x00-\x1f\x7f]/.test(text))
		text = text.replace(/\x01./g, "").replace(/[\x00-\x1f\x7f]/g, " ");
	return text.replace(/[^\x00-\xff]/g, "?");
}

// Converts text from a message or the BBS configuration, which can be CP437 or UTF-8, to text
// that can be displayed
//
// Parameters:
//  pText: The text
//
// Return value: The CP437 text, without attribute codes & control characters
function ripUIMsgText(pText)
{
	if (typeof(pText) !== "string")
		return "";
	// A poll's text is either all UTF-8 or all CP437
	var text = pText;
	var notUTF8 = /[\x80-\xff]/.test(text.replace(/[\xc2-\xdf][\x80-\xbf]|[\xe0-\xef][\x80-\xbf]{2}|[\xf0-\xf4][\x80-\xbf]{3}/g, ""));
	if (/[\x80-\xff]/.test(text) && !notUTF8)
	{
		text = text.replace(/[\xc2-\xdf][\x80-\xbf]|[\xe0-\xef][\x80-\xbf]{2}|[\xf0-\xf4][\x80-\xbf]{3}/g, function(pBytes) {
			if (pBytes.length === 4) // Such as an emoji
				return "?";
			var code = pBytes.charCodeAt(0) & (pBytes.length === 2 ? 0x1f : 0x0f);
			for (var i = 1; i < pBytes.length; ++i)
				code = (code << 6) | (pBytes.charCodeAt(i) & 0x3f);
			var ch = String.fromCharCode(code);
			var idx = RIPUI_CP437_TO_UNICODE.indexOf(ch);
			if (idx >= 0)
				return String.fromCharCode(128 + idx);
			return (RIPUI_UNICODE_SUBSTITUTES.hasOwnProperty(ch) ? RIPUI_UNICODE_SUBSTITUTES[ch] : "?");
		});
	}
	return ripUIPlainText(text);
}

// Gets a line from text.dat, for displaying it in a window
//
// Parameters:
//  pTextNum: The number of the line, from text.js
//
// Return value: The text on one line, without attribute codes, @-codes, and hotkey marks
function ripUIBBSText(pTextNum)
{
	var text = String(bbs.text(pTextNum)).replace(/\x01./g, "").replace(/[\r\n]+/g, " ");
	return trimSpaces(ripUIMsgText(text.replace(/@[A-Z_][^@ ]*@/g, "").replace(/~/g, "")), true, true, true);
}

// Shortens text if it's too long, with 2 periods at the end
//
// Parameters:
//  pText: The text (CP437)
//  pMaxLen: The maximum length
//
// Return value: The text
function ripUIShorten(pText, pMaxLen)
{
	var text = ripUIPlainText(pText);
	if (text.length <= pMaxLen)
		return text;
	return text.substr(0, Math.max(0, pMaxLen - 2)) + "..";
}

// Splits text into lines
//
// Parameters:
//  pText: The text (CP437), which can have \n in it
//  pWidth: The maximum length of a line
//
// Return value: An array of strings, with at least 1 element
function ripUIWrap(pText, pWidth)
{
	var lines = [];
	var paragraphs = pText.split("\n");
	for (var i = 0; i < paragraphs.length; ++i)
	{
		var text = ripUIPlainText(paragraphs[i]).replace(/ +$/, "");
		while (text.length > pWidth)
		{
			var end = text.lastIndexOf(" ", pWidth);
			// Don't break at the indentation
			if (end <= text.search(/[^ ]/))
				end = pWidth;
			lines.push(text.substr(0, end).replace(/ +$/, ""));
			text = text.substr(end).replace(/^ +/, "");
		}
		lines.push(text);
	}
	return lines;
}

// Makes a row for a list or grid from text with different colors
//
// Parameters:
//  pParts: An array with the text & colors, one after the other: [text, color, text, color, ...]
//  pCols: The number of columns
//  pBack: Optional - The background color.  Defaults to white.
//
// Return value: An object with the properties c (text) and a (attributes)
function ripUIRow(pParts, pCols, pBack)
{
	var back = (typeof(pBack) === "number" ? pBack : RIPUI_WHITE) * 16;
	var chars = "";
	var attrs = "";
	for (var i = 0; i + 1 < pParts.length; i += 2)
	{
		var text = ripUIPlainText(pParts[i]).substr(0, pCols - chars.length);
		chars += text;
		attrs += strRepeat(String.fromCharCode(pParts[i+1] + back), text.length);
	}
	return {
		c: chars + strRepeat(" ", pCols - chars.length),
		a: attrs + strRepeat(String.fromCharCode(RIPUI_BLACK + back), pCols - attrs.length)
	};
}

///////////////////////////////////////////////////////////////////////////////////
// Icons.  These are drawn on a 32x32 grid, and scaled.  They are lit from the
// upper-left and have dark outlines.

// Constructor for an object that draws in the coordinates of an icon
//
// Parameters:
//  pPen: A RIPUIPen
//  pX, pY: The upper-left corner
//  pSize: The width & height in pixels
function RIPUIIconGrid(pPen, pX, pY, pSize)
{
	this.pen = pPen;
	this.x = pX;
	this.y = pY;
	this.scale = (pSize - 1) / 31;
	this.big = (pSize >= 28);
}
// Returns the screen X coordinate for an icon X coordinate
RIPUIIconGrid.prototype.gx = function(pX)
{
	return this.x + Math.round(pX * this.scale);
};
// Returns the screen Y coordinate for an icon Y coordinate
RIPUIIconGrid.prototype.gy = function(pY)
{
	return this.y + Math.round(pY * this.scale);
};
// Draws a polygon with a black outline (or none, if pNoOutline is true)
RIPUIIconGrid.prototype.poly = function(pFill, pCoords, pNoOutline)
{
	var coords = [];
	for (var i = 0; i < pCoords.length; ++i)
		coords.push(i % 2 === 0 ? this.gx(pCoords[i]) : this.gy(pCoords[i]));
	this.pen.polygon(pFill, pNoOutline ? null : RIPUI_BLACK, coords);
};
// Draws a filled rectangle
RIPUIIconGrid.prototype.bar = function(pFill, pX0, pY0, pX1, pY1)
{
	this.pen.bar(pFill, this.gx(pX0), this.gy(pY0), this.gx(pX1), this.gy(pY1));
};
// Draws a filled rectangle with a black outline
RIPUIIconGrid.prototype.box = function(pFill, pX0, pY0, pX1, pY1)
{
	this.bar(pFill, pX0, pY0, pX1, pY1);
	this.pen.frame(RIPUI_BLACK, this.gx(pX0), this.gy(pY0), this.gx(pX1), this.gy(pY1));
};
// Draws a line
RIPUIIconGrid.prototype.line = function(pColor, pX0, pY0, pX1, pY1)
{
	this.pen.line(pColor, this.gx(pX0), this.gy(pY0), this.gx(pX1), this.gy(pY1));
};
// Draws an oval, with a black outline if pOutlined is true
RIPUIIconGrid.prototype.oval = function(pFill, pOutlined, pX, pY, pRadX, pRadY)
{
	this.pen.oval(pFill, pOutlined ? RIPUI_BLACK : null, this.gx(pX), this.gy(pY),
	              Math.max(1, Math.round(pRadX * this.scale)), Math.max(1, Math.round(pRadY * this.scale)));
};
// Draws a sheet of paper with a folded corner
RIPUIIconGrid.prototype.page = function()
{
	this.poly(RIPUI_WHITE, [6,2, 19,2, 25,8, 25,29, 6,29]);
	this.poly(RIPUI_GRAY, [19,2, 19,8, 25,8]);
};
// Draws a round badge with a highlight
RIPUIIconGrid.prototype.ball = function(pDark, pLight)
{
	this.oval(pDark, true, 15, 15, 14, 14);
	this.oval(pLight, false, 14, 14, 10, 10);
};

// The functions that draw the icons
var RIPUI_ICONS = {
	ballot: function(g)
	{
		// A ballot going into a box
		g.poly(RIPUI_WHITE, [9,1, 23,1, 23,16, 9,16]);
		g.poly(RIPUI_GREEN, [11,7, 13,5, 15,8, 20,3, 22,5, 15,12], true);
		g.poly(RIPUI_SKY, [5,13, 26,13, 31,19, 0,19]);
		g.bar(RIPUI_BLACK, 7, 15, 24, 16);
		g.bar(RIPUI_WHITE, 9, 10, 23, 14);
		g.poly(RIPUI_BLUE, [0,19, 31,19, 31,30, 0,30]);
		g.line(RIPUI_SKY, 1, 20, 30, 20);
		if (g.big)
		{
			g.bar(RIPUI_WHITE, 11, 23, 20, 27);
			g.line(RIPUI_RED, 12, 25, 19, 25);
		}
	},
	answerAll: function(g)
	{
		// Ballots on top of each other
		g.box(RIPUI_GRAY, 10, 1, 29, 20);
		g.box(RIPUI_WHITE, 6, 5, 25, 25);
		g.box(RIPUI_WHITE, 2, 9, 21, 30);
		g.poly(RIPUI_GREEN, [4,18, 7,15, 10,19, 17,11, 20,14, 10,25], true);
		g.line(RIPUI_DKGRAY, 5, 27, 18, 27);
	},
	create: function(g)
	{
		g.page();
		g.line(RIPUI_SKY, 9, 11, 17, 11);
		g.line(RIPUI_SKY, 9, 15, 15, 15);
		g.line(RIPUI_SKY, 9, 19, 12, 19);
		g.poly(RIPUI_AMBER, [24,8, 29,13, 17,26, 12,21]);
		g.line(RIPUI_YELLOW, 24, 10, 14, 21);
		g.poly(RIPUI_LTRED, [24,8, 27,5, 31,9, 29,13]);
		g.poly(RIPUI_WHITE, [12,21, 17,26, 10,28]);
	},
	results: function(g)
	{
		// A bar chart
		g.box(RIPUI_WHITE, 1, 2, 30, 29);
		g.box(RIPUI_LTRED, 5, 15, 10, 26);
		g.box(RIPUI_BLUE, 13, 6, 18, 26);
		g.box(RIPUI_LTGREEN, 21, 11, 26, 26);
	},
	stats: function(g)
	{
		// A podium
		g.box(RIPUI_GRAY, 1, 18, 11, 30);
		g.box(RIPUI_BROWN, 21, 22, 31, 30);
		g.box(RIPUI_AMBER, 11, 12, 21, 30);
		g.line(RIPUI_YELLOW, 12, 13, 20, 13);
		g.poly(RIPUI_YELLOW, [16,0, 18,4, 22,4, 19,6, 20,10, 16,8, 12,10, 13,6, 10,4, 14,4]);
		g.bar(RIPUI_BLACK, 16, 17, 16, 24);
	},
	folder: function(g)
	{
		g.poly(RIPUI_AMBER, [2,6, 11,6, 14,9, 28,9, 28,27, 2,27]);
		g.poly(RIPUI_YELLOW, [6,13, 31,13, 28,27, 2,27]);
	},
	quit: function(g)
	{
		// An open door & an arrow going out
		g.box(RIPUI_DKGRAY, 3, 2, 19, 29);
		g.poly(RIPUI_BROWN, [3,2, 12,6, 12,31, 3,29]);
		g.bar(RIPUI_YELLOW, 9, 17, 10, 19);
		g.poly(RIPUI_LTGREEN, [15,13, 22,13, 22,8, 31,16, 22,24, 22,19, 15,19]);
	},
	person: function(g)
	{
		g.poly(RIPUI_BLUE, [3,30, 4,23, 9,19, 22,19, 27,23, 28,30]);
		g.oval(RIPUI_AMBER, true, 15, 11, 7, 9);
	},
	// Arrows for going to other polls
	first: function(g)
	{
		g.bar(RIPUI_BLACK, 6, 7, 9, 24);
		g.poly(RIPUI_BLACK, [24,7, 24,24, 12,16]);
	},
	previous: function(g)
	{
		g.poly(RIPUI_BLACK, [21,6, 21,25, 9,16]);
	},
	next: function(g)
	{
		g.poly(RIPUI_BLACK, [10,6, 10,25, 22,16]);
	},
	last: function(g)
	{
		g.bar(RIPUI_BLACK, 22, 7, 25, 24);
		g.poly(RIPUI_BLACK, [7,7, 7,24, 19,16]);
	},
	help: function(g)
	{
		g.ball(RIPUI_GREEN, RIPUI_LTGREEN);
		g.poly(RIPUI_WHITE, [9,10, 12,6, 18,6, 21,9, 21,13, 17,16, 17,19, 13,19, 13,14, 17,12, 17,10, 13,10, 12,12]);
		g.box(RIPUI_WHITE, 13, 21, 17, 25);
	},
	info: function(g)
	{
		g.ball(RIPUI_BLUE, RIPUI_SKY);
		g.bar(RIPUI_WHITE, 14, 7, 17, 10);
		g.bar(RIPUI_WHITE, 12, 13, 17, 14);
		g.bar(RIPUI_WHITE, 14, 14, 17, 22);
		g.bar(RIPUI_WHITE, 12, 22, 19, 23);
	},
	warning: function(g)
	{
		g.poly(RIPUI_AMBER, [15,2, 17,2, 30,27, 29,29, 2,29, 1,27]);
		g.poly(RIPUI_YELLOW, [16,6, 26,26, 5,26], true);
		g.bar(RIPUI_BLACK, 15, 12, 17, 20);
		g.bar(RIPUI_BLACK, 15, 23, 17, 25);
	}
};

// Draws an icon
//
// Parameters:
//  pPen: A RIPUIPen
//  pName: The name of an icon in RIPUI_ICONS
//  pX, pY: The upper-left corner
//  pSize: The width & height in pixels
function ripUIIcon(pPen, pName, pX, pY, pSize)
{
	RIPUI_ICONS[pName](new RIPUIIconGrid(pPen, pX, pY, pSize));
}

///////////////////////////////////////////////////////////////////////////////////
// Controls

// Returns the X coordinate of the right side of a window tab
//
// Parameters:
//  pX0: The left side of the tab
//  pTitle: The title
//
// Return value: The X coordinate of the right side
function ripUITabRight(pX0, pTitle)
{
	return pX0 + 32 + pTitle.length * 8;
}

// Draws a yellow window tab, like BeOS has
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0: The upper-left corner
//  pY1: The bottom
//  pTitle: The title
//  pX1: The right side (see ripUITabRight())
function ripUIDrawTab(pPen, pX0, pY0, pY1, pTitle, pX1)
{
	var x1 = pX1;
	pPen.gradient(RIPUI_YELLOW, RIPUI_AMBER, pX0 + 1, pY0 + 1, x1 - 1, pY1);
	pPen.line(RIPUI_DKGRAY, pX0, pY0, x1, pY0);
	pPen.line(RIPUI_DKGRAY, pX0, pY0, pX0, pY1);
	pPen.line(RIPUI_DKGRAY, x1, pY0, x1, pY1);
	pPen.line(RIPUI_WHITE, pX0 + 1, pY0 + 1, x1 - 1, pY0 + 1);
	pPen.line(RIPUI_WHITE, pX0 + 1, pY0 + 1, pX0 + 1, pY1);
	pPen.line(RIPUI_BROWN, x1 - 1, pY0 + 2, x1 - 1, pY1);
	// Close box
	var boxY = pY0 + Math.floor((pY1 - pY0 - 10) / 2) + 1;
	pPen.bar(RIPUI_WHITE, pX0 + 6, boxY, pX0 + 11, boxY + 5);
	pPen.bevel(RIPUI_BROWN, RIPUI_BROWN, pX0 + 5, boxY, pX0 + 15, boxY + 10);
	pPen.text(RIPUI_BLACK, pX0 + 24, pY0 + Math.floor((pY1 - pY0 - 7) / 2) + 1, pTitle);
}

// Draws the edge of a button.  This can be drawn over an existing button to show or
// hide the keyboard focus without redrawing the rest of it.
//
// Parameters:
//  pPen: A RIPUIPen
//  pButton: An object with x, y, w, and h
//  pFocused: Boolean - Whether the button has the keyboard focus
function ripUIDrawButtonEdge(pPen, pButton, pFocused)
{
	var x1 = pButton.x + pButton.w - 1;
	var y1 = pButton.y + pButton.h - 1;
	pPen.frame(pFocused ? RIPUI_BLUE : RIPUI_DKGRAY, pButton.x, pButton.y, x1, y1);
	if (pFocused)
		pPen.frame(RIPUI_BLUE, pButton.x + 1, pButton.y + 1, x1 - 1, y1 - 1);
	else
		pPen.bevel(RIPUI_WHITE, RIPUI_GRAY, pButton.x + 1, pButton.y + 1, x1 - 1, y1 - 1);
}

// Draws a button
//
// Parameters:
//  pPen: A RIPUIPen
//  pButton: An object with x, y, w, h, label, and optionally icon
//  pFocused: Boolean - Whether the button has the keyboard focus
function ripUIDrawButton(pPen, pButton, pFocused)
{
	var x1 = pButton.x + pButton.w - 1;
	var y1 = pButton.y + pButton.h - 1;
	// White with a gray lower edge.  It's plain behind the label, so it's easy to read.
	pPen.bar(RIPUI_WHITE, pButton.x + 1, pButton.y + 1, x1 - 1, y1 - 1);
	pPen.blend(RIPUI_GRAY, 2, pButton.x + 2, y1 - 4, x1 - 2, y1 - 3);
	pPen.bar(RIPUI_GRAY, pButton.x + 2, y1 - 2, x1 - 2, y1 - 1);
	ripUIDrawButtonEdge(pPen, pButton, pFocused);
	var contentW = pButton.label.length * 8 + (pButton.icon ? 19 : 0);
	var x = pButton.x + Math.floor((pButton.w - contentW) / 2);
	if (pButton.icon)
	{
		ripUIIcon(pPen, pButton.icon, x, pButton.y + Math.floor((pButton.h - 15) / 2), 15);
		x += 19;
	}
	pPen.text(RIPUI_BLACK, x, pButton.y + Math.floor((pButton.h - 8) / 2), pButton.label);
}

// Draws a recessed field
//
// Parameters:
//  pPen: A RIPUIPen
//  pColor: The color number of the inside, or -1 to only draw the edge
//  pX0, pY0, pX1, pY1: The corners
function ripUIDrawField(pPen, pColor, pX0, pY0, pX1, pY1)
{
	if (pColor >= 0)
		pPen.bar(pColor, pX0, pY0, pX1, pY1);
	pPen.bevel(RIPUI_DKGRAY, RIPUI_WHITE, pX0, pY0, pX1, pY1);
}

// Draws a check box (11x10), with a blue X if it's checked
//
// Parameters:
//  pPen: A RIPUIPen
//  pX, pY: The upper-left corner
//  pChecked: Boolean - Whether it's checked
function ripUIDrawCheckBox(pPen, pX, pY, pChecked)
{
	pPen.bar(RIPUI_WHITE, pX + 1, pY + 1, pX + 9, pY + 8);
	pPen.frame(RIPUI_DKGRAY, pX, pY, pX + 10, pY + 9);
	if (!pChecked)
		return;
	for (var i = 0; i < 2; ++i)
	{
		pPen.line(RIPUI_BLUE, pX + 2 + i, pY + 2, pX + 7 + i, pY + 7);
		pPen.line(RIPUI_BLUE, pX + 2 + i, pY + 7, pX + 7 + i, pY + 2);
	}
}

// Draws a radio button (11x10)
//
// Parameters:
//  pPen: A RIPUIPen
//  pX, pY: The upper-left corner
//  pChecked: Boolean - Whether it's the chosen one
function ripUIDrawRadioButton(pPen, pX, pY, pChecked)
{
	pPen.oval(RIPUI_WHITE, RIPUI_DKGRAY, pX + 5, pY + 5, 5, 5);
	if (pChecked)
		pPen.oval(RIPUI_BLUE, null, pX + 5, pY + 5, 2, 2);
}

// Draws a frame around a group of things, with a label at the top
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The corners
//  pLabel: The label
function ripUIDrawGroup(pPen, pX0, pY0, pX1, pY1, pLabel)
{
	pPen.frame(RIPUI_WHITE, pX0 + 1, pY0 + 1, pX1 + 1, pY1 + 1);
	pPen.frame(RIPUI_DKGRAY, pX0, pY0, pX1, pY1);
	pPen.bar(RIPUI_GRAY, pX0 + 8, pY0 - 1, pX0 + 15 + pLabel.length * 8, pY0 + 2);
	pPen.text(RIPUI_BLACK, pX0 + 12, pY0 - 3, pLabel);
}

// Returns whether a position is within an object that has x, y, w, and h
//
// Parameters:
//  pObj: The object
//  pX, pY: The position
function ripUIContains(pObj, pX, pY)
{
	return (pX >= pObj.x && pX < pObj.x + pObj.w && pY >= pObj.y && pY < pObj.y + pObj.h);
}

// Creates a vertical scrollbar (from rip_scrollbar.js) in this style
//
// Parameters:
//  pX, pY: The upper-left corner
//  pHeight: The height
//
// Return value: A RIPScrollbar
function ripUICreateScrollbar(pX, pY, pHeight)
{
	var scrollbar = new RIPScrollbar(pX, pY, RIPUI_SCROLLBAR_W, pHeight);
	scrollbar.colors.track = RIPUI_DKGRAY;
	scrollbar.colors.thumb = RIPUI_GRAY;
	scrollbar.colors.arrowBg = RIPUI_GRAY;
	scrollbar.colors.arrowFg = RIPUI_BLACK;
	scrollbar.colors.bevelBright = RIPUI_WHITE;
	scrollbar.colors.bevelDark = RIPUI_DKGRAY;
	scrollbar.computeLayout();
	scrollbar.shownThumb = ""; // Where the thumb is on the screen
	return scrollbar;
}

// Draws a scrollbar, or only its thumb if that's all that changed
//
// Parameters:
//  pPen: A RIPUIPen
//  pScrollbar: The scrollbar
//  pTotal: The total number of lines
//  pVisible: The number of lines that fit
//  pTop: The index of the line at the top
//  pFull: Boolean - Whether to draw all of it
//
// Return value: Boolean - Whether the thumb moved (and the mouse fields have to be updated)
function ripUIDrawScrollbar(pPen, pScrollbar, pTotal, pVisible, pTop, pFull)
{
	pScrollbar.setScrollState(pTotal, pVisible, Math.max(0, Math.min(pTop, pTotal - pVisible)));
	var thumb = pScrollbar.getThumbGeometry();
	var thumbPos = thumb.y + "," + thumb.h;
	if (!pFull && thumbPos === pScrollbar.shownThumb)
		return false;
	pScrollbar.shownThumb = thumbPos;
	if (pFull)
	{
		// All of it is filled first, so that there aren't gaps on a stretched screen
		pPen.bar(RIPUI_DKGRAY, pScrollbar.pos.x, pScrollbar.pos.y, pScrollbar.pos.x + pScrollbar.size.width - 1,
		         pScrollbar.pos.y + pScrollbar.size.height - 1);
		pPen.foreign(pScrollbar.buildFullRIP());
	}
	else
		pPen.foreign(pScrollbar.buildThumbRIP());
	// Grip lines
	if (thumb.h >= 14)
	{
		for (var i = -1; i <= 1; ++i)
		{
			var y = thumb.y + Math.floor(thumb.h / 2) + i * 2;
			pPen.bar(RIPUI_DKGRAY, pScrollbar.pos.x + 4, y, pScrollbar.pos.x + pScrollbar.size.width - 5, y);
		}
	}
	return true;
}

// Returns RIP commands that set up the mouse fields: One for the whole screen, and one
// for a scrollbar thumb (so that it can be dragged).
//
// Parameters:
//  pScrollbar: The scrollbar that can be used now, or null if there isn't one
//
// Return value: A string of RIP commands
function ripUIMouseFields(pScrollbar)
{
	// In a mouse field, ^_ means Ctrl-_, and $X$ and $Y$ are replaced with the
	// 4-digit mouse coordinates when the button is released.
	var rip = RIPKillMouseFields() + RIPMouseNumeric(0, 0, 0, 639, 349, false, false, 0, "^_C$X$$Y$");
	if (pScrollbar && pScrollbar.totalItems > pScrollbar.visibleCount)
	{
		var thumb = pScrollbar.getThumbGeometry();
		rip += RIPMouseNumeric(0, pScrollbar.pos.x, thumb.y, pScrollbar.pos.x + pScrollbar.size.width - 1,
		                       thumb.y + thumb.h - 1, false, false, 0, "^_T$X$$Y$");
		pScrollbar.grabOffset = Math.floor(thumb.h / 2);
	}
	return rip;
}

// Figures out what a mouse click on a scrollbar does
//
// Parameters:
//  pScrollbar: The scrollbar
//  pEvent: The event from ripUIGetEvent()
//
// Return value: The new index of the line at the top, or -1 if it wasn't for the scrollbar
function ripUIScrollbarClick(pScrollbar, pEvent)
{
	var maxTop = pScrollbar.totalItems - pScrollbar.visibleCount;
	var top = pScrollbar.topIndex;
	var layout = pScrollbar._layout;
	var thumb = pScrollbar.getThumbGeometry();
	if (pEvent.type === "thumb")
	{
		// Put the middle of the thumb at the mouse pointer.  If it was only clicked, don't move it.
		if (pEvent.y >= thumb.y && pEvent.y < thumb.y + thumb.h)
			return top;
		var room = layout.trackHeight - thumb.h;
		if (room <= 0)
			return top;
		top = Math.round((pEvent.y - pScrollbar.grabOffset - layout.trackTop) * maxTop / room);
	}
	else
	{
		if (pEvent.x < layout.left || pEvent.x > layout.right || pEvent.y < layout.top || pEvent.y > layout.bottom)
			return -1;
		if (pEvent.y <= layout.arrowUpBot)
			--top;
		else if (pEvent.y >= layout.arrowDnTop)
			++top;
		else
			top += (pEvent.y < thumb.y ? -1 : 1) * pScrollbar.visibleCount;
	}
	return Math.max(0, Math.min(top, maxTop));
}

///////////////////////////////////////////////////////////////////////////////////
// Input

// Reads the rest of what a mouse field sent, after RIPUI_CLICK_PREFIX
//
// Return value: An event (see ripUIGetEvent()), or null if it wasn't from a mouse field
function ripUIReadMouse()
{
	// The mouse fields send a letter and two 4-digit coordinates after the prefix.
	// What the warning about inactivity puts in the input buffer is also read here.
	var type = console.inkey(K_NONE, 500);
	if (type === "R")
		ripUIRepaintAll();
	if (type !== "C" && type !== "T")
		return null;
	var digits = "";
	while (digits.length < 8)
	{
		var digit = console.inkey(K_NONE, 500);
		if (typeof(digit) !== "string" || !/^[0-9]$/.test(digit))
			return null;
		digits += digit;
	}
	return {
		type: (type === "T" ? "thumb" : "click"), key: "",
		x: parseInt(digits.substr(0, 4), 10), y: parseInt(digits.substr(4), 10)
	};
}

// Waits for a key or a mouse click
//
// Return value: An object with the following properties:
//               type: "key", "click", or "thumb" (when a scrollbar thumb was dragged)
//               key: For a key, the key (which can be null or blank, if the input timed out or the
//                    user is no longer online)
//               x and y: For the other types, the position of the mouse pointer
function ripUIGetEvent()
{
	while (true)
	{
		if (!ripUIInputWaiting())
			ripUIDoLateDraws();
		if (gRIPUI.shownTray !== ripUITrayText() && !ripUIInputWaiting())
		{
			ripUIDrawTrayText(gRIPUI.pen);
			gRIPUI.pen.flush();
		}
		var key = console.getkey(RIPUI_KEY_MODE);
		// If Synchronet displayed something while waiting (such as a warning about the time
		// left), then it's on top of the graphics
		if (console.current_row !== gRIPUI.cursorRow || console.current_column !== gRIPUI.cursorColumn)
			ripUIRepaintAll();
		if (key !== RIPUI_CLICK_PREFIX)
			return { type: "key", key: key };
		var event = ripUIReadMouse();
		if (event !== null)
			return event;
		if (!bbs.online)
			return { type: "key", key: "" };
	}
}

// Returns whether there is input that hasn't been read yet, in which case drawing
// something that will change again soon can wait.
function ripUIInputWaiting()
{
	return (console.input_buffer_level > 0);
}

// Draws a control after the user changed it.  If there is more input waiting, then it's drawn
// later, since it will probably change again.
//
// Parameters:
//  pControl: An object with an update() function, which draws it
function ripUIDrawControl(pControl)
{
	if (!ripUIInputWaiting())
		pControl.update();
	else if (gRIPUI.lateDraws.indexOf(pControl) < 0)
		gRIPUI.lateDraws.push(pControl);
}

// Draws the controls that weren't drawn by ripUIDrawControl() yet
function ripUIDoLateDraws()
{
	var controls = gRIPUI.lateDraws;
	gRIPUI.lateDraws = [];
	if (gRIPUI.active && !gRIPUI.needPaint)
	{
		for (var i = 0; i < controls.length; ++i)
			controls[i].update();
	}
}

///////////////////////////////////////////////////////////////////////////////////
// RIPUIWindow: A window on top of the main one

// Constructor for a window
//
// Parameters:
//  pTitle: The title, or a blank string for a window without a tab (such as a menu)
//  pWidth, pHeight: The size in pixels, including the tab
//  pX, pY: Optional - The upper-left corner.  The window is centered by default.
function RIPUIWindow(pTitle, pWidth, pHeight, pX, pY)
{
	this.title = ripUIPlainText(pTitle);
	this.w = pWidth;
	this.h = pHeight;
	this.x = (typeof(pX) === "number" ? pX : Math.floor((638 - pWidth) / 2));
	this.y = (typeof(pY) === "number" ? pY : Math.floor((350 + RIPUI_MIN_Y - pHeight) / 2));
	this.y = Math.max(RIPUI_MIN_Y, Math.min(this.y, RIPUI_MAX_Y - pHeight));
	// If only a part of the main window's tab would be visible above this window, then cover it
	if (this.y < RIPUI_MIN_Y + RIPUI_TAB_H)
		this.y = RIPUI_MIN_Y;
	this.bodyY = this.y + (this.title.length > 0 ? RIPUI_TAB_H : 0);
	this.tabX1 = ripUITabRight(this.x, this.title);
	this.buttons = [];
	this.focus = -1;       // The index of the button with the keyboard focus
	this.scrollbar = null; // A scrollbar, if it has one
	this.onPaint = null;   // A function to draw what is in the window.  Parameter: The pen
	this.isOpen = false;
}

// Adds a row of buttons at the bottom right
//
// Parameters:
//  pButtons: An array of objects with the properties id, label, and optionally icon & key
//            (an uppercase key that does the same as the button) & w (the width)
//  pFocus: The index of the button that has the keyboard focus, or -1 for none
RIPUIWindow.prototype.addButtons = function(pButtons, pFocus)
{
	var x = this.x + this.w - 6;
	for (var i = pButtons.length - 1; i >= 0; --i)
	{
		var button = pButtons[i];
		if (!button.w)
			button.w = Math.max(60, button.label.length * 8 + (button.icon ? 19 : 0) + 16);
		button.h = RIPUI_BUTTON_H;
		x -= button.w;
		button.x = x;
		button.y = this.y + this.h - RIPUI_BUTTON_H - 6;
		x -= 5;
	}
	this.buttons = pButtons;
	this.focus = pFocus;
};

// Draws the window
//
// Parameters:
//  pPen: A RIPUIPen
RIPUIWindow.prototype.paint = function(pPen)
{
	var x1 = this.x + this.w - 1;
	var y1 = this.y + this.h - 1;
	// Shadow
	pPen.bar(RIPUI_DKGRAY, x1 + 1, this.bodyY + 3, x1 + 2, y1 + 2);
	pPen.bar(RIPUI_DKGRAY, this.x + 3, y1 + 1, x1 + 2, y1 + 2);
	if (this.title.length > 0)
		ripUIDrawTab(pPen, this.x, this.y, this.bodyY, this.title, this.tabX1);
	pPen.bar(RIPUI_GRAY, this.x, this.bodyY, x1, y1);
	pPen.frame(RIPUI_DKGRAY, this.x, this.bodyY, x1, y1);
	pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, this.x + 1, this.bodyY + 1, x1 - 1, y1 - 1);
	if (this.onPaint)
		this.onPaint(pPen);
	for (var i = 0; i < this.buttons.length; ++i)
		ripUIDrawButton(pPen, this.buttons[i], i === this.focus);
};

// Makes the tab of this window wide enough to cover the tab of a window behind it, so that the
// end of the other title doesn't look like a part of this window's title
//
// Parameters:
//  pX0, pY0: The upper-left corner of the tab of the other window
//  pY1: The bottom of it
//  pX1: The right side of it
RIPUIWindow.prototype.coverTab = function(pX0, pY0, pY1, pX1)
{
	if (this.title.length > 0 && pY0 < this.bodyY && pY1 > this.y && pX0 < this.tabX1 && pX1 < this.x + this.w)
		this.tabX1 = Math.max(this.tabX1, pX1);
};

// Opens the window and draws it
//
// Parameters:
//  pOldWin: Optional - Another window to close, with the same size & position.  Since this window
//           will be covering it, what is behind it isn't drawn.
RIPUIWindow.prototype.open = function(pOldWin)
{
	if (pOldWin && pOldWin.isOpen)
	{
		pOldWin.isOpen = false;
		gRIPUI.windows.splice(gRIPUI.windows.indexOf(pOldWin), 1);
		this.coverTab(pOldWin.x, pOldWin.y, pOldWin.bodyY, pOldWin.tabX1);
		gRIPUI.lateDraws = [];
	}
	ripUIDoLateDraws(); // For the window behind this one
	ripUIEnsurePainted();
	if (gRIPUI.showMain)
		this.coverTab(RIPUI_MAIN.x0, RIPUI_MAIN.y0, RIPUI_MAIN.bodyY, ripUITabRight(RIPUI_MAIN.x0, RIPUI_MAIN.title));
	for (var i = 0; i < gRIPUI.windows.length; ++i)
	{
		var win = gRIPUI.windows[i];
		this.coverTab(win.x, win.y, win.bodyY, win.tabX1);
	}
	gRIPUI.windows.push(this);
	this.isOpen = true;
	this.paint(gRIPUI.pen);
	gRIPUI.pen.raw(ripUIMouseFields(this.scrollbar));
	gRIPUI.pen.flush();
};

// Closes the window, and redraws what was behind it
RIPUIWindow.prototype.close = function()
{
	if (!this.isOpen)
		return;
	this.isOpen = false;
	gRIPUI.windows.splice(gRIPUI.windows.indexOf(this), 1);
	gRIPUI.lateDraws = [];
	if (!gRIPUI.active || gRIPUI.needPaint)
		return;
	ripUIUncover(this.x, this.y, this.x + this.w + 1, this.y + this.h + 1);
};

// Moves the keyboard focus to another button
//
// Parameters:
//  pIndex: The index of the button
RIPUIWindow.prototype.setFocus = function(pIndex)
{
	if (pIndex === this.focus)
		return;
	if (this.focus >= 0)
		ripUIDrawButtonEdge(gRIPUI.pen, this.buttons[this.focus], false);
	this.focus = pIndex;
	if (pIndex >= 0)
		ripUIDrawButtonEdge(gRIPUI.pen, this.buttons[pIndex], true);
	gRIPUI.pen.flush();
};

// Waits for a key or a mouse click, and takes care of the buttons.
//
// Parameters:
//  pKeysForButtons: Boolean - Whether the arrow keys, Tab, Enter, and the keys of the buttons
//                   work.  False is for when something else in the window uses the keys.
//
// Return value: An event from ripUIGetEvent(), or an object with the type "button" and the id of the button.  The
//               id is "close" for the close box, the ESC key, or if there's no more input.
RIPUIWindow.prototype.getEvent = function(pKeysForButtons)
{
	while (true)
	{
		var event = ripUIGetEvent();
		if (event.type === "key")
		{
			if (event.key === KEY_ESC || event.key === null || event.key === "")
				return { type: "button", id: "close", key: event.key };
			if (!pKeysForButtons || this.buttons.length === 0)
				return event;
			var numButtons = this.buttons.length;
			if (event.key === KEY_RIGHT || event.key === KEY_DOWN || event.key === "\t")
				this.setFocus((this.focus + 1) % numButtons);
			else if (event.key === KEY_LEFT || event.key === KEY_UP)
				this.setFocus((this.focus + numButtons - 1) % numButtons);
			else if ((event.key === KEY_ENTER || event.key === " ") && this.focus >= 0)
				return { type: "button", id: this.buttons[this.focus].id };
			else
			{
				for (var i = 0; i < numButtons; ++i)
				{
					if (this.buttons[i].key === event.key.toUpperCase())
						return { type: "button", id: this.buttons[i].id };
				}
				return event;
			}
			continue;
		}
		if (event.type === "click")
		{
			for (var i = 0; i < this.buttons.length; ++i)
			{
				if (ripUIContains(this.buttons[i], event.x, event.y))
					return { type: "button", id: this.buttons[i].id };
			}
			if (this.title.length > 0 && event.y >= this.y && event.y < this.bodyY && event.x >= this.x && event.x < this.x + 22)
				return { type: "button", id: "close", key: "" };
		}
		return event;
	}
};

///////////////////////////////////////////////////////////////////////////////////
// RIPUIList: A scrolling list of items in a window

// Constructor for a list.  The caller can set the following functions:
//  count(): Returns the number of items
//  item(pIndex): Returns an object for an item, with the following properties:
//    text: The text (or a & c from ripUIRow(), for text with colors)
//    dim: Optional boolean - Whether it can't be chosen now
//    checked: Optional boolean - If this isn't undefined, there is a check box
//
// Parameters:
//  pWindow: The RIPUIWindow
//  pX, pY: The upper-left corner
//  pCols: The width of the text in characters
//  pRows: The number of rows
//  pRowHeight: The height of a row in pixels
//  pCheckBoxes: Boolean - Whether the items have check boxes
function RIPUIList(pWindow, pX, pY, pCols, pRows, pRowHeight, pCheckBoxes)
{
	this.x = pX;
	this.y = pY;
	this.textX = pX + 4 + (pCheckBoxes ? 16 : 0);
	this.w = this.textX - pX + pCols * 8 + 3;
	this.h = pRows * pRowHeight + 4;
	this.grid = new RIPUIGrid(this.textX, pY + 2, pCols, pRows, pRowHeight, RIPUI_WHITE);
	this.checkBoxes = pCheckBoxes;
	this.radio = false; // Whether to draw the check boxes as radio buttons
	this.shownChecks = [];
	this.sel = 0;  // The index of the selected item, or -1 to not show a selection
	this.top = 0;  // The index of the item at the top
	this.win = pWindow;
	this.scrollbar = ripUICreateScrollbar(pX + this.w, pY, this.h);
	this.typedNum = "";
	pWindow.scrollbar = this.scrollbar;
}

// Returns the width of a list, including the scrollbar
//
// Parameters:
//  pCols: The width of the text in characters
//  pCheckBoxes: Boolean - Whether the items have check boxes
function ripUIListWidth(pCols, pCheckBoxes)
{
	return 7 + (pCheckBoxes ? 16 : 0) + pCols * 8 + RIPUI_SCROLLBAR_W;
}

// Makes sure that the selected item exists & is visible
RIPUIList.prototype.adjust = function()
{
	var count = this.count();
	if (this.sel >= 0)
	{
		this.sel = Math.max(0, Math.min(this.sel, count - 1));
		if (this.sel < this.top)
			this.top = this.sel;
		else if (this.sel >= this.top + this.grid.rows)
			this.top = this.sel - this.grid.rows + 1;
	}
	this.top = Math.max(0, Math.min(this.top, count - this.grid.rows));
};

// Draws the whole list
//
// Parameters:
//  pPen: A RIPUIPen
RIPUIList.prototype.paint = function(pPen)
{
	ripUIDrawField(pPen, RIPUI_WHITE, this.x, this.y, this.x + this.w - 1, this.y + this.h - 1);
	this.grid.reset();
	this.shownChecks = [];
	this.adjust();
	this.drawRows(pPen);
	ripUIDrawScrollbar(pPen, this.scrollbar, this.count(), this.grid.rows, this.top, true);
};

// Draws the rows that are different from what is on the screen
//
// Parameters:
//  pPen: A RIPUIPen
RIPUIList.prototype.drawRows = function(pPen)
{
	var count = this.count();
	for (var row = 0; row < this.grid.rows; ++row)
	{
		var index = this.top + row;
		var item = (index < count ? this.item(index) : null);
		var check = "";
		if (item === null)
			this.grid.setRow(pPen, row, this.grid.blankChars, this.grid.blankAttrs);
		else
		{
			var attr = (index === this.sel ? RIPUI_ATTR_SEL : (item.dim ? RIPUI_ATTR_DIM : RIPUI_ATTR_PAGE));
			if (typeof(item.a) === "string" && index !== this.sel)
				this.grid.setRow(pPen, row, item.c, item.a);
			else
				this.grid.setRowText(pPen, row, typeof(item.a) === "string" ? item.c : item.text, attr);
			if (typeof(item.checked) === "boolean")
				check = (item.checked ? "X" : "O");
		}
		if (this.checkBoxes && check !== (this.shownChecks[row] || ""))
		{
			var boxY = this.grid.y + row * this.grid.rowH + Math.floor((this.grid.rowH - 10) / 2);
			if (check.length > 0 && this.radio)
				ripUIDrawRadioButton(pPen, this.x + 4, boxY, check === "X");
			else if (check.length > 0)
				ripUIDrawCheckBox(pPen, this.x + 4, boxY, check === "X");
			else
				pPen.bar(RIPUI_WHITE, this.x + 4, boxY, this.x + 14, boxY + 9);
			this.shownChecks[row] = check;
		}
	}
};

// Shows the current state of the list
RIPUIList.prototype.update = function()
{
	this.adjust();
	var pen = gRIPUI.pen;
	this.drawRows(pen);
	if (ripUIDrawScrollbar(pen, this.scrollbar, this.count(), this.grid.rows, this.top, false))
		pen.raw(ripUIMouseFields(this.scrollbar));
	pen.flush();
};

// Selects an item and shows it
//
// Parameters:
//  pIndex: The index of the item
RIPUIList.prototype.select = function(pIndex)
{
	this.sel = pIndex;
	this.adjust();
	ripUIDrawControl(this);
};

// Handles an event if it's for the list
//
// Parameters:
//  pEvent: The event from RIPUIWindow.getEvent()
//  pUseDigits: Optional boolean - Whether typing the number of an item selects it
//
// Return value: "enter" if Enter was pressed, "again" if the selected item was clicked, "click" if another
//               item was clicked, "moved" if the event was for the list otherwise, or "" if it wasn't
RIPUIList.prototype.handle = function(pEvent, pUseDigits)
{
	var count = this.count();
	if (pEvent.type === "click" || pEvent.type === "thumb")
	{
		var newTop = ripUIScrollbarClick(this.scrollbar, pEvent);
		if (newTop >= 0)
		{
			this.top = newTop;
			if (this.sel >= 0)
				this.sel = Math.max(newTop, Math.min(this.sel, newTop + this.grid.rows - 1));
			this.update();
			return "moved";
		}
		var row = Math.floor((pEvent.y - this.grid.y) / this.grid.rowH);
		if (pEvent.x < this.x || pEvent.x >= this.x + this.w || row < 0 || row >= this.grid.rows || this.top + row >= count || this.sel < 0)
			return "";
		if (this.top + row === this.sel)
			return "again";
		this.select(this.top + row);
		return "click";
	}
	if (pEvent.type !== "key")
		return "";
	var key = pEvent.key;
	if (pUseDigits && /^[0-9]$/.test(key))
	{
		// If the number is too high, then start a new number
		var num = parseInt(this.typedNum + key, 10);
		if (num > count)
			num = parseInt(key, 10);
		this.typedNum = String(num);
		if (num > 0 && num <= count)
			this.select(num - 1);
		// If there can't be another digit, then that's the whole number
		if (num * 10 > count)
			this.typedNum = "";
		return "moved";
	}
	this.typedNum = "";
	var hasSel = (this.sel >= 0);
	var page = this.grid.rows - (hasSel ? 0 : 1);
	var pos = (hasSel ? this.sel : this.top);
	switch (key)
	{
		case KEY_UP:
			--pos;
			break;
		case KEY_DOWN:
			++pos;
			break;
		case KEY_PAGEUP:
			pos -= page;
			break;
		case KEY_PAGEDN:
			pos += page;
			break;
		case KEY_HOME:
			pos = 0;
			break;
		case KEY_END:
			pos = count - 1;
			break;
		case KEY_ENTER:
			return (hasSel && count > 0 ? "enter" : "");
		default:
			return "";
	}
	pos = Math.max(0, Math.min(pos, count - 1));
	if (hasSel)
		this.select(pos);
	else
	{
		this.top = pos;
		this.update();
	}
	return "moved";
};

///////////////////////////////////////////////////////////////////////////////////
// RIPUITextField: A text input field

// Constructor for a text input field.  If it has more than 1 row, then the text is
// word-wrapped.
//
// Parameters:
//  pX, pY: The upper-left corner
//  pCols: The width in characters
//  pRows: The number of rows
//  pMaxLen: The maximum length of the text
//  pValue: The initial text
function RIPUITextField(pX, pY, pCols, pRows, pMaxLen, pValue)
{
	this.x = pX;
	this.y = pY;
	this.w = pCols * 8 + 13;
	this.h = pRows * RIPUI_ROW_H + 6;
	this.grid = new RIPUIGrid(pX + 4, pY + 3, pCols + 1, pRows, RIPUI_ROW_H, RIPUI_WHITE);
	this.grid.maxX = pX + this.w - 2;
	this.cols = pCols;
	this.maxLen = pMaxLen;
	this.value = pValue;
	this.pos = pValue.length; // The cursor position
	this.first = 0;           // The index of the first visible character, or the first visible line
	this.lineStarts = [0];
	this.focused = true;      // Whether to show the cursor
	this.allowNewLines = false; // Whether Enter starts a new line, when there are multiple rows
	this.keys = null;         // A regular expression for the characters that are allowed, or null for all
	this.isNew = (pValue.length > 0); // Whether typing replaces the text, since it hasn't been edited
}

// Draws the whole field
//
// Parameters:
//  pPen: A RIPUIPen
RIPUITextField.prototype.paint = function(pPen)
{
	ripUIDrawField(pPen, RIPUI_WHITE, this.x, this.y, this.x + this.w - 1, this.y + this.h - 1);
	this.grid.reset();
	this.draw(pPen);
};

// Figures out where the lines start, when there are multiple rows
RIPUITextField.prototype.wrap = function()
{
	this.lineStarts = [0];
	var start = 0;
	while (true)
	{
		var newLineIdx = this.value.indexOf("\n", start);
		if ((newLineIdx < 0 ? this.value.length : newLineIdx) - start > this.cols)
		{
			var spaceIdx = this.value.lastIndexOf(" ", start + this.cols);
			start = (spaceIdx > start ? spaceIdx + 1 : start + this.cols);
		}
		else if (newLineIdx >= 0)
			start = newLineIdx + 1;
		else
			break;
		this.lineStarts.push(start);
	}
};

// Returns an array with the lines of text, when there are multiple rows.  Blank lines at the
// end are left out.
RIPUITextField.prototype.getLines = function()
{
	this.wrap();
	var lines = [];
	for (var i = 0; i < this.lineStarts.length; ++i)
		lines.push(this.value.substring(this.lineStarts[i], i + 1 < this.lineStarts.length ? this.lineStarts[i+1] : this.value.length).replace(/\s+$/, ""));
	while (lines.length > 0 && lines[lines.length-1].length === 0)
		lines.pop();
	return lines;
};

// Returns the index of the line that the cursor is on, when there are multiple rows
RIPUITextField.prototype.cursorLine = function()
{
	var line = this.lineStarts.length - 1;
	while (line > 0 && this.pos < this.lineStarts[line])
		--line;
	return line;
};

// Draws what is different from what is on the screen
//
// Parameters:
//  pPen: A RIPUIPen
RIPUITextField.prototype.draw = function(pPen)
{
	var attr = (this.isNew ? RIPUI_ATTR_SEL : RIPUI_ATTR_PAGE);
	if (this.grid.rows === 1)
	{
		if (this.pos < this.first)
			this.first = Math.max(0, this.pos - 8);
		else if (this.pos - this.first > this.cols)
			this.first = this.pos - this.cols + 8;
		var text = this.value.substr(this.first, this.cols);
		var attrs = strRepeat(String.fromCharCode(attr), text.length) + strRepeat(String.fromCharCode(RIPUI_ATTR_PAGE), this.grid.cols - text.length);
		this.grid.setRow(pPen, 0, ripUIPad(text, this.grid.cols), attrs);
		this.grid.setCursor(pPen, this.focused ? 0 : -1, this.pos - this.first, false);
		return;
	}
	this.wrap();
	var line = this.cursorLine();
	if (line < this.first)
		this.first = line;
	else if (line >= this.first + this.grid.rows)
		this.first = line - this.grid.rows + 1;
	this.first = Math.max(0, Math.min(this.first, this.lineStarts.length - this.grid.rows));
	for (var row = 0; row < this.grid.rows; ++row)
	{
		var index = this.first + row;
		var rowText = "";
		if (index < this.lineStarts.length)
			rowText = this.value.substring(this.lineStarts[index], index + 1 < this.lineStarts.length ? this.lineStarts[index+1] : this.value.length);
		this.grid.setRowText(pPen, row, rowText, RIPUI_ATTR_PAGE);
	}
	this.grid.setCursor(pPen, this.focused ? line - this.first : -1, Math.min(this.cols, this.pos - this.lineStarts[line]), false);
};

// Handles an event if it's for the field
//
// Parameters:
//  pEvent: The event from RIPUIWindow.getEvent()
//
// Return value: Boolean - Whether it was for the field
RIPUITextField.prototype.handle = function(pEvent)
{
	var oldValue = this.value;
	if (pEvent.type === "click")
	{
		if (!ripUIContains(this, pEvent.x, pEvent.y))
			return false;
		var cell = this.grid.cellAt(pEvent.x, pEvent.y);
		if (cell !== null)
		{
			if (this.grid.rows === 1)
				this.pos = this.first + cell.col;
			else
			{
				var line = Math.min(this.first + cell.row, this.lineStarts.length - 1);
				this.pos = this.lineStarts[line] + cell.col;
				if (line + 1 < this.lineStarts.length)
					this.pos = Math.min(this.pos, this.lineStarts[line+1] - 1);
			}
			this.pos = Math.min(this.pos, this.value.length);
		}
	}
	else if (pEvent.type === "key")
	{
		var key = pEvent.key;
		var line = (this.grid.rows > 1 ? this.cursorLine() : 0);
		var col = this.pos - this.lineStarts[line];
		switch (key)
		{
			case KEY_LEFT:
				this.pos = Math.max(0, this.pos - 1);
				break;
			case KEY_RIGHT:
				this.pos = Math.min(this.value.length, this.pos + 1);
				break;
			case KEY_UP:
			case KEY_DOWN:
				if (this.grid.rows === 1)
					return false;
				line += (key === KEY_UP ? -1 : 1);
				// At the top or bottom, the caller can go to another field
				if (line < 0 || line >= this.lineStarts.length)
					return false;
				else
				{
					var lineEnd = (line + 1 < this.lineStarts.length ? this.lineStarts[line+1] - 1 : this.value.length);
					this.pos = Math.min(this.lineStarts[line] + col, lineEnd);
				}
				break;
			case KEY_HOME:
				this.pos = (this.grid.rows > 1 ? this.lineStarts[line] : 0);
				break;
			case KEY_END:
				this.pos = this.value.length;
				if (this.grid.rows > 1 && line + 1 < this.lineStarts.length)
					this.pos = this.lineStarts[line+1] - 1;
				break;
			case RIPUI_BACKSPACE:
			case KEY_DEL:
				if (this.isNew)
				{
					this.value = "";
					this.pos = 0;
				}
				// Some terminals send a delete for the backspace key
				else if (key === RIPUI_BACKSPACE || this.pos === this.value.length)
				{
					if (this.pos > 0)
					{
						this.value = this.value.substr(0, this.pos - 1) + this.value.substr(this.pos);
						--this.pos;
					}
				}
				else
					this.value = this.value.substr(0, this.pos) + this.value.substr(this.pos + 1);
				break;
			case CTRL_Y:
			case CTRL_X:
				// Erase the text
				this.value = "";
				this.pos = 0;
				break;
			default:
				if (key === KEY_ENTER && this.allowNewLines)
					key = "\n";
				else if (key.length !== 1 || !isPrintableChar(key))
					return false;
				if (this.keys !== null && !this.keys.test(key))
				{
					console.beep();
					return true;
				}
				if (this.isNew)
				{
					this.value = "";
					this.pos = 0;
				}
				if (this.value.length >= this.maxLen)
				{
					console.beep();
					break;
				}
				this.value = this.value.substr(0, this.pos) + key + this.value.substr(this.pos);
				++this.pos;
				break;
		}
	}
	else
		return false;
	this.isNew = false;
	if (this.grid.rows > 1 && this.value !== oldValue)
		this.wrap();
	ripUIDrawControl(this);
	return true;
};

// Draws the changes of the field, and sends them to the user's terminal
RIPUITextField.prototype.update = function()
{
	this.draw(gRIPUI.pen);
	gRIPUI.pen.flush();
};

///////////////////////////////////////////////////////////////////////////////////
// The screen & the main window

// Starts using the RIP interface.  This is called once, by slyvote.js.
function startRIPInterface()
{
	gRIPUI.pen = new RIPUIPen();
	gRIPUI.oldCtrlKeyPassthru = console.ctrlkey_passthru;
	// Have these keys do nothing, rather than displaying text on top of the graphics
	console.ctrlkey_passthru = "+ACGKLOPQRTUVWXYZ_";
	js.on_exit("stopRIPInterface()");

	// When the user hasn't done anything for a while, Synchronet displays the AreYouThere text &
	// waits for a key.  Display a message in a window instead.
	Object.defineProperty(js.global, "SlyVote_areYouThereProp", {
		configurable: true,
		get: function() {
			bbs.replace_text(AreYouThere, "");
			if (!gRIPUI.active)
				return "";
			console.beep();
			var notice = ripUIOpenNotice(ripUIMsgText(user.alias) + ", are you really there?", "warning");
			mswait(ERROR_PAUSE_WAIT_MS);
			notice.close();
			bbs.replace_text(AreYouThere, "@JS:SlyVote_areYouThereProp@");
			// The Enter key is so that Synchronet won't be waiting for a key.  After that, Synchronet
			// clears the line with the text cursor, so the screen needs to be displayed again.
			console.ungetstr(KEY_ENTER + RIPUI_CLICK_PREFIX + "R");
			return "";
		}
	});
	bbs.replace_text(AreYouThere, "@JS:SlyVote_areYouThereProp@");
}

// Stops using the RIP interface
function stopRIPInterface()
{
	leaveRIPScreen();
	console.ctrlkey_passthru = gRIPUI.oldCtrlKeyPassthru;
	bbs.revert_text(AreYouThere);
	delete js.global.SlyVote_areYouThereProp;
}

// Goes back to the normal text screen.  This does nothing if the text screen is
// displayed already.
function leaveRIPScreen()
{
	if (!gRIPUI.active)
		return;
	gRIPUI.active = false;
	gRIPUI.needPaint = true;
	var pen = gRIPUI.pen;
	pen.raw(RIPKillMouseFields() + RIPEraseGraphicsWindow() + RIPOnePaletteNumeric(RIPUI_BLUE, RIPUI_PALETTE.origBlue)
	        + RIPOnePaletteNumeric(RIPUI_SKY, RIPUI_PALETTE.origSky) + RIPOnePaletteNumeric(RIPUI_AMBER, RIPUI_PALETTE.origAmber));
	pen.flush();
	bbs.sys_status = (gRIPUI.oldSysStatus & SS_MOFF ? bbs.sys_status | SS_MOFF : bbs.sys_status & ~SS_MOFF);
	console.clear(LIGHTGRAY, false);
	// So that there won't be a pause prompt
	console.line_counter = 0;
}

// Returns the text for the time at the upper-right of the screen
function ripUITrayText()
{
	var timeStr = strftime("%I:%M%p", time()).replace("AM", "a").replace("PM", "p");
	return format("%5dm left  %s", Math.floor(bbs.time_left / 60), timeStr);
}

// Draws the time at the upper-right of the screen
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawTrayText(pPen)
{
	gRIPUI.shownTray = ripUITrayText();
	pPen.bar(RIPUI_GRAY, 483, 3, 635, 12);
	pPen.text(RIPUI_BLACK, 486, 4, gRIPUI.shownTray);
}

// Returns information about the polls in the current sub-board, for the main window
//
// Return value: An object with numbers: open, total, voted (by the user), and remaining (for the user)
function ripUIPollCounts()
{
	return {
		open: gSubBoardPollCountObj.numPolls - gSubBoardPollCountObj.numClosedPolls,
		total: gSubBoardPollCountObj.numPolls,
		voted: gSubBoardPollCountObj.numPollsUserVotedOn,
		remaining: gSubBoardPollCountObj.numPollsRemainingForUser
	};
}

// Creates the buttons of the main window
//
// Return value: An array of objects with the properties x, y, w, h, id, label, icon, num (the number key for
//               it), and key (the letter for it, or blank)
function ripUIBuildMainButtons()
{
	var buttons = [
		{ id: "vote", label: "Vote On A Poll", icon: "ballot", key: "V" },
		{ id: "answerAll", label: "Answer All Polls", icon: "answerAll", key: "A" },
		{ id: "create", label: "Create A Poll", icon: "create", key: "C" },
		{ id: "results", label: "View Results", icon: "results", key: "R" },
		{ id: "stats", label: "View Stats", icon: "stats", key: "S" }
	];
	if (gSlyVoteCfg.numSubBoards > 1)
		buttons.push({ id: "changeSub", label: "Change Sub-Board", icon: "folder", key: "" });
	buttons.push({ id: "quit", label: "Quit To BBS", icon: "quit", key: "Q" });
	var HEIGHT = 27;
	var spacing = Math.floor((214 - HEIGHT) / (buttons.length - 1));
	for (var i = 0; i < buttons.length; ++i)
	{
		buttons[i].x = RIPUI_MAIN.x0 + 12;
		buttons[i].y = 99 + i * spacing;
		buttons[i].w = 222;
		buttons[i].h = HEIGHT;
		buttons[i].num = String(i + 1);
	}
	return buttons;
}

// Draws a button of the main window
//
// Parameters:
//  pPen: A RIPUIPen
//  pButton: The button, from ripUIBuildMainButtons()
//  pFocused: Boolean - Whether it has the keyboard focus
function ripUIDrawMainButton(pPen, pButton, pFocused)
{
	var x1 = pButton.x + pButton.w - 1;
	var y1 = pButton.y + pButton.h - 1;
	pPen.bar(RIPUI_WHITE, pButton.x + 1, pButton.y + 1, x1 - 1, y1 - 1);
	pPen.blend(RIPUI_GRAY, 2, pButton.x + 2, y1 - 4, x1 - 2, y1 - 3);
	pPen.bar(RIPUI_GRAY, pButton.x + 2, y1 - 2, x1 - 2, y1 - 1);
	ripUIDrawButtonEdge(pPen, pButton, pFocused);
	ripUIIcon(pPen, pButton.icon, pButton.x + 9, pButton.y + 3, 20);
	var textX = pButton.x + 40;
	var textY = pButton.y + Math.floor((pButton.h - 8) / 2) - 1;
	pPen.text(RIPUI_BLACK, textX, textY, pButton.label);
	pPen.text(RIPUI_DKGRAY, x1 - 16, textY, pButton.num);
	// Underline the letter for it
	if (pButton.key.length > 0)
	{
		var keyX = textX + pButton.label.indexOf(pButton.key) * 8;
		pPen.line(RIPUI_BLACK, keyX, textY + 9, keyX + 6, textY + 9);
	}
}

// The parts of the screen, other than the buttons of the main window.  Each has its area and
// a function to draw all of it.
var RIPUI_MAIN_PARTS = [
	// The Deskbar, with the time
	{ x0: 480, y0: 0, x1: 639, y1: 16, always: true, paint: function(pPen) {
		pPen.bar(RIPUI_GRAY, 480, 0, 639, 15);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, 480, 0, 639, 15);
		ripUIDrawField(pPen, -1, 482, 2, 636, 13);
		ripUIDrawTrayText(pPen);
	}},
	// The edge of the main window, and its shadow
	{ x0: RIPUI_MAIN.x0, y0: RIPUI_MAIN.y0, x1: RIPUI_MAIN.x1 + 3, y1: RIPUI_MAIN.y1 + 3, edge: true, paint: function(pPen) {
		var m = RIPUI_MAIN;
		pPen.bar(RIPUI_BLACK, m.x1 + 1, m.bodyY + 3, m.x1 + 2, m.y1 + 2);
		pPen.bar(RIPUI_BLACK, m.x0 + 3, m.y1 + 1, m.x1 + 2, m.y1 + 2);
		ripUIDrawTab(pPen, m.x0, m.y0, m.bodyY, m.title, ripUITabRight(m.x0, m.title));
		pPen.frame(RIPUI_DKGRAY, m.x0, m.bodyY, m.x1, m.y1);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, m.x0 + 1, m.bodyY + 1, m.x1 - 1, m.y1 - 1);
	}},
	// The banner
	{ x0: RIPUI_MAIN.x0 + 2, y0: 36, x1: RIPUI_MAIN.x1 - 2, y1: 89, paint: function(pPen) {
		pPen.gradient(RIPUI_BLUE, RIPUI_SKY, RIPUI_MAIN.x0 + 2, 36, RIPUI_MAIN.x1 - 2, 88);
		pPen.line(RIPUI_DKGRAY, RIPUI_MAIN.x0 + 2, 89, RIPUI_MAIN.x1 - 2, 89);
		ripUIIcon(pPen, "ballot", RIPUI_MAIN.x0 + 20, 40, 45);
		pPen.bigText(RIPUI_BLACK, RIPUI_MAIN.x0 + 82, 46, "SlyVote");
		pPen.bigText(RIPUI_WHITE, RIPUI_MAIN.x0 + 80, 44, "SlyVote");
		pPen.text(RIPUI_BLACK, RIPUI_MAIN.x0 + 82, 70, "The voting booth");
		var verText = "Version " + SLYVOTE_VERSION;
		pPen.text(RIPUI_WHITE, RIPUI_MAIN.x1 - 14 - verText.length * 8, 44, verText);
	}},
	// Information about the sub-board
	{ x0: 270, y0: 96, x1: 609, y1: 145, paint: function(pPen) {
		var sub = msg_area.sub[gSubBoardCode];
		ripUIDrawGroup(pPen, 270, 99, 607, 143, "Current sub-board");
		pPen.text(RIPUI_DKGRAY, 282, 111, "Group:");
		pPen.text(RIPUI_BLACK, 338, 111, ripUIShorten(ripUIMsgText(sub.grp_name), 32));
		pPen.text(RIPUI_DKGRAY, 282, 126, " Area:");
		pPen.text(RIPUI_BLACK, 338, 126, ripUIShorten(ripUIMsgText(sub.name), 32));
	}},
	// The number of polls
	{ x0: 270, y0: 150, x1: 609, y1: 250, paint: function(pPen) {
		ripUIDrawGroup(pPen, 270, 153, 607, 248, "Polls");
		ripUIDrawCounts(pPen);
	}},
	// Who SlyVote is registered to
	{ x0: 270, y0: 255, x1: 609, y1: 314, paint: function(pPen) {
		ripUIDrawGroup(pPen, 270, 258, 607, 312, "Registered to");
		ripUIIcon(pPen, "person", 284, 270, 32);
		pPen.text(RIPUI_BLACK, 330, 274, ripUIShorten(ripUIMsgText(system.operator), 33));
		pPen.text(RIPUI_BLUE, 330, 290, ripUIShorten(ripUIMsgText(system.name), 33));
	}},
	// The status bar
	{ x0: RIPUI_MAIN.x0 + 4, y0: 321, x1: RIPUI_MAIN.x1 - 4, y1: 337, paint: function(pPen) {
		ripUIDrawField(pPen, RIPUI_GRAY, RIPUI_MAIN.x0 + 4, 321, RIPUI_MAIN.x1 - 4, 337);
		gRIPUI.status.reset();
		ripUIDrawStatus(pPen);
	}}
];

// Draws the information about the number of polls
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawCounts(pPen)
{
	var counts = ripUIPollCounts();
	gRIPUI.shownCounts = JSON.stringify(counts);
	pPen.bar(RIPUI_GRAY, 276, 161, 602, 245);
	var items = [["Open:", counts.open], ["Total:", counts.total], ["Voted on:", counts.voted], ["Remaining:", counts.remaining]];
	for (var i = 0; i < items.length; ++i)
	{
		var x = (i % 2 === 0 ? 282 : 442);
		var y = 167 + Math.floor(i / 2) * 20;
		ripUIDrawField(pPen, RIPUI_WHITE, x + 84, y, x + 148, y + 14);
		pPen.text(RIPUI_BLACK, x + 80 - items[i][0].length * 8, y + 4, items[i][0]);
		var numText = String(items[i][1]);
		pPen.text(i === 3 && counts.remaining > 0 ? RIPUI_BLUE : RIPUI_BLACK, x + 143 - numText.length * 8, y + 4, numText);
	}
	// How many of the polls the user has answered
	var numAnswerable = counts.voted + counts.remaining;
	var text = "There are no open polls here.";
	if (numAnswerable > 0)
		text = (counts.remaining === 0 ? "You have voted on all of the polls!" : "Polls that you have answered:");
	pPen.text(RIPUI_BLACK, 282, 212, text);
	ripUIDrawField(pPen, RIPUI_WHITE, 282, 225, 548, 239);
	var percent = (numAnswerable > 0 ? Math.floor(counts.voted * 100 / numAnswerable) : 0);
	var barX = 283 + Math.round(264 * percent / 100);
	if (barX > 285)
		pPen.gradient(RIPUI_SKY, RIPUI_BLUE, 284, 227, barX - 1, 237);
	pPen.text(RIPUI_BLACK, 594 - String(percent).length * 8 - 8, 229, percent + "%");
}

// Draws the text in the status bar
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawStatus(pPen)
{
	if (gRIPUI.statusMsg.length > 0)
		gRIPUI.status.setRowText(pPen, 0, " " + gRIPUI.statusMsg, RIPUI_ATTR_SEL);
	else
		gRIPUI.status.setRowText(pPen, 0, " Click, press a number or letter, or use the arrow keys & Enter", RIPUI_ATTR_PANEL);
}

// Displays a message in the status bar of the main window
//
// Parameters:
//  pText: The message, or a blank string for the normal text
function ripUIShowStatus(pText)
{
	ripUIEnsurePainted();
	gRIPUI.statusMsg = pText;
	ripUIDrawStatus(gRIPUI.pen);
	gRIPUI.pen.flush();
}

// Shows the main window.  This is called when the sub-board is known and its polls have been counted.
function ripUIShowMainWindow()
{
	gRIPUI.showMain = true;
	gRIPUI.buttons = ripUIBuildMainButtons();
	gRIPUI.status = new RIPUIGrid(RIPUI_MAIN.x0 + 7, 323, 73, 1, 13, RIPUI_GRAY);
	gRIPUI.needPaint = true;
	ripUIEnsurePainted();
}

// Draws the parts of the main window that show the current sub-board & poll counts, if they changed
//
// Parameters:
//  pSubBoardChanged: Boolean - Whether the sub-board changed
function ripUIUpdateMainWindow(pSubBoardChanged)
{
	ripUIEnsurePainted();
	if (pSubBoardChanged)
	{
		gRIPUI.pen.bar(RIPUI_GRAY, 274, 108, 604, 140);
		RIPUI_MAIN_PARTS[3].paint(gRIPUI.pen);
	}
	if (gRIPUI.shownCounts !== JSON.stringify(ripUIPollCounts()))
		ripUIDrawCounts(gRIPUI.pen);
	gRIPUI.pen.flush();
}

// Draws the whole screen, including any open windows.  The commands aren't sent yet.
function ripUIPaintAll()
{
	var pen = gRIPUI.pen;
	pen.forget();
	if (!gRIPUI.active)
	{
		gRIPUI.active = true;
		gRIPUI.oldSysStatus = bbs.sys_status;
		bbs.sys_status |= SS_MOFF; // Messages from other nodes would be on top of the graphics
		// SyncTERM can hold back clearing the text screen and then draw it over graphics that
		// arrive right after it.  Reading a pixel makes it finish that first.
		pen.raw(RIPGetImageNumeric(0, 0, 0, 0, 0) + RIPWriteMode(0));
	}
	gRIPUI.needPaint = false;
	gRIPUI.lateDraws = [];
	pen.raw(RIPOnePaletteNumeric(RIPUI_BLUE, RIPUI_PALETTE.blue) + RIPOnePaletteNumeric(RIPUI_SKY, RIPUI_PALETTE.sky)
	        + RIPOnePaletteNumeric(RIPUI_AMBER, RIPUI_PALETTE.amber));
	ripUIUncoverMain(pen, 0, 0, 639, 349);
	for (var i = 0; i < gRIPUI.windows.length; ++i)
		gRIPUI.windows[i].paint(pen);
	pen.raw(ripUIMouseFields(gRIPUI.windows.length > 0 ? gRIPUI.windows[gRIPUI.windows.length-1].scrollbar : null));
}

// Draws the whole screen now, because something else was displayed on top of it
function ripUIRepaintAll()
{
	ripUIPaintAll();
	gRIPUI.pen.flush();
}

// Makes sure that the RIP screen is displayed
function ripUIEnsurePainted()
{
	if (gRIPUI.needPaint || !gRIPUI.active)
		ripUIRepaintAll();
}

// Draws the parts of the desktop & main window that are in an area, which a window was covering.
// The commands aren't sent yet.
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The corners of the area
function ripUIUncoverMain(pPen, pX0, pY0, pX1, pY1)
{
	var inArea = function(pLeft, pTop, pRight, pBottom) {
		return (pLeft <= pX1 && pRight >= pX0 && pTop <= pY1 && pBottom >= pY0);
	};
	var m = RIPUI_MAIN;
	// Whether the area is completely inside of the main window
	var isInside = (gRIPUI.showMain && pX0 > m.x0 + 1 && pX1 < m.x1 - 1 && pY0 > m.bodyY + 1 && pY1 < m.y1 - 1);
	if (!isInside)
		pPen.bar(RIPUI_BLUE, pX0, pY0, pX1, pY1);
	if (gRIPUI.showMain)
		pPen.bar(RIPUI_GRAY, Math.max(pX0, m.x0), Math.max(pY0, m.bodyY), Math.min(pX1, m.x1), Math.min(pY1, m.y1));
	for (var i = 0; i < RIPUI_MAIN_PARTS.length; ++i)
	{
		var part = RIPUI_MAIN_PARTS[i];
		if ((gRIPUI.showMain || part.always) && inArea(part.x0, part.y0, part.x1, part.y1) && !(part.edge && isInside))
			part.paint(pPen);
	}
	for (var i = 0; i < gRIPUI.buttons.length; ++i)
	{
		var button = gRIPUI.buttons[i];
		if (inArea(button.x, button.y, button.x + button.w - 1, button.y + button.h - 1))
			ripUIDrawMainButton(pPen, button, i === gRIPUI.focus);
	}
}

// Draws what was behind a window that was closed
//
// Parameters:
//  pX0, pY0, pX1, pY1: The corners of the area
function ripUIUncover(pX0, pY0, pX1, pY1)
{
	var pen = gRIPUI.pen;
	var windows = gRIPUI.windows;
	// See if another window covers all of it.  If so, then the main window isn't visible there.
	var first = -1;
	for (var i = windows.length - 1; i >= 0 && first < 0; --i)
	{
		if (pX0 >= windows[i].x && pX1 < windows[i].x + windows[i].w && pY0 >= windows[i].bodyY && pY1 < windows[i].y + windows[i].h)
			first = i;
	}
	if (first < 0)
	{
		ripUIUncoverMain(pen, pX0, pY0, pX1, pY1);
		first = 0;
	}
	for (var i = first; i < windows.length; ++i)
	{
		if (pX0 <= windows[i].x + windows[i].w + 1 && pX1 >= windows[i].x && pY0 <= windows[i].y + windows[i].h + 1 && pY1 >= windows[i].y)
			windows[i].paint(pen);
	}
	pen.raw(ripUIMouseFields(windows.length > 0 ? windows[windows.length-1].scrollbar : null));
	pen.flush();
}

///////////////////////////////////////////////////////////////////////////////////
// General windows

// Shows a message with buttons, and waits for the user to choose one
//
// Parameters:
//  pTitle: The title of the window
//  pText: The message, which can have \n in it
//  pIcon: The name of an icon
//  pButtons: The buttons (see RIPUIWindow.addButtons())
//  pFocus: The index of the button that has the keyboard focus
//
// Return value: The ID of the button, or "close" if the window was closed without choosing one
function ripUIAlert(pTitle, pText, pIcon, pButtons, pFocus)
{
	var win = ripUICreateMessageWindow(pTitle, pText, pIcon, 32);
	win.addButtons(pButtons, pFocus);
	win.open();
	var event = null;
	do
	{
		event = win.getEvent(true);
	}
	while (event.type !== "button" && event.key !== KEY_ABORT);
	win.close();
	return (event.type === "button" ? event.id : "close");
}

// Helper for ripUIAlert() and ripUIOpenNotice(): Creates a window with a message
//
// Parameters:
//  pTitle: The title of the window, or a blank string for none
//  pText: The message
//  pIcon: The name of an icon
//  pExtraHeight: The height of what is below the message
//
// Return value: A RIPUIWindow
function ripUICreateMessageWindow(pTitle, pText, pIcon, pExtraHeight)
{
	var lines = ripUIWrap(pText, 60);
	var longest = 0;
	for (var i = 0; i < lines.length; ++i)
		longest = Math.max(longest, lines[i].length);
	var textH = Math.max(32, lines.length * 12);
	var win = new RIPUIWindow(pTitle, Math.max(260, longest * 8 + 80), (pTitle.length > 0 ? RIPUI_TAB_H : 0) + textH + 20 + pExtraHeight);
	win.onPaint = function(pPen) {
		// Alerts have a dark stripe at the left, with the icon on its edge
		pPen.bar(RIPUI_DKGRAY, this.x + 2, this.bodyY + 2, this.x + 24, this.y + this.h - 3);
		ripUIIcon(pPen, pIcon, this.x + 10, this.bodyY + 9, 32);
		var y = this.bodyY + 10 + Math.floor((textH - lines.length * 12) / 2) + 2;
		for (var i = 0; i < lines.length; ++i)
			pPen.text(RIPUI_BLACK, this.x + 58, y + i * 12, lines[i]);
	};
	return win;
}

// Shows an error or other information, with an OK button
//
// Parameters:
//  pText: The message
//  pIcon: Optional - The name of an icon.  Defaults to "warning".
function ripUIShowMessage(pText, pIcon)
{
	ripUIAlert("SlyVote", pText, pIcon ? pIcon : "warning", [{ id: "ok", label: "OK", key: "O" }], 0);
}

// Asks a yes/no question, where the default is No
//
// Parameters:
//  pTitle: The title of the window
//  pQuestion: The question
//
// Return value: Boolean - True for Yes, or false for No
function ripUIConfirm(pTitle, pQuestion)
{
	return (ripUIAlert(pTitle, pQuestion, "warning", [{ id: "yes", label: "Yes", key: "Y" }, { id: "no", label: "No", key: "N" }], 1) === "yes");
}

// Opens a window with a message and no buttons.  The caller closes it.
//
// Parameters:
//  pText: The message
//  pIcon: The name of an icon
//
// Return value: The RIPUIWindow
function ripUIOpenNotice(pText, pIcon)
{
	var win = ripUICreateMessageWindow("", pText, pIcon, 0);
	win.open();
	return win;
}

// Shows a message for a short time, or until the user presses a key or clicks
//
// Parameters:
//  pText: The message
//  pIcon: The name of an icon
function ripUIShowBriefly(pText, pIcon)
{
	var win = ripUIOpenNotice(pText, pIcon);
	if (console.inkey(K_NONE, ERROR_PAUSE_WAIT_MS) === RIPUI_CLICK_PREFIX)
		ripUIReadMouse();
	win.close();
}

// Lets the user type some text in a window
//
// Parameters:
//  pOptions: An object with the following properties:
//            title: The title of the window
//            prompt: The text above the field
//            value: The initial text
//            maxLen: The maximum length
//            keys: Optional - A regular expression for the characters that are allowed
//            icon: The name of an icon
//
// Return value: The text, or null if the user canceled it
function ripUIInput(pOptions)
{
	var cols = Math.min(60, Math.max(24, pOptions.maxLen));
	var TEXT_X = 50;
	var width = Math.max(cols * 8 + 13, pOptions.prompt.length * 8) + TEXT_X + 12;
	var win = new RIPUIWindow(pOptions.title, width, RIPUI_TAB_H + 78);
	var field = new RIPUITextField(win.x + TEXT_X, win.bodyY + 24, cols, 1, pOptions.maxLen, pOptions.value);
	field.keys = (pOptions.keys ? pOptions.keys : null);
	win.onPaint = function(pPen) {
		ripUIIcon(pPen, pOptions.icon, this.x + 10, this.bodyY + 10, 32);
		pPen.text(RIPUI_BLACK, this.x + TEXT_X, this.bodyY + 11, pOptions.prompt);
		field.paint(pPen);
	};
	win.addButtons([{ id: "close", label: "Cancel" }, { id: "ok", label: "OK" }], 1);
	win.open();
	var text = null;
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button" || event.key === KEY_ENTER || event.key === KEY_ABORT)
		{
			if (event.id === "ok" || event.key === KEY_ENTER)
				text = field.value;
			break;
		}
		field.handle(event);
	}
	win.close();
	return text;
}

// Shows a window with a list, and handles the input for it.
//
// Parameters:
//  pOptions: An object with the following properties:
//            title: The title of the window
//            heading: Optional - Text above the list
//            cols: The width of the text in the list, in characters
//            maxRows: The maximum number of rows
//            minRows: Optional - The minimum number of rows
//            rowHeight: Optional - The height of the rows in pixels
//            count, item: The functions for the list (see RIPUIList)
//            sel: The index of the item to select at first, or -1 for a list that is only for reading
//            buttons: The buttons (see RIPUIWindow.addButtons())
//            onOpen: Optional - A function that is called when an item is chosen.  The parameter is the RIPUIList.
//                    It returns true to keep the window open.
function ripUIRunList(pOptions)
{
	var rowH = (pOptions.rowHeight ? pOptions.rowHeight : 13);
	var rows = Math.max(pOptions.minRows ? pOptions.minRows : 3, Math.min(pOptions.count(), pOptions.maxRows));
	var headingH = (pOptions.heading ? 14 : 0);
	var win = new RIPUIWindow(pOptions.title, ripUIListWidth(pOptions.cols, false) + 16,
	                          RIPUI_TAB_H + 8 + headingH + rows * rowH + 4 + RIPUI_BUTTON_H + 12);
	var list = new RIPUIList(win, win.x + 8, win.bodyY + 8 + headingH, pOptions.cols, rows, rowH, false);
	list.count = pOptions.count;
	list.item = pOptions.item;
	list.sel = pOptions.sel;
	win.onPaint = function(pPen) {
		if (pOptions.heading)
			pPen.text(RIPUI_BLACK, list.textX, this.bodyY + 9, pOptions.heading);
		list.paint(pPen);
	};
	win.addButtons(pOptions.buttons, pOptions.buttons.length - 1);
	win.open();
	var keepOpen = true;
	while (keepOpen)
	{
		var event = win.getEvent(false);
		var chosen = false;
		if (event.type === "button")
		{
			chosen = (event.id === "open");
			keepOpen = chosen;
		}
		else
		{
			var result = list.handle(event, true);
			if (result === "enter" || result === "again")
				chosen = true;
			else if (result === "" && event.type === "key")
			{
				if (event.key === " " && list.sel >= 0)
					chosen = true;
				// Any other key closes a window that is only for reading
				else if (list.sel < 0 || event.key.toUpperCase() === "Q" || event.key === KEY_ABORT)
					keepOpen = false;
			}
		}
		if (chosen && pOptions.onOpen)
		{
			keepOpen = pOptions.onOpen(list);
			if (keepOpen)
				list.update();
		}
	}
	win.close();
}

// Shows text in a scrolling window
//
// Parameters:
//  pTitle: The title of the window
//  pRows: An array of objects with c (text) and a (attributes), from ripUIRow()
//  pCols: The width of the text
function ripUIShowText(pTitle, pRows, pCols)
{
	ripUIRunList({
		title: pTitle,
		cols: pCols,
		maxRows: 26,
		rowHeight: 10,
		count: function() { return pRows.length; },
		item: function(pIndex) { return pRows[pIndex]; },
		sel: -1,
		buttons: [{ id: "close", label: "Close" }]
	});
}

///////////////////////////////////////////////////////////////////////////////////
// SlyVote's screens.  The functions with names that end with _RIP do the same as the ones in
// slyvote.js with the same name.

// Shows the main window & lets the user choose what to do.
//
// Return value: The next program state (see the constants in slyvote.js)
function DoMainMenu_RIP()
{
	ripUIUpdateMainWindow(false);
	switch (ripUIChooseFromMainWindow())
	{
		case "vote":
			if (ripUICheckCanPost())
				return VOTING_ON_A_POLL;
			break;
		case "answerAll":
			if (ripUICheckCanPost())
				return VOTE_ON_ALL_POLLS;
			break;
		case "create":
			// Only let the user create a poll if the user is allowed to post in the sub-board
			if (ripUICheckCanPost() && ripUICreatePoll(gSubBoardCode))
			{
				gRIPUI.subBoardHasPolls[gSubBoardCode] = true;
				gSubBoardPollCountObj = CountPollsInSubBoard(gSubBoardCode);
			}
			break;
		case "results":
			if (msg_area.sub[gSubBoardCode].can_read)
				return VIEWING_VOTE_RESULTS;
			ripUIShowMessage(format(ripUIBBSText(CantReadSub), msg_area.sub[gSubBoardCode].grp_name, msg_area.sub[gSubBoardCode].name));
			break;
		case "stats":
			ViewStats_RIP(gSubBoardCode);
			break;
		case "changeSub":
			var subCode = ChooseVotingSubBoard_RIP(gSlyVoteCfg.msgGroups).subBoardChoice;
			if (subCode.length > 0 && msg_area.sub.hasOwnProperty(subCode))
			{
				ripUIShowStatus("Counting the polls...");
				gSubBoardCode = subCode;
				gSubBoardPollCountObj = CountPollsInSubBoard(gSubBoardCode);
				ripUIShowStatus("");
				ripUIUpdateMainWindow(true);
			}
			break;
		case "quit":
			return EXIT_SLYVOTE;
	}
	return MAIN_MENU;
}

// Handles the input for the main window
//
// Return value: The ID of the button that was chosen (see ripUIBuildMainButtons())
function ripUIChooseFromMainWindow()
{
	var buttons = gRIPUI.buttons;
	var setFocus = function(pIndex) {
		if (pIndex === gRIPUI.focus)
			return;
		ripUIDrawButtonEdge(gRIPUI.pen, buttons[gRIPUI.focus], false);
		gRIPUI.focus = pIndex;
		ripUIDrawButtonEdge(gRIPUI.pen, buttons[pIndex], true);
		gRIPUI.pen.flush();
	};
	while (true)
	{
		var event = ripUIGetEvent();
		if (event.type === "click")
		{
			for (var i = 0; i < buttons.length; ++i)
			{
				if (ripUIContains(buttons[i], event.x, event.y))
				{
					setFocus(i);
					return buttons[i].id;
				}
			}
			// The close box
			if (event.y >= RIPUI_MAIN.y0 && event.y < RIPUI_MAIN.bodyY && event.x >= RIPUI_MAIN.x0 && event.x < RIPUI_MAIN.x0 + 22)
				return "quit";
			continue;
		}
		if (event.type !== "key")
			continue;
		switch (event.key)
		{
			case null:
			case "":
			case KEY_ESC:
			case KEY_ABORT:
				return "quit";
			case KEY_UP:
			case KEY_LEFT:
				setFocus((gRIPUI.focus + buttons.length - 1) % buttons.length);
				break;
			case KEY_DOWN:
			case KEY_RIGHT:
			case "\t":
				setFocus((gRIPUI.focus + 1) % buttons.length);
				break;
			case KEY_HOME:
			case KEY_PAGEUP:
				setFocus(0);
				break;
			case KEY_END:
			case KEY_PAGEDN:
				setFocus(buttons.length - 1);
				break;
			case KEY_ENTER:
			case " ":
				return buttons[gRIPUI.focus].id;
			default:
				var key = event.key.toUpperCase();
				for (var i = 0; i < buttons.length; ++i)
				{
					if (key === buttons[i].num || key === buttons[i].key)
					{
						setFocus(i);
						return buttons[i].id;
					}
				}
				break;
		}
	}
}

// Returns whether the user can post in the current sub-board, and displays the reason if not
function ripUICheckCanPost()
{
	if (msg_area.sub[gSubBoardCode].can_post)
		return true;
	ripUIShowMessage(ripUIBBSText(CantPostOnSub));
	return false;
}

// Lets the user choose a voting sub-board when there are multiple sub-boards configured.
//
// Parameters:
//  pMsgGrps: An object of message group indexes, where each item has an array of sub-board codes
//
// Return value: An object with the property subBoardChoice: The internal code of the sub-board that the
//               user chose, or a blank string if the user aborted.
function ChooseVotingSubBoard_RIP(pMsgGrps)
{
	var chosenSubCode = "";
	var curSubCode = gSubBoardCode.toLowerCase();
	var grpIndexes = Object.keys(pMsgGrps);
	var curGrp = 0;
	for (var i = 0; i < grpIndexes.length; ++i)
	{
		for (var subIdx = 0; subIdx < pMsgGrps[grpIndexes[i]].length; ++subIdx)
		{
			if (pMsgGrps[grpIndexes[i]][subIdx].toLowerCase() === curSubCode)
				curGrp = i;
		}
	}

	// Lets the user choose a sub-board in a group.  Returns whether the user chose one.
	var chooseSubInGroup = function(pGrpIdx) {
		var subCodes = pMsgGrps[pGrpIdx];
		var sel = 0;
		for (var i = 0; i < subCodes.length; ++i)
		{
			if (subCodes[i].toLowerCase() === curSubCode)
				sel = i;
		}
		var COLS = 56;
		ripUIRunList({
			title: "Sub-Boards: " + ripUIShorten(ripUIMsgText(msg_area.grp_list[pGrpIdx].name), 30),
			heading: "Choose a sub-board  (" + RIPUI_CHECK_MARK + " = Has polls)",
			cols: COLS,
			minRows: 8,
			maxRows: 18,
			count: function() { return subCodes.length; },
			item: function(pIndex) {
				var subCode = subCodes[pIndex];
				// This can take a while for a large sub-board, so only check the ones that are displayed
				if (!gRIPUI.subBoardHasPolls.hasOwnProperty(subCode))
					gRIPUI.subBoardHasPolls[subCode] = subBoardHasPolls(subCode);
				var hasPolls = gRIPUI.subBoardHasPolls[subCode];
				return ripUIRow([hasPolls ? RIPUI_CHECK_MARK + " " : "  ", RIPUI_GREEN,
				                 ripUIMsgText(msg_area.sub[subCode].name), hasPolls ? RIPUI_BLACK : RIPUI_DKGRAY], COLS);
			},
			sel: sel,
			buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "Choose" }],
			onOpen: function(pList) {
				chosenSubCode = subCodes[pList.sel];
				return false;
			}
		});
		return (chosenSubCode.length > 0);
	};

	// If there is only one message group, then just let the user choose sub-boards within that message
	// group.
	if (grpIndexes.length === 1)
		chooseSubInGroup(grpIndexes[0]);
	else
	{
		ripUIRunList({
			title: "Message Groups",
			heading: "Choose a group",
			cols: 48,
			minRows: 6,
			maxRows: 18,
			count: function() { return grpIndexes.length; },
			item: function(pIndex) { return { text: ripUIMsgText(msg_area.grp_list[grpIndexes[pIndex]].name) }; },
			sel: curGrp,
			buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "Open" }],
			onOpen: function(pList) { return !chooseSubInGroup(grpIndexes[pList.sel]); }
		});
	}
	return { subBoardChoice: chosenSubCode };
}

// Lets the user choose a poll to vote on, or vote on all of them
//
// Parameters:
//  pLetUserChoose: Boolean - Whether or not to let the user choose a poll.  If false, then all
//                  polls will be presented in order.
//
// Return value: The next program state (see the constants in slyvote.js)
function ChooseVotePoll_RIP(pLetUserChoose)
{
	var pollInfo = GetPollHdrs(gSubBoardCode, true, true);
	var pollHdrs = pollInfo.msgHdrs;
	if (pollInfo.errorMsg.length > 0)
	{
		ripUIShowMessage(pollInfo.errorMsg);
		return MAIN_MENU;
	}
	if (pollHdrs.length === 0)
	{
		if (pollInfo.pollsExist)
			ripUIShowMessage("You have already voted on all polls in this sub-board, or all polls are closed.", "info");
		else
			ripUIShowMessage("There are no polls to vote on in this sub-board.", "info");
		return MAIN_MENU;
	}
	if ((user.security.restrictions & UFLAG_V) === UFLAG_V)
	{
		ripUIShowMessage(ripUIBBSText(R_Voting));
		return MAIN_MENU;
	}

	if (pLetUserChoose)
	{
		var SUBJECT_COLS = 50;
		ripUIRunList({
			title: "Vote On A Poll",
			heading: "Choose a poll to vote on",
			cols: 72,
			minRows: 8,
			maxRows: 18,
			count: function() { return pollHdrs.length; },
			item: function(pIndex) {
				return ripUIRow([ripUIPad(ripUIShorten(ripUIMsgText(pollHdrs[pIndex].subject), SUBJECT_COLS), SUBJECT_COLS + 2), RIPUI_BLACK,
				                 ripUIShorten(ripUIMsgText(pollHdrs[pIndex].from), 20), RIPUI_DKGRAY], 72);
			},
			sel: 0,
			buttons: [{ id: "close", label: "Close" }, { id: "open", label: "Vote" }],
			onOpen: function(pList) {
				var result = ripUIVoteOnPoll(gSubBoardCode, null, pollHdrs[pList.sel].number, "", false, null);
				// The list is for the polls that the user hasn't voted on
				if (result.voted)
					pollHdrs.splice(pList.sel, 1);
				return (pollHdrs.length > 0);
			}
		});
	}
	else
	{
		var win = null;
		for (var i = 0; i < pollHdrs.length; ++i)
		{
			var result = ripUIVoteOnPoll(gSubBoardCode, null, pollHdrs[i].number, format("Poll %d of %d", i + 1, pollHdrs.length), true, win);
			win = result.win;
			if (!result.voted && !result.skipped)
				break;
		}
		if (win !== null)
			win.close();
	}
	return MAIN_MENU;
}

// Lets the user vote on a poll, and displays whether it succeeded
//
// Parameters:
//  pSubBoardCode: The internal code of the sub-board
//  pMsgbase: The open MsgBase object, or null to open it here
//  pMsgNum: The message number of the poll
//  pPosText: For voting on all polls, text with the number of the poll.  Otherwise, a blank string.
//  pVotingOnAll: Boolean - Whether the user is voting on all polls.  If so, there's a button to skip
//                the poll, and the window stays open (since there might be another poll).
//  pOldWin: When voting on all polls, the window for the previous poll, or null if there wasn't one
//
// Return value: An object with the following properties:
//               voted: Boolean - Whether the user's vote was saved
//               skipped: Boolean - Whether the user chose to skip the poll
//               win: When voting on all polls, the window that is open, or null
function ripUIVoteOnPoll(pSubBoardCode, pMsgbase, pMsgNum, pPosText, pVotingOnAll, pOldWin)
{
	var retObj = { voted: false, skipped: false, win: pOldWin };
	var errorMsg = "";
	var msgbase = (pMsgbase === null ? new MsgBase(pSubBoardCode) : pMsgbase);
	if (pMsgbase !== null || msgbase.open())
	{
		var pollHdr = msgbase.get_msg_header(false, pMsgNum, true);
		if (pollHdr !== null && IsReadableMsgHdr(pollHdr, pSubBoardCode))
		{
			// VoteOnPoll() checks whether the user can vote before it calls the function
			var voteRetObj = VoteOnPoll(pSubBoardCode, msgbase, pollHdr, user, function() {
				var ballot = ripUIFillOutBallot(pollHdr, pPosText, pVotingOnAll, pOldWin);
				retObj.win = (pVotingOnAll ? ballot.win : null);
				retObj.skipped = ballot.skipped;
				return ballot.votes;
			}, true);
			retObj.voted = voteRetObj.savedVote;
			if (voteRetObj.errorMsg.length > 0)
				errorMsg = trimSpaces(ripUIMsgText(voteRetObj.errorMsg), true, true, true);
			else if (!voteRetObj.BBSHasVoteFunction)
				errorMsg = "This BBS doesn't support voting.";
		}
		else
			errorMsg = "Unable to retrieve the poll options";
		if (pMsgbase === null)
			msgbase.close();
	}
	else
		errorMsg = "Failed to open the messagebase";

	if (retObj.voted)
	{
		IncrementNumPollsVotedForUser();
		ripUIShowBriefly("Your vote was successfully saved.", "ballot");
	}
	else if (errorMsg.length > 0)
		ripUIShowMessage(errorMsg);
	return retObj;
}

// Shows a poll's question & answers, and lets the user choose the answer(s)
//
// Parameters:
//  pPollHdr: The header of the poll
//  pPosText, pVotingOnAll, pOldWin: See ripUIVoteOnPoll()
//
// Return value: An object with the following properties:
//               votes: A bitfield with the user's choices, or null if the user didn't vote
//               skipped: Boolean - Whether the user chose to skip the poll
//               win: The window, if it's still open
function ripUIFillOutBallot(pPollHdr, pPosText, pVotingOnAll, pOldWin)
{
	var retObj = { votes: null, skipped: false, win: null };
	var COLS = 70;
	var pollText = GetPollTextAndOpts(pPollHdr);
	var options = pollText.options.map(ripUIMsgText);
	// 0 means the same as 1
	var maxVotes = Math.max(1, Math.min(pPollHdr.votes > 0 ? pPollHdr.votes : 1, options.length));
	var multiple = (maxVotes > 1);
	var question = ripUIWrap(ripUIMsgText(pPollHdr.subject), COLS).slice(0, 3);
	var allComments = [];
	for (var i = 0; i < pollText.commentLines.length; ++i)
		allComments = allComments.concat(ripUIWrap(ripUIMsgText(pollText.commentLines[i]), COLS));
	var MAX_COMMENT_LINES = 6;
	var comments = allComments;
	var moreComments = (allComments.length > MAX_COMMENT_LINES);
	if (moreComments)
	{
		comments = allComments.slice(0, MAX_COMMENT_LINES - 1);
		comments.push("... (press C to read the rest)");
	}

	// Figure out the size.  When voting on all polls, all of the windows have the same size, so that
	// each one covers the previous one.
	var ROW_H = 13;
	var MAX_H = RIPUI_MAX_Y - RIPUI_MIN_Y;
	var listY = 10 + question.length * 11 + 4 + (comments.length > 0 ? comments.length * 10 + 5 : 0) + 14; // From the top of the body
	var fixedH = RIPUI_TAB_H + listY + 4 + RIPUI_BUTTON_H + 12;
	var rows = Math.min(Math.floor((MAX_H - fixedH) / ROW_H), pVotingOnAll ? 100 : Math.max(3, options.length));
	var win = new RIPUIWindow(pPosText.length > 0 ? pPosText : "Ballot", ripUIListWidth(COLS, true) + 16,
	                          pVotingOnAll ? MAX_H : fixedH + rows * ROW_H);
	var list = new RIPUIList(win, win.x + 8, win.bodyY + listY, COLS, rows, ROW_H, true);
	list.radio = !multiple;
	var checked = {};
	var numChecked = 0;
	list.count = function() { return options.length; };
	list.item = function(pIndex) {
		return { text: options[pIndex], checked: (multiple ? checked.hasOwnProperty(pIndex) : pIndex === list.sel) };
	};
	// The number of answers that are chosen
	var countGrid = new RIPUIGrid(win.x + 12, win.y + win.h - 23, 20, 1, 12, RIPUI_GRAY);
	var showCount = function(pPen) {
		countGrid.setRowText(pPen, 0, format("%d of %d chosen", numChecked, maxVotes), RIPUI_ATTR_PANEL);
	};
	win.onPaint = function(pPen) {
		var y = this.bodyY + 9;
		for (var i = 0; i < question.length; ++i, y += 11)
			pPen.text(RIPUI_BLUE, this.x + 12, y, question[i], true);
		y += 4;
		if (comments.length > 0)
		{
			for (var i = 0; i < comments.length; ++i, y += 10)
				pPen.text(RIPUI_BLACK, this.x + 12, y, comments[i]);
			y += 5;
		}
		pPen.text(RIPUI_DKGRAY, this.x + 12, y, multiple ? format("Choose up to %d answers:  (Spacebar=Choose, Enter=Vote)", maxVotes) :
		                                                   "Choose an answer:  (Enter=Vote)");
		list.paint(pPen);
		if (multiple)
		{
			countGrid.reset();
			showCount(pPen);
		}
	};
	var buttons = [{ id: "close", label: pVotingOnAll ? "Quit" : "Cancel" }];
	if (moreComments)
		buttons.push({ id: "comments", label: "Comments" });
	if (pVotingOnAll)
		buttons.push({ id: "skip", label: "Skip" });
	buttons.push({ id: "vote", label: "Vote", icon: "ballot" });
	win.addButtons(buttons, buttons.length - 1);
	win.open(pOldWin);

	while (true)
	{
		var event = win.getEvent(false);
		var action = "";
		if (event.type === "button")
			action = event.id;
		else
		{
			switch (list.handle(event, true))
			{
				case "enter":
					action = "vote";
					break;
				case "click":
				case "again":
					action = "toggle";
					break;
				case "moved":
					break;
				default:
					var key = (event.type === "key" ? event.key.toUpperCase() : "");
					if (key === " ")
						action = "toggle";
					else if (key === "C" && moreComments)
						action = "comments";
					else if (key === "S" && pVotingOnAll)
						action = "skip";
					else if (key === "Q" || key === KEY_ABORT)
						action = "close";
					break;
			}
		}
		if (action === "toggle" && multiple && options.length > 0)
		{
			if (checked.hasOwnProperty(list.sel))
			{
				delete checked[list.sel];
				--numChecked;
			}
			else if (numChecked < maxVotes)
			{
				checked[list.sel] = true;
				++numChecked;
			}
			else
				console.beep();
			showCount(gRIPUI.pen);
			list.update();
		}
		else if (action === "comments")
			ripUIShowText("Comments", allComments.map(function(pLine) { return ripUIRow([pLine, RIPUI_BLACK], COLS); }), COLS);
		else if (action === "vote")
		{
			if (options.length === 0 || (multiple && numChecked === 0))
			{
				ripUIShowMessage(options.length === 0 ? "This poll doesn't have any answers." : "Choose at least one answer first.", "info");
				continue;
			}
			retObj.votes = 0;
			if (multiple)
			{
				for (var index in checked)
					retObj.votes |= (1 << index);
			}
			else
				retObj.votes = (1 << list.sel);
			break;
		}
		else if (action === "skip" || action === "close")
		{
			retObj.skipped = (action === "skip");
			break;
		}
	}
	if (pVotingOnAll)
		retObj.win = win;
	else
		win.close();
	return retObj;
}

// Shows a form for creating a poll, and posts the poll.  This does the same as Synchronet's postpoll.js.
//
// Parameters:
//  pSubBoardCode: The internal code of the sub-board
//
// Return value: Boolean - Whether a poll was posted
function ripUICreatePoll(pSubBoardCode)
{
	if ((msg_area.sub[pSubBoardCode].settings & SUB_NOVOTING) === SUB_NOVOTING)
	{
		ripUIShowMessage(ripUIBBSText(VotingNotAllowed));
		return false;
	}
	var ANSWER_ROWS = Math.ceil(MSG_POLL_MAX_ANSWERS / 2);
	var TEXT_COLS = 70;
	var MAX_TEXT_LEN = 127; // This is the most that postpoll.js allows
	var win = new RIPUIWindow("Create A Poll", 622, RIPUI_MAX_Y - RIPUI_MIN_Y);
	var x = win.x + 12;
	var y = win.bodyY;
	var fields = [
		new RIPUITextField(x, y + 18, TEXT_COLS, 1, MAX_TEXT_LEN, ""),
		new RIPUITextField(x, y + 49, TEXT_COLS, 3, 2000, "")
	];
	fields[1].allowNewLines = true;
	for (var i = 0; i < MSG_POLL_MAX_ANSWERS; ++i)
		fields.push(new RIPUITextField(x + 20 + (i < ANSWER_ROWS ? 0 : 302), y + 100 + (i % ANSWER_ROWS) * 17, 32, 1, MAX_TEXT_LEN, ""));
	var maxVotesField = new RIPUITextField(win.x + 166, win.y + win.h - 25, 2, 1, 2, "1");
	maxVotesField.keys = /[0-9]/;
	fields.push(maxVotesField);
	// Who can see the results (see POLL_RESULTS_* in smbdefs.js)
	var visibility = 0;
	var radioButtons = [
		{ label: "Only people who have voted" }, { label: "Everyone" },
		{ label: "Everyone, after it's closed" }, { label: "Only you" }
	];
	for (var i = 0; i < radioButtons.length; ++i)
	{
		radioButtons[i].x = x + (i % 2) * 302;
		radioButtons[i].y = y + 254 + Math.floor(i / 2) * 13;
		radioButtons[i].w = 20 + radioButtons[i].label.length * 8;
		radioButtons[i].h = 12;
	}
	win.onPaint = function(pPen) {
		pPen.text(RIPUI_BLACK, x, y + 8, "Question");
		pPen.text(RIPUI_BLACK, x, y + 39, "Comments (optional)");
		pPen.text(RIPUI_BLACK, x, y + 90, "Answers");
		for (var i = 0; i < fields.length; ++i)
		{
			if (i >= 2 && fields[i] !== maxVotesField)
				pPen.text(RIPUI_DKGRAY, fields[i].x - 20, fields[i].y + 4, format("%2d", i - 1));
			fields[i].paint(pPen);
		}
		pPen.text(RIPUI_BLACK, x, y + 242, "Who can see the results (besides you)");
		drawVisibility(pPen);
		pPen.text(RIPUI_BLACK, x, maxVotesField.y + 4, "Answers per voter:");
	};
	var drawVisibility = function(pPen) {
		for (var i = 0; i < radioButtons.length; ++i)
		{
			var button = radioButtons[i];
			pPen.bar(RIPUI_GRAY, button.x, button.y, button.x + 290, button.y + 11);
			ripUIDrawRadioButton(pPen, button.x, button.y, i === visibility);
			pPen.text(focus === VISIBILITY_FOCUS && i === visibility ? RIPUI_BLUE : RIPUI_BLACK, button.x + 18, button.y + 2, button.label);
		}
	};
	win.addButtons([{ id: "close", label: "Cancel" }, { id: "post", label: "Post Poll", icon: "create" }], -1);

	// What has the keyboard focus: The index of a field, or one of these.  The Tab key goes through the fields,
	// with the visibility before the last field, and then the buttons.
	var VISIBILITY_FOCUS = 100;
	var BUTTON_FOCUS = 200; // Plus the index of the button
	var focusOrder = [];
	for (var i = 0; i < fields.length - 1; ++i)
		focusOrder.push(i);
	focusOrder.push(VISIBILITY_FOCUS, fields.length - 1, BUTTON_FOCUS + 1, BUTTON_FOCUS);
	var focus = 0;
	for (var i = 1; i < fields.length; ++i)
		fields[i].focused = false;
	var setFocus = function(pFocus) {
		if (pFocus === focus)
			return;
		var oldFocus = focus;
		focus = pFocus;
		[oldFocus, pFocus].forEach(function(pWhich) {
			if (pWhich < fields.length)
			{
				fields[pWhich].focused = (pWhich === focus);
				fields[pWhich].draw(gRIPUI.pen);
			}
			else if (pWhich === VISIBILITY_FOCUS)
				drawVisibility(gRIPUI.pen);
		});
		win.setFocus(pFocus >= BUTTON_FOCUS ? pFocus - BUTTON_FOCUS : -1);
		gRIPUI.pen.flush();
	};
	var moveFocus = function(pAmount) {
		var idx = focusOrder.indexOf(focus) + pAmount;
		setFocus(focusOrder[(idx + focusOrder.length) % focusOrder.length]);
	};

	win.open();
	var posted = false;
	while (!posted)
	{
		var event = win.getEvent(false);
		var action = "";
		if (event.type === "button")
			action = event.id;
		else if (event.type === "click")
		{
			for (var i = 0; i < fields.length; ++i)
			{
				if (ripUIContains(fields[i], event.x, event.y))
				{
					setFocus(i);
					fields[i].handle(event);
				}
			}
			for (var i = 0; i < radioButtons.length; ++i)
			{
				if (ripUIContains(radioButtons[i], event.x, event.y))
				{
					visibility = i;
					if (focus === VISIBILITY_FOCUS)
					{
						drawVisibility(gRIPUI.pen);
						gRIPUI.pen.flush();
					}
					else
						setFocus(VISIBILITY_FOCUS);
				}
			}
		}
		else if (event.type === "key")
		{
			var key = event.key;
			if (key === "\t")
				moveFocus(1);
			else if (key === KEY_ABORT)
				action = "close";
			else if (focus < fields.length && fields[focus].handle(event))
				continue;
			else if (key === KEY_ENTER && focus >= BUTTON_FOCUS)
				action = win.buttons[focus - BUTTON_FOCUS].id;
			// Enter in a blank answer means that there are no more answers
			else if (key === KEY_ENTER && focus >= 2 && focus < fields.length - 1 && fields[focus].value.length === 0)
				setFocus(VISIBILITY_FOCUS);
			else if (key === KEY_ENTER)
				moveFocus(1);
			else if (focus === VISIBILITY_FOCUS && (/^[0-3]$/.test(key) || key === KEY_LEFT || key === KEY_RIGHT || key === " "))
			{
				if (/^[0-3]$/.test(key))
					visibility = parseInt(key, 10);
				else
					visibility = (visibility + (key === KEY_LEFT ? 3 : 1)) % 4;
				drawVisibility(gRIPUI.pen);
				gRIPUI.pen.flush();
			}
			else if (key === KEY_UP || key === KEY_LEFT)
				moveFocus(-1);
			else if (key === KEY_DOWN || key === KEY_RIGHT)
				moveFocus(1);
		}
		if (action === "close")
		{
			var isBlank = fields.every(function(pField) { return pField === maxVotesField || pField.value.length === 0; });
			if (isBlank || !bbs.online || ripUIConfirm("Create A Poll", "Discard this poll?"))
				break;
		}
		else if (action === "post")
		{
			var answers = [];
			for (var i = 2; i < fields.length - 1; ++i)
			{
				var answer = trimSpaces(fields[i].value, true, false, true);
				if (answer.length > 0)
					answers.push(answer);
			}
			var question = trimSpaces(fields[0].value, true, false, true);
			var maxVotes = parseInt(maxVotesField.value, 10);
			if (question.length === 0)
			{
				ripUIShowMessage("The poll needs a question.", "info");
				setFocus(0);
			}
			else if (answers.length < 2)
			{
				ripUIShowMessage("The poll needs at least 2 answers.", "info");
				setFocus(2 + answers.length);
			}
			else if (isNaN(maxVotes) || maxVotes < 1 || maxVotes > answers.length)
			{
				ripUIShowMessage("The number of answers per voter can be from 1 to " + answers.length + ".", "info");
				setFocus(fields.length - 1);
			}
			else
			{
				var errorMsg = ripUIPostPoll(pSubBoardCode, question, fields[1].getLines(), answers, visibility, maxVotes);
				posted = (errorMsg.length === 0);
				if (posted)
					ripUIShowBriefly("Your poll was posted.", "create");
				else
					ripUIShowMessage("Unable to post the poll:\n" + errorMsg);
			}
		}
	}
	win.close();
	return posted;
}

// Saves a new poll
//
// Parameters:
//  pSubBoardCode: The internal code of the sub-board
//  pQuestion: The question
//  pComments: An array of comment lines
//  pAnswers: An array with the answers
//  pVisibility: Who can see the results: 0 for people who voted, 1 for everyone, 2 for everyone
//               once the poll is closed, or 3 for only the user who posted it
//  pMaxVotes: The maximum number of answers that a user can choose
//
// Return value: An error message, or a blank string on success
function ripUIPostPoll(pSubBoardCode, pQuestion, pComments, pAnswers, pVisibility, pMaxVotes)
{
	var poll = {
		subject: pQuestion,
		from: user.alias,
		from_ext: user.number,
		to: "All",
		votes: pMaxVotes,
		auxattr: pVisibility << POLL_RESULTS_SHIFT,
		field_list: []
	};
	for (var i = 0; i < pComments.length; ++i)
		poll.field_list.push({ type: SMB_COMMENT, data: pComments[i] });
	for (var i = 0; i < pAnswers.length; ++i)
		poll.field_list.push({ type: SMB_POLL_ANSWER, data: pAnswers[i] });
	var msgbase = new MsgBase(pSubBoardCode);
	if (!msgbase.open())
		return "Failed to open the messagebase";
	var errorMsg = "";
	if (!msgbase.add_poll(poll))
		errorMsg = (msgbase.last_error ? ripUIMsgText(msgbase.last_error) : "Unknown error");
	msgbase.close();
	return errorMsg;
}

// Lets the user view the voting results for a sub-board.
//
// Parameters:
//  pSubBoardCode: The internal code of the sub-board to view voting results for
//
// Return value: The next program state (see the constants in slyvote.js)
function ViewVoteResults_RIP(pSubBoardCode)
{
	var msgbase = new MsgBase(pSubBoardCode);
	if (!msgbase.open())
	{
		ripUIShowMessage("Failed to open the messagebase");
		return MAIN_MENU;
	}
	// Get the polls, and find the last one that the user read
	var allHdrs = msgbase.get_all_msg_headers(true);
	var pollHdrs = [];
	var pollIdx = 0;
	var lastRead = msg_area.sub[pSubBoardCode].last_read;
	if (gUserSettings.lastRead.hasOwnProperty(pSubBoardCode))
		lastRead = gUserSettings.lastRead[pSubBoardCode];
	for (var prop in allHdrs)
	{
		if (!IsReadableMsgHdr(allHdrs[prop], pSubBoardCode))
			continue;
		if (allHdrs[prop].number === lastRead)
			pollIdx = pollHdrs.length;
		pollHdrs.push(allHdrs[prop]);
	}
	if (pollHdrs.length === 0)
	{
		msgbase.close();
		ripUIShowMessage("There are no polls to view.", "info");
		return MAIN_MENU;
	}

	var canValidate = (user.is_sysop && msg_area.sub[pSubBoardCode].is_moderated);
	var win = new RIPUIWindow("Poll Results", 632, RIPUI_MAX_Y - RIPUI_MIN_Y - 1, 3, RIPUI_MIN_Y);
	var BODY_COLS = 74;
	var HEADER_COLS = 64;
	var header = new RIPUIGrid(win.x + 10, win.bodyY + 7, HEADER_COLS, 5, 12, RIPUI_GRAY);
	var avatar = new RIPUIGrid(win.x + win.w - 92, win.bodyY + 7, 10, 6, 10, RIPUI_BLACK);
	var shownAvatar = null; // Whose avatar is on the screen
	var list = new RIPUIList(win, win.x + 8, win.bodyY + 72, BODY_COLS, 20, 10, false);
	var rows = [];
	list.sel = -1;
	list.count = function() { return rows.length; };
	list.item = function(pIndex) { return rows[pIndex]; };
	// Draws the information about the poll, above the results
	var drawHeader = function(pPen) {
		var pollHdr = pollHdrs[pollIdx];
		var sub = msg_area.sub[pSubBoardCode];
		var from = ripUIMsgText(pollHdr.from) + (typeof(pollHdr.from_net_addr) === "string" ? " (" + ripUIMsgText(pollHdr.from_net_addr) + ")" : "");
		var date = pollHdr.date.replace(/ [-+][0-9]+$/, "") + " " + system.zonestr(pollHdr.when_written_zone);
		var items = [
			["   Area: ", ripUIMsgText(sub.grp_name) + " - " + ripUIMsgText(sub.name), RIPUI_BLACK],
			["   Poll: ", format("%d of %d", pollIdx + 1, pollHdrs.length), RIPUI_BLACK],
			["   From: ", from, RIPUI_BLACK],
			["Subject: ", ripUIMsgText(pollHdr.subject), RIPUI_BLUE],
			["   Date: ", date, RIPUI_BLACK]
		];
		for (var i = 0; i < items.length; ++i)
		{
			var row = ripUIRow([items[i][0], RIPUI_DKGRAY, ripUIShorten(items[i][1], HEADER_COLS - 9), items[i][2]], HEADER_COLS, RIPUI_GRAY);
			header.setRow(pPen, i, row.c, row.a);
		}
		var avatarKey = pollHdr.from + "\n" + pollHdr.from_ext + "\n" + pollHdr.from_net_addr;
		if (gSlyVoteCfg.showAvatars && avatarKey !== shownAvatar)
		{
			shownAvatar = avatarKey;
			ripUIDrawAvatar(pPen, avatar, pollHdr);
		}
	};
	win.onPaint = function(pPen) {
		header.reset();
		shownAvatar = null;
		drawHeader(pPen);
		list.paint(pPen);
	};
	var buttons = [
		{ id: "first", label: "", icon: "first", w: 26, key: gReaderKeys.goToFirst },
		{ id: "previous", label: "", icon: "previous", w: 26, key: KEY_LEFT },
		{ id: "next", label: "", icon: "next", w: 26, key: KEY_RIGHT },
		{ id: "last", label: "", icon: "last", w: 26, key: gReaderKeys.goToLast },
		{ id: "goTo", label: "Go To", w: 54 },
		{ id: "vote", label: "Vote", w: 52, key: gReaderKeys.vote },
		{ id: "closePoll", label: "Close Poll", w: 94, key: gReaderKeys.close }
	];
	if (PollDeleteAllowed(msgbase, pSubBoardCode))
		buttons.push({ id: "delete", label: "Delete", w: 62, key: KEY_DEL });
	if (canValidate)
		buttons.push({ id: "validate", label: "Approve", w: 70, key: gReaderKeys.validateMsg });
	buttons.push({ id: "help", label: "Help", w: 46, key: "?" }, { id: "close", label: "Done", w: 52, key: gReaderKeys.quit });
	win.addButtons(buttons, -1);

	var loadRows = function() {
		rows = ripUIResultRows(msgbase, pollHdrs[pollIdx], pSubBoardCode, allHdrs, BODY_COLS);
	};
	// Shows another poll, or the same one if its information changed
	var showPoll = function(pIndex) {
		pollIdx = pIndex;
		loadRows();
		list.top = 0;
		if (!ripUIInputWaiting())
		{
			drawHeader(gRIPUI.pen);
			list.update();
		}
		isDrawn = !ripUIInputWaiting();
	};
	var isDrawn = true;
	loadRows();
	win.open();
	var continueOn = true;
	while (continueOn)
	{
		gUserSettings.lastRead[pSubBoardCode] = pollHdrs[pollIdx].number;
		if (!isDrawn && !ripUIInputWaiting())
			showPoll(pollIdx);
		var event = win.getEvent(false);
		var action = "";
		if (event.type === "button")
			action = event.id;
		else if (list.handle(event, false) === "" && event.type === "key")
		{
			var key = event.key.toUpperCase();
			for (var i = 0; i < buttons.length; ++i)
			{
				if (buttons[i].key === key)
					action = buttons[i].id;
			}
			if (/^[0-9]$/.test(key))
				action = "goTo";
			else if (key === KEY_ABORT)
				action = "close";
		}
		switch (action)
		{
			case "first":
				if (pollIdx > 0)
					showPoll(0);
				break;
			case "previous":
				if (pollIdx > 0)
					showPoll(pollIdx - 1);
				break;
			case "next":
				if (pollIdx < pollHdrs.length - 1)
					showPoll(pollIdx + 1);
				break;
			case "last":
				if (pollIdx < pollHdrs.length - 1)
					showPoll(pollHdrs.length - 1);
				break;
			case "goTo":
				var numText = ripUIInput({
					title: "Go To Poll", prompt: format("Poll number (1-%d):", pollHdrs.length), icon: "results",
					value: event.type === "key" ? event.key : "", maxLen: String(pollHdrs.length).length, keys: /[0-9]/
				});
				var num = (numText === null ? 0 : parseInt(numText, 10));
				if (num >= 1 && num <= pollHdrs.length)
				{
					if (num - 1 !== pollIdx)
						showPoll(num - 1);
				}
				else if (numText !== null && numText.length > 0)
					ripUIShowMessage("There is no poll number " + num + ".", "info");
				break;
			case "vote":
				if (ripUIVoteOnPoll(pSubBoardCode, msgbase, pollHdrs[pollIdx].number, "", false, null).voted)
				{
					// Get the header again, which has the number of votes
					allHdrs = msgbase.get_all_msg_headers(true);
					if (allHdrs[pollHdrs[pollIdx].number])
						pollHdrs[pollIdx] = allHdrs[pollHdrs[pollIdx].number];
					showPoll(pollIdx);
				}
				break;
			case "closePoll":
				if ((pollHdrs[pollIdx].auxattr & POLL_CLOSED) !== 0)
					ripUIShowMessage("This poll is already closed.", "info");
				else if (!PollIsFromUser(pollHdrs[pollIdx]))
					ripUIShowMessage("Can't close this poll because it's not yours.");
				else if (ripUIConfirm("Close Poll", "Close this poll, so that nobody else can vote on it?"))
				{
					if (closePollWithOpenMsgbase(msgbase, pollHdrs[pollIdx].number))
					{
						pollHdrs[pollIdx].auxattr |= POLL_CLOSED;
						gSubBoardPollCountObj = CountPollsInSubBoard(pSubBoardCode);
						showPoll(pollIdx);
						ripUIShowBriefly("This poll was successfully closed.", "info");
					}
					else
						ripUIShowMessage("Failed to close this poll!");
				}
				break;
			case "delete":
				if (!UserCanDeletePoll(msgbase, pSubBoardCode, pollHdrs[pollIdx]))
				{
					ripUIShowMessage("Can't delete this poll because it's not yours.");
					break;
				}
				if (!ripUIConfirm("Delete Poll", "Delete this poll, and all of the votes for it?"))
					break;
				var deleteRetObj = DeleteMessage(msgbase, pollHdrs[pollIdx].number, pSubBoardCode);
				if (!deleteRetObj.messageDeleted)
				{
					ripUIShowMessage("The message was not deleted.");
					break;
				}
				if (!deleteRetObj.allVoteMsgsDeleted)
					ripUIShowMessage("Not all vote result messages were deleted.");
				pollHdrs.splice(pollIdx, 1);
				gSubBoardPollCountObj = CountPollsInSubBoard(pSubBoardCode);
				if (pollHdrs.length > 0)
					showPoll(Math.min(pollIdx, pollHdrs.length - 1));
				else
				{
					delete gRIPUI.subBoardHasPolls[pSubBoardCode];
					ripUIShowMessage("There are no more polls.", "info");
					continueOn = false;
				}
				break;
			case "validate":
				if (ValidateMsg(msgbase, pSubBoardCode, pollHdrs[pollIdx].number))
				{
					pollHdrs[pollIdx].attr |= MSG_VALIDATED;
					showPoll(pollIdx);
					ripUIShowBriefly("Message was validated successfully.", "info");
				}
				else
					ripUIShowMessage("Message validation failed!");
				break;
			case "help":
				ripUIShowResultsHelp(msgbase, pSubBoardCode);
				break;
			case "close":
				continueOn = false;
				break;
		}
	}
	msgbase.close();
	win.close();
	return MAIN_MENU;
}

// Draws the avatar of the person who posted a poll, or a generic picture if there isn't one
//
// Parameters:
//  pPen: A RIPUIPen
//  pGrid: The RIPUIGrid for the avatar
//  pMsgHdr: The header of the poll
function ripUIDrawAvatar(pPen, pGrid, pMsgHdr)
{
	var x1 = pGrid.x + pGrid.cols * 8;
	var y1 = pGrid.y + pGrid.rows * pGrid.rowH;
	var data = "";
	try
	{
		var avatarObj = gAvatar.read(pMsgHdr.from_ext, pMsgHdr.from, pMsgHdr.from_net_addr, pMsgHdr.from_ext);
		if (gAvatar.is_enabled(avatarObj))
			data = base64_decode(avatarObj.data);
	}
	catch (error)
	{
		data = "";
	}
	if (typeof(data) !== "string" || data.length < pGrid.cols * pGrid.rows * 2)
	{
		ripUIDrawField(pPen, RIPUI_SKY, pGrid.x - 1, pGrid.y - 1, x1, y1);
		ripUIIcon(pPen, "person", pGrid.x + 15, pGrid.y + 6, 50);
		return;
	}
	ripUIDrawField(pPen, RIPUI_BLACK, pGrid.x - 1, pGrid.y - 1, x1, y1);
	pGrid.reset();
	for (var row = 0; row < pGrid.rows; ++row)
	{
		var chars = "";
		var attrs = "";
		for (var col = 0; col < pGrid.cols; ++col)
		{
			var pos = (row * pGrid.cols + col) * 2;
			var ch = data.charAt(pos);
			// The characters from 1 to 31 are symbols
			if (/[\x00\xff]/.test(ch))
				ch = " ";
			else if (/[\x01-\x1f\x7f]/.test(ch))
				ch = String.fromCharCode(RIPUI_SYMBOL_BASE + ch.charCodeAt(0));
			var attr = data.charCodeAt(pos + 1) & 0x7f; // Without blinking
			// Light magenta is used for amber here
			if ((attr & 0x0f) === RIPUI_AMBER)
				attr = (attr & 0x70) | RIPUI_MAGENTA;
			chars += ch;
			attrs += String.fromCharCode(attr);
		}
		pGrid.setRow(pPen, row, chars, attrs);
	}
}

// Makes a row with a bar for the number of votes
//
// Parameters:
//  pFraction: The length of the bar, from 0 to 1
//  pColor: The color of the bar
//  pIndent: The number of columns to the left of it
//  pBarCols: The number of columns for a full bar
//  pCols: The number of columns in the row
//
// Return value: A row (see ripUIRow())
function ripUIBarRow(pFraction, pColor, pIndent, pBarCols, pCols)
{
	var filled = Math.round(pFraction * pBarCols);
	if (pFraction > 0 && filled === 0)
		filled = 1;
	// CP437 223 is the upper half of a block
	return ripUIRow([strRepeat(" ", pIndent), RIPUI_BLACK, strRepeat("\xdf", filled), pColor, strRepeat("\xdf", pBarCols - filled), RIPUI_GRAY], pCols);
}

// Makes the rows of text with the results of a poll
//
// Parameters:
//  pMsgbase: The open MsgBase object
//  pPollHdr: The header of the poll
//  pSubBoardCode: The internal code of the sub-board
//  pAllHdrs: The headers of all of the messages in the sub-board, including votes
//  pCols: The number of columns
//
// Return value: An array of rows (see ripUIRow())
function ripUIResultRows(pMsgbase, pPollHdr, pSubBoardCode, pAllHdrs, pCols)
{
	var rows = [];
	var addLines = function(pText, pColor, pIndent) {
		var lines = ripUIWrap(pText, pCols - pIndent);
		for (var i = 0; i < lines.length; ++i)
			rows.push(ripUIRow([strRepeat(" ", pIndent) + lines[i], pColor], pCols));
	};
	var addBlank = function() { rows.push(ripUIRow([], pCols)); };

	// For the sysop, show whether the poll has to be validated
	if (user.is_sysop && msg_area.sub[pSubBoardCode].is_moderated && (pPollHdr.attr & MSG_VALIDATED) === 0)
	{
		addLines("This is an unvalidated message in a moderated area.  Press " + gReaderKeys.validateMsg + " to validate it.", RIPUI_RED, 0);
		addBlank();
	}
	var comments = GetPollTextAndOpts(pPollHdr).commentLines;
	for (var i = 0; i < comments.length; ++i)
		addLines(ripUIMsgText(comments[i]), RIPUI_BLACK, 0);
	if (comments.length > 0)
		addBlank();

	// The answers
	var userVotes = 0;
	if (typeof(pMsgbase.how_user_voted) === "function")
		userVotes = pMsgbase.how_user_voted(pPollHdr.number, (pMsgbase.cfg.settings & SUB_NAME) === SUB_NAME ? user.name : user.alias);
	var answers = GetPollAnswersWithVotes(pPollHdr);
	var totalVotes = 0;
	var mostVotes = 0;
	for (var i = 0; i < answers.length; ++i)
	{
		totalVotes += answers[i].numVotes;
		mostVotes = Math.max(mostVotes, answers[i].numVotes);
	}
	var hiddenReason = GetPollResultsHiddenReason(pPollHdr, pSubBoardCode, pMsgbase);
	var COUNT_COLS = 19; // For the number of votes & percentage
	for (var i = 0; i < answers.length; ++i)
	{
		var fraction = (totalVotes > 0 ? answers[i].numVotes / totalVotes : 0);
		var userChoseIt = ((userVotes & (1 << i)) !== 0);
		var lines = ripUIWrap(ripUIMsgText(answers[i].answerText), pCols - COUNT_COLS - 7);
		for (var lineIdx = 0; lineIdx < lines.length; ++lineIdx)
		{
			var isFirst = (lineIdx === 0);
			rows.push(ripUIRow([
				isFirst && userChoseIt ? RIPUI_CHECK_MARK : " ", RIPUI_GREEN,
				isFirst ? format("%3d. ", i + 1) : "     ", RIPUI_DKGRAY,
				ripUIPad(lines[lineIdx], pCols - COUNT_COLS - 6), RIPUI_BLACK,
				isFirst && hiddenReason.length === 0 ? format("%5d  %6.2f%%", answers[i].numVotes, fraction * 100) : "", answers[i].numVotes > 0 ? RIPUI_BLUE : RIPUI_DKGRAY
			], pCols));
		}
		if (hiddenReason.length > 0)
			continue;
		var isWinning = (mostVotes > 0 && answers[i].numVotes === mostVotes);
		rows.push(ripUIBarRow(fraction, isWinning ? RIPUI_BLUE : RIPUI_SKY, 6, pCols - 12, pCols));
	}
	addBlank();
	var numVoters = (pPollHdr.total_votes > 0 ? pPollHdr.total_votes : 0);
	rows.push(ripUIRow(["Number of people who voted: ", RIPUI_DKGRAY, String(numVoters), RIPUI_BLACK,
	                    userVotes > 0 ? "    " + RIPUI_CHECK_MARK : "", RIPUI_GREEN, userVotes > 0 ? " = Your vote" : "", RIPUI_DKGRAY], pCols));
	if (hiddenReason.length > 0)
		addLines(hiddenReason, RIPUI_BLUE, 0);

	if ((pPollHdr.auxattr & POLL_CLOSED) === POLL_CLOSED)
		addLines("This poll is closed for voting.", RIPUI_RED, 0);
	else if (userVotes === 0 && (msg_area.sub[pSubBoardCode].settings & SUB_NOVOTING) === 0 && (user.security.restrictions & UFLAG_V) === 0)
		addLines("To vote in this poll, press " + gReaderKeys.vote + " or click Vote.", RIPUI_GREEN, 0);

	// If the user created this poll, then show who voted on it
	if (PollIsFromUser(pPollHdr))
	{
		var haveVotes = false;
		for (var prop in pAllHdrs)
		{
			if (!IsVoteForPoll(pAllHdrs[prop], pPollHdr))
				continue;
			if (!haveVotes)
			{
				addBlank();
				addLines("People who voted in your poll:", RIPUI_BLUE, 0);
				haveVotes = true;
			}
			var voteDate = strftime("%a %b %d %Y %H:%M:%S", MsgWrittenTimeToLocalBBSTime(pAllHdrs[prop]));
			rows.push(ripUIRow([ripUIMsgText(pAllHdrs[prop].from), RIPUI_BLACK, "  " + voteDate, RIPUI_DKGRAY], pCols));
			for (var i = 0; i < answers.length; ++i)
			{
				if ((pAllHdrs[prop].votes & (1 << i)) !== 0)
					addLines("- " + ripUIMsgText(answers[i].answerText), RIPUI_BLUE, 3);
			}
		}
	}
	return rows;
}

// Shows the help for viewing poll results
//
// Parameters:
//  pMsgbase: The open MsgBase object
//  pSubBoardCode: The internal code of the sub-board
function ripUIShowResultsHelp(pMsgbase, pSubBoardCode)
{
	var COLS = 60;
	var keys = [
		["Up/down arrow", "Scroll the text up/down"],
		["PageUp/PageDown", "Scroll the text up/down a page"],
		["HOME", "Go to the top of the text"],
		["END", "Go to the bottom of the text"],
		["Left/right arrow", "Go to the previous/next poll"],
		[gReaderKeys.goToFirst, "Go to the first poll"],
		[gReaderKeys.goToLast, "Go to the last poll"],
		["0-9", "Go to a poll by its number"],
		[gReaderKeys.vote, "Vote on the poll"],
		[gReaderKeys.close, "Close the poll to voting (if it's yours)"]
	];
	if (user.is_sysop)
		keys.push(["DEL", "Delete the current poll"]);
	else if (PollDeleteAllowed(pMsgbase, pSubBoardCode))
		keys.push(["DEL", "Delete the current poll (if it's yours)"]);
	if (user.is_sysop && msg_area.sub[pSubBoardCode].is_moderated)
		keys.push([gReaderKeys.validateMsg, "Validate (approve) the poll"]);
	keys.push([gReaderKeys.quit + " or ESC", "Quit out of viewing poll results"]);
	var rows = [
		ripUIRow(["SlyVote", RIPUI_BLUE, "  Version " + SLYVOTE_VERSION + " (" + SLYVOTE_DATE + ")", RIPUI_DKGRAY], COLS),
		ripUIRow([], COLS),
		ripUIRow(["Currently viewing results in area", RIPUI_BLACK], COLS),
		ripUIRow([ripUIMsgText(msg_area.sub[pSubBoardCode].grp_name) + " - " + ripUIMsgText(msg_area.sub[pSubBoardCode].name), RIPUI_BLUE], COLS),
		ripUIRow([], COLS)
	];
	for (var i = 0; i < keys.length; ++i)
		rows.push(ripUIRow([ripUIPad(keys[i][0], 19), RIPUI_BLUE, keys[i][1], RIPUI_BLACK], COLS));
	rows.push(ripUIRow([], COLS), ripUIRow(["You can also use the buttons and the scrollbar.", RIPUI_DKGRAY], COLS));
	ripUIShowText("Help", rows, COLS);
}

// Lets the user view poll stats for a sub-board.
//
// Parameters:
//  pSubBoardCode: The internal code of the sub-board to view stats for
function ViewStats_RIP(pSubBoardCode)
{
	var pollInfo = GetPollHdrs(pSubBoardCode, false, false);
	if (pollInfo.errorMsg.length > 0 || pollInfo.msgHdrs.length === 0)
	{
		ripUIShowMessage(pollInfo.errorMsg.length > 0 ? pollInfo.errorMsg : "There are no polls in this area.", "info");
		return;
	}
	var polls = pollInfo.msgHdrs;
	SortPollsByNumVotes(polls);
	var COLS = 74;
	var sub = msg_area.sub[pSubBoardCode];
	var mostVotes = Math.max(1, polls[0].total_votes);
	var hiddenReasons = GetPollResultsHiddenReasons(polls, pSubBoardCode);
	var rows = [
		ripUIRow(["Sub-board: ", RIPUI_DKGRAY, ripUIMsgText(sub.grp_name) + " - " + ripUIMsgText(sub.name), RIPUI_BLUE], COLS),
		ripUIRow(["Polls ranked by number of votes (highest to lowest):", RIPUI_BLACK], COLS),
		ripUIRow([], COLS)
	];
	for (var i = 0; i < polls.length; ++i)
	{
		var subjectLines = ripUIWrap(ripUIMsgText(polls[i].subject), COLS - 5);
		for (var lineIdx = 0; lineIdx < subjectLines.length; ++lineIdx)
			rows.push(ripUIRow([lineIdx === 0 ? format("%3d. ", i + 1) : "     ", RIPUI_DKGRAY, subjectLines[lineIdx], RIPUI_BLUE], COLS));
		rows.push(ripUIRow(["     By ", RIPUI_DKGRAY, ripUIMsgText(polls[i].from), RIPUI_BLACK, ", " + polls[i].date, RIPUI_DKGRAY], COLS));
		var numVotes = (polls[i].total_votes > 0 ? polls[i].total_votes : 0);
		rows.push(ripUIRow(["     Number of votes: ", RIPUI_DKGRAY, String(numVotes), RIPUI_BLACK,
		                    (polls[i].auxattr & POLL_CLOSED) === POLL_CLOSED ? "   This poll is closed for voting." : "", RIPUI_RED], COLS));
		rows.push(ripUIBarRow(numVotes / mostVotes, RIPUI_SKY, 5, 60, COLS));
		if (hiddenReasons[i].length > 0)
			rows.push(ripUIRow(["     " + hiddenReasons[i], RIPUI_DKGRAY], COLS));
		var topAnswers = (hiddenReasons[i].length > 0 ? [] : GetTopPollAnswers(polls[i]));
		if (topAnswers.length > 0)
			rows.push(ripUIRow(["     Option(s) with highest number of votes:", RIPUI_DKGRAY], COLS));
		for (var answerIdx = 0; answerIdx < topAnswers.length; ++answerIdx)
		{
			rows.push(ripUIRow(["       " + ripUIShorten(ripUIMsgText(topAnswers[answerIdx].answerText), COLS - 15), RIPUI_BLACK,
			                    ": " + topAnswers[answerIdx].numVotes, RIPUI_BLUE], COLS));
		}
		rows.push(ripUIRow([], COLS));
	}
	ripUIShowText("Poll Stats", rows, COLS);
}
