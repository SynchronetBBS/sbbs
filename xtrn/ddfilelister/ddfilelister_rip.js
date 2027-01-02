/* This contains the RIP user interface for Digital Distortion File Lister, for terminals
 * that support RIPscrip graphics (such as SyncTERM in RIP mode).  The look is inspired by
 * BeOS and Haiku: Yellow window tabs, beveled gray controls, and a blue desktop.
 *
 * This file is only loaded by ddfilelister.js, when the user's terminal supports RIP.  It
 * has the user interface; finding, moving, editing, and removing files is done by the
 * functions in ddfilelister.js, which are also used for the other user interfaces.
 *
 * How the drawing works:
 *  - Text areas (lists, text fields, descriptions) are RIPUIGrid objects.  A grid
 *    remembers which character is in each cell on the screen, so when its text
 *    changes, only the cells that are different are sent.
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
 * The general parts of this file (the pen, grid, windows, lists, and text fields) are the
 * same as in the RIP interfaces of SlyEdit and SlyVote.
 */

"use strict";

require("sbbsdefs.js", "K_NOCRLF");
require("key_defs.js", "KEY_UP");
require("text.js", "AreYouThere");
require("rip_lib.js", "RIPWindow");
require("rip_scrollbar.js", "RIPScrollbar");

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
var RIPUI_MIN_Y       = 18;  // Windows don't cover the Deskbar or the tab of the main window
var RIPUI_MAX_Y       = 347; // The bottom of a window, not including its shadow

// What the mouse fields send first.  This isn't used by anything else in the file lister.
var RIPUI_CLICK_PREFIX = "\x1f"; // Ctrl-_

// The input mode for windows
var RIPUI_KEY_MODE = K_NOCRLF|K_NOSPIN|K_NOECHO;

var RIPUI_BACKSPACE = "\x08";

// The state of the RIP user interface
var gRIPUI = {
	active: false,           // Whether the RIP screen is displayed now
	needPaint: true,         // Whether everything has to be drawn
	pen: null,               // The RIPUIPen that is used for everything
	main: null,              // The main window (see ripUICreateMainWindow())
	windows: [],             // The open windows, with the top one last
	lateDraws: [],           // Controls that have to be drawn when there is no more input waiting (see ripUIDrawControl())
	cursorRow: -1,           // Where the last RIP commands left the text cursor
	cursorColumn: -1,
	aborted: false,          // Whether the user pressed Ctrl-C
	shownTray: "",           // The time that is displayed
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
	this.blankChars = charStr(" ", this.cols);
	this.blankAttrs = charStr(String.fromCharCode(pBackColor * 16), this.cols);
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
	this.setRow(pPen, pRow, ripUIPad(pText, this.cols), charStr(String.fromCharCode(pAttr), this.cols));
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
	shown.c = shown.c.substring(0, start) + charStr("\0", end - start + 1) + shown.c.substring(end + 1);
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
	return text + charStr(" ", pWidth - text.length);
}

// Makes text that can be displayed: Removes attribute codes & replaces control characters
// with spaces.  Text from file information should be converted with ripUIMsgText() first.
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

// Converts text that can be CP437 or UTF-8 to CP437
//
// Parameters:
//  pText: The text
//
// Return value: The CP437 text
function ripUIToCP437(pText)
{
	if (typeof(pText) !== "string")
		return "";
	// The text is either all UTF-8 or all CP437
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
	return text;
}

// Converts text from a file's information or the BBS configuration, which can be CP437 or UTF-8,
// to text that can be displayed
//
// Parameters:
//  pText: The text
//
// Return value: The CP437 text, without attribute codes & control characters
function ripUIMsgText(pText)
{
	return ripUIPlainText(ripUIToCP437(pText));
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
		attrs += charStr(String.fromCharCode(pParts[i+1] + back), text.length);
	}
	return {
		c: chars + charStr(" ", pCols - chars.length),
		a: attrs + charStr(String.fromCharCode(RIPUI_BLACK + back), pCols - attrs.length)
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
	info: function(g)
	{
		g.ball(RIPUI_BLUE, RIPUI_SKY);
		g.bar(RIPUI_WHITE, 14, 7, 17, 10);
		g.bar(RIPUI_WHITE, 12, 13, 17, 14);
		g.bar(RIPUI_WHITE, 14, 14, 17, 22);
		g.bar(RIPUI_WHITE, 12, 22, 19, 23);
	},
	view: function(g)
	{
		// A magnifying glass on a page
		g.page();
		g.line(RIPUI_SKY, 9, 8, 16, 8);
		g.line(RIPUI_SKY, 9, 25, 15, 25);
		g.poly(RIPUI_BROWN, [20,20, 23,18, 31,27, 28,30]);
		g.oval(RIPUI_DKGRAY, true, 16, 15, 8, 8);
		g.oval(RIPUI_LTCYAN, false, 16, 15, 5, 5);
	},
	batch: function(g)
	{
		// Pages on top of each other, with a plus sign
		g.box(RIPUI_GRAY, 9, 1, 26, 19);
		g.box(RIPUI_WHITE, 5, 5, 22, 24);
		g.box(RIPUI_WHITE, 1, 9, 18, 29);
		g.line(RIPUI_SKY, 4, 13, 15, 13);
		g.line(RIPUI_SKY, 4, 17, 12, 17);
		g.poly(RIPUI_LTGREEN, [20,15, 25,15, 25,20, 30,20, 30,25, 25,25, 25,30, 20,30, 20,25, 15,25, 15,20, 20,20]);
	},
	download: function(g)
	{
		// An arrow to a drive
		g.poly(RIPUI_GRAY, [5,18, 26,18, 31,24, 0,24]);
		g.box(RIPUI_GRAY, 0, 24, 31, 30);
		g.bar(RIPUI_LTGREEN, 25, 26, 28, 27);
		g.poly(RIPUI_AMBER, [12,1, 19,1, 19,11, 25,11, 16,21, 6,11, 12,11]);
	},
	edit: function(g)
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
	move: function(g)
	{
		// An arrow into a folder
		g.poly(RIPUI_AMBER, [8,6, 17,6, 20,9, 31,9, 31,27, 8,27]);
		g.poly(RIPUI_YELLOW, [8,13, 31,13, 31,27, 8,27]);
		g.poly(RIPUI_LTGREEN, [0,16, 11,16, 11,11, 21,20, 11,29, 11,24, 0,24]);
	},
	remove: function(g)
	{
		// A trash can
		g.box(RIPUI_GRAY, 12, 1, 19, 5);
		g.poly(RIPUI_GRAY, [6,9, 25,9, 23,30, 8,30]);
		g.line(RIPUI_DKGRAY, 12, 12, 13, 27);
		g.line(RIPUI_DKGRAY, 16, 12, 16, 27);
		g.line(RIPUI_DKGRAY, 20, 12, 19, 27);
		g.line(RIPUI_WHITE, 9, 12, 10, 27);
		g.box(RIPUI_GRAY, 3, 5, 28, 9);
	},
	descriptions: function(g)
	{
		// A list beside text
		g.box(RIPUI_WHITE, 1, 3, 30, 28);
		g.bar(RIPUI_BLUE, 2, 4, 29, 7);
		g.bar(RIPUI_GRAY, 2, 8, 11, 27);
		g.line(RIPUI_BLACK, 12, 8, 12, 27);
		for (var y = 11; y <= 23; y += 4)
		{
			g.line(RIPUI_DKGRAY, 4, y, 9, y);
			g.line(RIPUI_BLUE, 15, y, (y % 8 === 3 ? 27 : 23), y);
		}
	},
	folder: function(g)
	{
		g.poly(RIPUI_AMBER, [2,6, 11,6, 14,9, 28,9, 28,27, 2,27]);
		g.poly(RIPUI_YELLOW, [6,13, 31,13, 28,27, 2,27]);
	},
	search: function(g)
	{
		g.poly(RIPUI_AMBER, [1,5, 10,5, 13,8, 26,8, 26,25, 1,25]);
		g.poly(RIPUI_BROWN, [22,23, 25,21, 31,28, 29,31]);
		g.oval(RIPUI_DKGRAY, true, 19, 18, 8, 8);
		g.oval(RIPUI_LTCYAN, false, 19, 18, 5, 5);
	},
	file: function(g)
	{
		g.page();
		g.line(RIPUI_SKY, 9, 7, 16, 7);
		for (var y = 11; y <= 25; y += 4)
			g.line(RIPUI_SKY, 9, y, (y === 23 ? 17 : 22), y);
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
	help: function(g)
	{
		g.ball(RIPUI_GREEN, RIPUI_LTGREEN);
		g.poly(RIPUI_WHITE, [9,10, 12,6, 18,6, 21,9, 21,13, 17,16, 17,19, 13,19, 13,14, 17,12, 17,10, 13,10, 12,12]);
		g.box(RIPUI_WHITE, 13, 21, 17, 25);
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
	var main = gRIPUI.main;
	this.coverTab(main.x0, main.y0, main.bodyY, ripUITabRight(main.x0, main.title));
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
			if (check.length > 0)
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
// Draws a part of the list that was covered by something else
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The corners of the part that was covered
RIPUIList.prototype.uncover = function(pPen, pX0, pY0, pX1, pY1)
{
	var x1 = this.x + this.w - 1;
	var y1 = this.y + this.h - 1;
	if (pY0 > y1 || pY1 < this.y || pX0 > x1 + RIPUI_SCROLLBAR_W || pX1 < this.x)
		return;
	// If all of it was covered, then draw it normally
	if (pX0 <= this.x && pY0 <= this.y && pX1 >= x1 && pY1 >= y1)
	{
		this.paint(pPen);
		return;
	}
	if (pX0 <= x1)
	{
		pPen.bar(RIPUI_WHITE, Math.max(pX0, this.x), Math.max(pY0, this.y), Math.min(pX1, x1), Math.min(pY1, y1));
		ripUIDrawField(pPen, -1, this.x, this.y, x1, y1);
		for (var row = 0; row < this.grid.rows; ++row)
		{
			var rowY = this.grid.y + row * this.grid.rowH;
			if (pX0 < this.textX && pY0 <= rowY + this.grid.rowH - 1 && pY1 >= rowY)
				this.shownChecks[row] = "";
		}
		this.grid.uncover(pPen, pX0, pY0, pX1, pY1);
		this.adjust();
		this.drawRows(pPen);
	}
	ripUIDrawScrollbar(pPen, this.scrollbar, this.count(), this.grid.rows, this.top, pX1 > x1);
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
		var attrs = charStr(String.fromCharCode(attr), text.length) + charStr(String.fromCharCode(RIPUI_ATTR_PAGE), this.grid.cols - text.length);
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
				else if (key.length !== 1 || /[\x00-\x1f\x7f]/.test(key))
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

// Starts using the RIP interface.  This is called once, when the file list has been loaded.
function startRIPInterface()
{
	gRIPUI.pen = new RIPUIPen();
	gRIPUI.oldCtrlKeyPassthru = console.ctrlkey_passthru;
	// Have these keys do nothing, rather than displaying text on top of the graphics
	console.ctrlkey_passthru = "+ACGKLOPQRTUVWXYZ_";
	js.on_exit("stopRIPInterface()");

	// When the user hasn't done anything for a while, Synchronet displays the AreYouThere text &
	// waits for a key.  Display a message in a window instead.
	Object.defineProperty(js.global, "DDFileLister_areYouThereProp", {
		configurable: true,
		get: function() {
			bbs.replace_text(AreYouThere, "");
			if (!gRIPUI.active)
				return "";
			console.beep();
			var notice = ripUIOpenNotice(ripUIMsgText(user.alias) + ", are you really there?", "warning");
			mswait(gErrorMsgWaitMS);
			notice.close();
			bbs.replace_text(AreYouThere, "@JS:DDFileLister_areYouThereProp@");
			// The Enter key is so that Synchronet won't be waiting for a key.  After that, Synchronet
			// clears the line with the text cursor, so the screen needs to be displayed again.
			console.ungetstr(KEY_ENTER + RIPUI_CLICK_PREFIX + "R");
			return "";
		}
	});
	bbs.replace_text(AreYouThere, "@JS:DDFileLister_areYouThereProp@");
}

// Stops using the RIP interface.  This does nothing if that was done already.
function stopRIPInterface()
{
	if (gRIPUI.pen === null)
		return;
	leaveRIPScreen();
	gRIPUI.pen = null;
	console.ctrlkey_passthru = gRIPUI.oldCtrlKeyPassthru;
	bbs.revert_text(AreYouThere);
	delete js.global.DDFileLister_areYouThereProp;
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
	// When there is a custom header, the time isn't displayed
	if (gRIPUI.main.customHeader !== null)
		return "";
	var timeStr = strftime("%I:%M%p", time()).replace("AM", "a").replace("PM", "p");
	return format("%4dm left  %s", Math.floor(bbs.time_left / 60), timeStr);
}

// Draws the time at the upper-right of the screen
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawTrayText(pPen)
{
	gRIPUI.shownTray = ripUITrayText();
	if (gRIPUI.shownTray.length === 0)
		return;
	pPen.bar(RIPUI_GRAY, 483, 3, 635, 12);
	pPen.text(RIPUI_BLACK, 488, 4, gRIPUI.shownTray);
}

// Creates the main window, based on whether extended descriptions are enabled and whether
// there is a custom header.
//
// Return value: An object with the following properties:
//               title, x0, y0, bodyY, x1, y1: The title & position of the window
//               customHeader: For a custom header above the window, an object with height & paint(pPen), or null
//               banner: The position of the banner (x0, y0, x1, y1), or null if there isn't one
//               buttons, focus: The buttons, and the index of the one with the keyboard focus
//               list: The RIPUIList for the files
//               nameCols, descCols: The width of the name & description columns
//               pane: The RIPUIGrid for the extended description, or null if it's not displayed
//               info: The RIPUIGrid for the information about the file below the list
//               scrollbar: The scrollbar of the list
function ripUICreateMainWindow()
{
	var main = { x0: 1, x1: 636, y1: 346, focus: 0, banner: null, pane: null, scrollbar: null, shownBanner: "" };
	main.title = "DD File Lister " + LISTER_VERSION;
	main.customHeader = ripUICreateCustomHeader();
	main.y0 = (main.customHeader !== null ? main.customHeader.height : 0);
	main.bodyY = main.y0 + RIPUI_TAB_H;
	var y = main.bodyY + 2;
	if (main.customHeader === null && (gListBehavior & FL_NO_HDR) !== FL_NO_HDR)
	{
		main.banner = { x0: main.x0 + 2, y0: y, x1: main.x1 - 2, y1: y + 31 };
		y = main.banner.y1 + 1;
	}
	main.buttons = ripUICreateToolbar(main, y + 2);
	y += 2 + main.buttons[0].h + 2;
	main.headingY = y;

	// The list, and the extended description beside it
	var ROW_H = 11;
	var PANE_COLS = 45; // The width of a FILE_ID.DIZ file
	var bottom = main.y1 - 33;
	var listY = main.headingY + 12;
	var rows = Math.floor((bottom - listY - 3) / ROW_H);
	var listCols = 73;
	if (extendedDescEnabled())
		listCols = 27;
	main.list = new RIPUIList(main, main.x0 + 4, listY, listCols, rows, ROW_H, true);
	if (extendedDescEnabled())
	{
		var paneX = main.list.x + main.list.w + RIPUI_SCROLLBAR_W + 4;
		main.pane = new RIPUIGrid(paneX + 4, listY + 2, PANE_COLS, Math.floor((main.list.h - 4) / 10), 10, RIPUI_WHITE);
		main.paneBox = { x0: paneX, y0: listY, x1: paneX + PANE_COLS * 8 + 7, y1: listY + main.list.h - 1 };
		main.nameCols = listCols - 8;
		main.descCols = 0;
	}
	else
	{
		// The name column is as wide as the longest name, if there is room
		var longest = 0;
		for (var i = 0; i < gFileList.length; ++i)
			longest = Math.max(longest, gFileList[i].name.length);
		main.nameCols = Math.max(12, Math.min(longest, 26));
		main.descCols = listCols - main.nameCols - 10;
	}
	main.list.count = function() { return gFileList.length; };
	main.list.item = ripUIFileRow;

	main.info = new RIPUIGrid(main.x0 + 8, main.y1 - 26, 77, 2, 11, RIPUI_GRAY);
	// For ripUIDrawControl(): What depends on which file is selected
	main.details = { update: function() {
		ripUIDrawDetails(gRIPUI.pen);
		gRIPUI.pen.flush();
	}};
	return main;
}

// Creates the buttons of the main window
//
// Parameters:
//  pMain: The main window
//  pY: The Y coordinate of the buttons
//
// Return value: An array of objects with the properties x, y, w, h, action (an action code), label, icon,
//               key (the key for it), and underline (the index of the letter to underline, or -1)
function ripUICreateToolbar(pMain, pY)
{
	var buttons = [
		{ action: FILE_VIEW_INFO, label: "Info", icon: "info", key: "I" },
		{ action: FILE_VIEW, label: "View", icon: "view", key: "V" },
		{ action: FILE_ADD_TO_BATCH_DL, label: "Batch", icon: "batch", key: "B" },
		{ action: FILE_DOWNLOAD_SINGLE, label: "Download", icon: "download", key: "D" },
		{ action: FILE_EDIT, label: "Edit", icon: "edit", key: "E" }
	];
	if (user.is_sysop)
	{
		buttons.push({ action: FILE_MOVE, label: "Move", icon: "move", key: "M" });
		buttons.push({ action: FILE_DELETE, label: "Delete", icon: "remove", key: KEY_DEL });
	}
	if (userCanEnableExtendedDescriptions())
		buttons.push({ action: TOGGLE_EXTD_DESCS, label: "Ext Desc", icon: "descriptions", key: "X" });
	var firstRight = buttons.length;
	buttons.push({ action: HELP, label: "Help", icon: "help", key: "?" });
	buttons.push({ action: QUIT, label: "Quit", icon: "quit", key: "Q" });
	for (var i = 0; i < buttons.length; ++i)
	{
		buttons[i].w = Math.max(48, buttons[i].label.length * 8 + 12);
		buttons[i].h = 35;
		buttons[i].y = pY;
		buttons[i].underline = buttons[i].label.toUpperCase().indexOf(buttons[i].key);
	}
	var x = pMain.x0 + 4;
	for (var i = 0; i < firstRight; ++i)
	{
		buttons[i].x = x;
		x += buttons[i].w + 3;
	}
	// Help & Quit are at the right
	x = pMain.x1 - 3;
	for (var i = buttons.length - 1; i >= firstRight; --i)
	{
		x -= buttons[i].w;
		buttons[i].x = x;
		x -= 3;
	}
	return buttons;
}

// Draws a button of the main window
//
// Parameters:
//  pPen: A RIPUIPen
//  pButton: The button, from ripUICreateToolbar()
//  pFocused: Boolean - Whether it has the keyboard focus
function ripUIDrawToolbarButton(pPen, pButton, pFocused)
{
	var x1 = pButton.x + pButton.w - 1;
	var y1 = pButton.y + pButton.h - 1;
	pPen.bar(RIPUI_WHITE, pButton.x + 1, pButton.y + 1, x1 - 1, y1 - 1);
	pPen.bar(RIPUI_GRAY, pButton.x + 2, y1 - 2, x1 - 2, y1 - 1);
	ripUIDrawButtonEdge(pPen, pButton, pFocused);
	ripUIIcon(pPen, pButton.icon, pButton.x + Math.floor((pButton.w - 18) / 2), pButton.y + 3, 18);
	var textX = pButton.x + Math.floor((pButton.w - pButton.label.length * 8) / 2);
	var textY = pButton.y + 22;
	// The label is blue when extended descriptions are on
	var isOn = (pButton.action === TOGGLE_EXTD_DESCS && extendedDescEnabled());
	pPen.text(isOn ? RIPUI_BLUE : RIPUI_BLACK, textX, textY, pButton.label);
	if (pButton.underline >= 0)
	{
		var keyX = textX + pButton.underline * 8;
		pPen.line(RIPUI_DKGRAY, keyX, textY + 9, keyX + 6, textY + 9);
	}
}

// Creates the custom header, if there is one.  It's displayed at the top of the screen, above
// the main window.
//
// Return value: An object with height (in pixels), update() (which draws it if it changed), and paint(pPen),
//               or null if there is no custom header
function ripUICreateCustomHeader()
{
	if ((gListBehavior & FL_NO_HDR) === FL_NO_HDR)
		return null;
	var MAX_HEIGHT = 120;
	if (gCustomRIPHdrFilename.length > 0)
	{
		var fileLines = loadTextFileIntoArray(gCustomRIPHdrFilename);
		var getCommands = function() {
			// Characters in the names that are special in RIP need a backslash
			var names = ripUIHeaderNames();
			for (var prop in names)
				names[prop] = names[prop].replace(/([\\|!])/g, "\\$1");
			return ripUICommandsFromRIPLines(fileLines.map(function(pLine) { return replaceHeaderAtCodes(pLine, names); }));
		};
		return {
			height: Math.min(MAX_HEIGHT, gSettings.headerRIPHeight),
			shown: "",
			paint: function(pPen) {
				this.shown = getCommands();
				pPen.bar(RIPUI_BLACK, 0, 0, 639, this.height - 1);
				// Don't let it draw over the main window
				pPen.raw(RIPWriteMode(0) + RIPViewportNumeric(0, 0, 639, this.height - 1));
				pPen.foreign(this.shown);
				pPen.foreign(RIPWriteMode(0) + RIPViewportNumeric(0, 0, 639, 349));
			},
			update: function(pPen) {
				if (getCommands() === this.shown)
					return;
				this.paint(pPen);
				pPen.raw(ripUIMouseFields(ripUICurrentScrollbar())); // The header could have had its own
			}
		};
	}
	if (gCustomFileListHdrLines.length > 0)
	{
		var numLines = Math.min(gCustomFileListHdrLines.length, Math.floor(MAX_HEIGHT / 10));
		var grid = new RIPUIGrid(0, 1, 80, numLines, 10, RIPUI_BLACK);
		return {
			height: numLines * 10 + 3,
			paint: function(pPen) {
				pPen.bar(RIPUI_BLACK, 0, 0, 639, this.height - 1);
				grid.reset();
				this.update(pPen);
			},
			update: function(pPen) {
				var names = ripUIHeaderNames();
				var attr = RIPUI_GRAY;
				for (var i = 0; i < numLines; ++i)
				{
					var line = replaceHeaderAtCodes(gCustomFileListHdrLines[i], names);
					if (typeof(bbs.expand_atcodes) === "function")
						line = bbs.expand_atcodes(line);
					var row = ripUIAttrRow(ripUIPrepareAttrText(line), grid.cols, attr);
					attr = row.nextAttr;
					grid.setRow(pPen, i, row.c, row.a);
				}
			}
		};
	}
	return null;
}

// Gets RIP commands from the lines of a .rip file, without the ones that would affect the
// rest of the screen
//
// Parameters:
//  pLines: An array with the lines
//
// Return value: A string of RIP commands
function ripUICommandsFromRIPLines(pLines)
{
	var rip = "";
	var isContinued = false;
	for (var i = 0; i < pLines.length; ++i)
	{
		var line = pLines[i].replace(/[\r\n\x1a]+$/, "");
		if (!isContinued)
		{
			// Each RIP line starts with ! (or a control character) and then a command
			if (!/^[!\x01\x02]?\|/.test(line))
				continue;
			line = line.substr(line.indexOf("|"));
		}
		// A backslash at the end means that the next line is a part of this one
		isContinued = (/\\+$/.test(line) && /\\+$/.exec(line)[0].length % 2 === 1);
		rip += (isContinued ? line.substr(0, line.length - 1) : line);
	}
	// Remove the commands for resetting the screen, erasing, the text window, the viewport,
	// removing mouse fields, and the end of the scene
	return rip.replace(/\\.|\|(?:\*|E|e|#|1K|w[0-9A-Z]{10}|v[0-9A-Z]{8})/g, function(pMatch) {
		return (pMatch.charAt(0) === "\\" ? pMatch : "");
	});
}

// Returns the names of the library & directory that are displayed now, for a custom header
//
// Return value: See getLibAndDirNames() in ddfilelister.js.  The names are CP437 text.
function ripUIHeaderNames()
{
	var names = getLibAndDirNames(ripUIShownDirCode());
	for (var prop in names)
		names[prop] = ripUIMsgText(names[prop]);
	return names;
}

// Returns the internal code of the directory for the banner or header: The one that is being listed, or for
// a search, the one that the selected file is in.
function ripUIShownDirCode()
{
	if (gScriptMode === MODE_LIST_DIR || gFileList.length === 0)
		return gDirCode;
	var index = (gRIPUI.main === null ? 0 : Math.min(gRIPUI.main.list.sel, gFileList.length - 1));
	return gFileList[index].dirCode;
}

// Returns the scrollbar that can be used now
function ripUICurrentScrollbar()
{
	return (gRIPUI.windows.length > 0 ? gRIPUI.windows[gRIPUI.windows.length-1].scrollbar : gRIPUI.main.scrollbar);
}

// Draws the banner at the top of the main window, with the library & directory
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawBanner(pPen)
{
	var box = gRIPUI.main.banner;
	var info = ripUIBannerInfo();
	gRIPUI.main.shownBanner = JSON.stringify(info);
	pPen.gradient(RIPUI_BLUE, RIPUI_SKY, box.x0, box.y0, box.x1, box.y1 - 1);
	pPen.line(RIPUI_DKGRAY, box.x0, box.y1, box.x1, box.y1);
	ripUIIcon(pPen, isDoingFileSearch() ? "search" : "folder", box.x0 + 7, box.y0 + 2, 28);
	var right = box.x1 - 10;
	if (info.num.length > 0)
	{
		var numX = right - Math.max(info.num.length * 16, info.numLabel.length * 8);
		pPen.bigText(RIPUI_BLACK, right - info.num.length * 16 + 1, box.y0 + 4, info.num);
		pPen.bigText(RIPUI_WHITE, right - info.num.length * 16, box.y0 + 3, info.num);
		pPen.text(RIPUI_BLACK, right - info.numLabel.length * 8, box.y0 + 21, info.numLabel);
		right = numX - 16;
	}
	var textX = box.x0 + 46;
	var maxLen = Math.floor((right - textX) / 8) - 11;
	pPen.text(RIPUI_GRAY, textX, box.y0 + 6, "  Library:");
	pPen.text(RIPUI_WHITE, textX + 88, box.y0 + 6, ripUIShorten(info.lib, maxLen), true);
	pPen.text(RIPUI_BLACK, textX, box.y0 + 19, "Directory:");
	pPen.text(RIPUI_WHITE, textX + 88, box.y0 + 19, ripUIShorten(info.dir, maxLen), true);
}

// Gets the text for the banner
//
// Return value: An object with these strings: lib, dir, num (the number of files), and numLabel
function ripUIBannerInfo()
{
	var dirCode = ripUIShownDirCode();
	var names = getLibAndDirNames(dirCode);
	var info = {
		lib: format("#%d  %s", names.libIdx + 1, ripUIMsgText(names.libDesc)),
		dir: format("#%d  %s", names.dirIdx + 1, ripUIMsgText(names.dirDesc)),
		num: "", numLabel: ""
	};
	if (isDoingFileSearch())
	{
		info.num = numWithCommas(gFileList.length);
		info.numLabel = "found";
	}
	else if (gSettings.displayNumFilesInHeader)
	{
		info.num = numWithCommas(file_area.dir[dirCode].files);
		info.numLabel = (file_area.dir[dirCode].files === 1 ? "file" : "files");
	}
	return info;
}

// Draws the headings of the list & extended description
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawHeadings(pPen)
{
	var main = gRIPUI.main;
	var drawHeading = function(pX0, pX1) {
		pPen.bar(RIPUI_GRAY, pX0, main.headingY, pX1, main.headingY + 11);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, pX0, main.headingY, pX1, main.headingY + 11);
	};
	var list = main.list;
	var textY = main.headingY + 2;
	var sizeX = list.textX + (main.nameCols + 4) * 8;
	drawHeading(list.x, list.x + list.w + RIPUI_SCROLLBAR_W - 1);
	pPen.text(RIPUI_BLACK, list.textX, textY, "Name");
	pPen.text(RIPUI_BLACK, sizeX, textY, "Size");
	if (main.pane !== null)
	{
		drawHeading(main.paneBox.x0, main.paneBox.x1);
		pPen.text(RIPUI_BLACK, main.pane.x, textY, "Description");
	}
	else
		pPen.text(RIPUI_BLACK, list.textX + (main.nameCols + 10) * 8, textY, "Description");
}

// Makes the row of the list for a file.  This is the item() function of the list.
//
// Parameters:
//  pIndex: The index of the file in gFileList
//
// Return value: See RIPUIList
function ripUIFileRow(pIndex)
{
	var main = gRIPUI.main;
	var fileMetadata = gFileList[pIndex];
	var parts = [
		ripUIPad(shortenFilename(ripUIMsgText(fileMetadata.name), main.nameCols, false), main.nameCols + 1), RIPUI_BLACK,
		format("%7s", ripUIFileSize(fileMetadata)), (main.pane !== null ? RIPUI_DKGRAY : RIPUI_BLUE)
	];
	if (main.pane === null)
		parts.push("  " + ripUIShorten(ripUIShortDesc(fileMetadata), main.descCols), RIPUI_BLACK);
	var row = ripUIRow(parts, main.list.grid.cols);
	row.checked = gFileListMenu.selectedItemIndexes.hasOwnProperty(pIndex);
	return row;
}

// Returns the size of a file as short text, or a blank string if it's not known
//
// Parameters:
//  pFileMetadata: The file's metadata object
function ripUIFileSize(pFileMetadata)
{
	if (typeof(pFileMetadata.size) !== "number" || pFileMetadata.size < 0)
		return "";
	return file_size_str(pFileMetadata.size, null, FILE_SIZE_PRECISION).substring(0, 7);
}

// Returns the short description of a file as plain text on one line.  If it's blank, then this is the
// filename, if that is enabled.
//
// Parameters:
//  pFileMetadata: The file's metadata object
function ripUIShortDesc(pFileMetadata)
{
	var desc = (typeof(pFileMetadata.desc) === "string" ? pFileMetadata.desc : "");
	desc = trimSpaces(ripUIPlainText(ripUIPrepareAttrText(desc).replace(/\n/g, " ")), true, false, true);
	if (desc.length === 0 && gSettings.useFilenameIfNoDescription_ShortDescs)
		desc = ripUIMsgText(pFileMetadata.name);
	return desc;
}

// Draws what depends on which file is selected, if it changed: The banner or custom header, the extended
// description, and the information below the list
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawDetails(pPen)
{
	var main = gRIPUI.main;
	if (main.customHeader !== null)
		main.customHeader.update(pPen);
	if (main.banner !== null && main.shownBanner !== JSON.stringify(ripUIBannerInfo()))
		ripUIDrawBanner(pPen);
	if (main.pane !== null)
		ripUIDrawDescription(pPen);
	ripUIDrawInfo(pPen);
}

// Draws the information about the selected file, below the list
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawInfo(pPen)
{
	var main = gRIPUI.main;
	var fileMetadata = gFileList[main.list.sel];
	var cols = main.info.cols;
	if (!fileMetadata)
	{
		main.info.setRowText(pPen, 0, "", RIPUI_ATTR_PANEL);
		main.info.setRowText(pPen, 1, "", RIPUI_ATTR_PANEL);
		return;
	}
	// The name & position
	var numMarked = gFileListMenu.numSelectedItemIndexes();
	var posText = format("%d of %d", main.list.sel + 1, gFileList.length);
	if (numMarked > 0)
		posText = numMarked + " selected,  " + posText;
	var nameLen = cols - posText.length - 2;
	var row = ripUIRow([ripUIPad(ripUIShorten(ripUIMsgText(fileMetadata.name), nameLen), nameLen + 2), RIPUI_BLACK, posText, RIPUI_BLUE], cols, RIPUI_GRAY);
	main.info.setRow(pPen, 0, row.c, row.a);
	// The whole description if it doesn't fit in the list, or else the date, etc.
	var desc = ripUIShortDesc(fileMetadata);
	if (main.pane !== null || desc.length <= main.descCols)
	{
		var items = [];
		if (typeof(fileMetadata.added) === "number" && fileMetadata.added > 0)
			items.push("Uploaded " + strftime("%Y-%m-%d", fileMetadata.added));
		if (typeof(fileMetadata.from) === "string" && fileMetadata.from.length > 0)
			items.push((items.length > 0 ? "by " : "Uploaded by ") + ripUIShorten(ripUIMsgText(fileMetadata.from), 25));
		var numDownloads = (typeof(fileMetadata.times_downloaded) === "number" ? fileMetadata.times_downloaded : 0);
		desc = items.join(" ") + (items.length > 0 ? "   " : "") + format("Downloaded %d time%s", numDownloads, numDownloads === 1 ? "" : "s");
	}
	row = ripUIRow([ripUIShorten(desc, cols), RIPUI_DKGRAY], cols, RIPUI_GRAY);
	main.info.setRow(pPen, 1, row.c, row.a);
}

// Shows a message below the list, such as while something is being done.  It's replaced the next
// time the file list is used.
//
// Parameters:
//  pText: The message
function ripUIShowStatus(pText)
{
	ripUIEnsurePainted();
	var info = gRIPUI.main.info;
	info.setRowText(gRIPUI.pen, 0, pText, RIPUI_BLUE + RIPUI_GRAY * 16);
	info.setRowText(gRIPUI.pen, 1, "", RIPUI_ATTR_PANEL);
	gRIPUI.pen.flush();
}

// Draws the extended description of the selected file, beside the list
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawDescription(pPen)
{
	var main = gRIPUI.main;
	var pane = main.pane;
	var fileMetadata = gFileList[main.list.sel];
	var desc = (fileMetadata ? ripUIDescriptionRows(fileMetadata, pane.cols, true) : { rows: [], isDark: false });
	// Descriptions with colors are made for a black background
	var back = (desc.isDark ? RIPUI_BLACK : RIPUI_WHITE);
	if (pane.back !== back)
	{
		pane.setBackColor(back);
		pPen.bar(back, main.paneBox.x0 + 1, main.paneBox.y0 + 1, main.paneBox.x1 - 1, main.paneBox.y1 - 1);
		pane.reset();
	}
	// If it's too long, then say how to see the rest of it
	var rows = desc.rows;
	if (rows.length > pane.rows)
	{
		rows = rows.slice(0, pane.rows - 1);
		rows.push(ripUIRow(["(Press I to see all of it)", desc.isDark ? RIPUI_YELLOW : RIPUI_BLUE], pane.cols, back));
	}
	for (var i = 0; i < pane.rows; ++i)
	{
		if (i < rows.length)
			pane.setRow(pPen, i, rows[i].c, rows[i].a);
		else
			pane.setRow(pPen, i, pane.blankChars, pane.blankAttrs);
	}
}

// Gets the extended description of a file (or the short one, if there isn't one) for displaying it in a
// list or grid
//
// Parameters:
//  pFileMetadata: The file's metadata object.  If it doesn't have an extended description, then it's loaded.
//  pCols: The width in characters
//  pForMainWindow: Boolean - Whether it's for the main window, where the filename & date can be added to it
//
// Return value: An object with the following properties:
//               rows: An array of rows (see ripUIRow())
//               isDark: Boolean - Whether the background is black
function ripUIDescriptionRows(pFileMetadata, pCols, pForMainWindow)
{
	loadExtendedDesc(pFileMetadata);
	var text = (typeof(pFileMetadata.extdesc) === "string" ? pFileMetadata.extdesc : "");
	if (!/[^\s]/.test(text))
		text = (typeof(pFileMetadata.desc) === "string" ? pFileMetadata.desc : "");
	text = ripUIPrepareAttrText(pFileMetadata.attrsConverted ? text : convertAttrsToSyncPerSysCfg(text));
	// Without blank lines at the top & bottom
	text = text.replace(/^(?:[ \t]*\n)+/, "").replace(/\s+$/, "");
	var isDark = /\x01[krgybmcwhi0-7]/i.test(text);
	var back = (isDark ? RIPUI_BLACK : RIPUI_WHITE);
	var nameColor = (isDark ? RIPUI_LTGREEN : RIPUI_BLUE);
	var noteColor = (isDark ? RIPUI_GRAY : RIPUI_DKGRAY);
	var hasDesc = /[^\s]/.test(text.replace(/\x01./g, ""));
	var rows = [];
	var name = ripUIMsgText(pFileMetadata.name);
	var nameIsCut = (pForMainWindow && name.length > gRIPUI.main.nameCols);
	if (pForMainWindow && (gSettings.filenameInExtendedDesc === FILENAME_IN_DESC_ALWAYS
	    || (gSettings.filenameInExtendedDesc === FILENAME_IN_DESC_IF_DESC_EMPTY && (!hasDesc || nameIsCut))))
	{
		for (var pos = 0; pos < name.length; pos += pCols)
			rows.push(ripUIRow([name.substr(pos, pCols), nameColor], pCols, back));
	}
	if (hasDesc)
	{
		var attr = (isDark ? RIPUI_GRAY : RIPUI_ATTR_PAGE);
		var lines = text.split("\n");
		for (var i = 0; i < lines.length; ++i)
		{
			var row = ripUIAttrRow(lines[i], pCols, attr);
			attr = row.nextAttr;
			rows.push(row);
		}
	}
	else
		rows.push(ripUIRow(["(No description)", noteColor], pCols, back));
	if (pForMainWindow && typeof(pFileMetadata.time) === "number")
		rows.push(ripUIRow(["Date: " + strftime("%Y-%m-%d", pFileMetadata.time), noteColor], pCols, back));
	return { rows: rows, isDark: isDark };
}

// Prepares text that can have attribute codes for ripUIAttrRow(): Converts UTF-8 to CP437, makes each line
// end with \n, and removes ANSI codes & control characters.
//
// Parameters:
//  pText: The text
//
// Return value: The converted text
function ripUIPrepareAttrText(pText)
{
	var text = removeOrReplaceSyncCursorMovementChars(stripBadCharsFromStr(pText, false), true);
	return ripUIToCP437(text).replace(/\r/g, "").replace(/\t/g, "    ").replace(/[\x00\x02-\x09\x0b-\x1f\x7f]/g, "");
}

// Makes a row for a list or grid from a line with Synchronet attribute codes
//
// Parameters:
//  pLine: The line, from ripUIPrepareAttrText()
//  pCols: The number of columns
//  pAttr: The attribute at the start of the line
//
// Return value: An object with the properties c (text), a (attributes), and nextAttr (the attribute
//               at the end of the line)
function ripUIAttrRow(pLine, pCols, pAttr)
{
	// The colors for the attribute codes
	var FORE = { K: 0, B: 1, G: 2, C: 3, R: 4, M: 5, Y: 6, W: 7 };
	var BACK = { "0": 0, "1": 4, "2": 2, "3": 6, "4": 1, "5": 5, "6": 3, "7": 7 };
	// On a white page, "normal" is black on white
	var isPage = ((pAttr >> 4) === RIPUI_WHITE);
	var attr = pAttr;
	var chars = "";
	var attrs = "";
	for (var i = 0; i < pLine.length; ++i)
	{
		var ch = pLine.charAt(i);
		if (ch === "\x01")
		{
			var code = pLine.charAt(++i).toUpperCase();
			if (code === "N")
				attr = (isPage ? RIPUI_ATTR_PAGE : RIPUI_GRAY);
			else if (code === "H")
				attr |= 0x08;
			else if (FORE.hasOwnProperty(code))
				attr = (attr & 0xf8) | FORE[code];
			else if (BACK.hasOwnProperty(code))
				attr = (attr & 0x0f) | (BACK[code] << 4);
			continue;
		}
		if (chars.length < pCols)
		{
			chars += ch;
			// Light magenta is used for amber here
			attrs += String.fromCharCode((attr & 0x0f) === RIPUI_AMBER ? (attr & 0xf0) | RIPUI_MAGENTA : attr);
		}
	}
	var blankAttr = (isPage ? RIPUI_ATTR_PAGE : 0);
	return {
		c: chars + charStr(" ", pCols - chars.length),
		a: attrs + charStr(String.fromCharCode(blankAttr), pCols - attrs.length),
		nextAttr: attr
	};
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
	ripUIUncoverMain(pen, 0, 0, 639, 349);
	for (var i = 0; i < gRIPUI.windows.length; ++i)
		gRIPUI.windows[i].paint(pen);
	pen.raw(ripUIMouseFields(ripUICurrentScrollbar()));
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

// Returns whether 2 areas overlap
//
// Parameters:
//  pArea1, pArea2: Objects with the corners: x0, y0, x1, y1
function ripUIOverlaps(pArea1, pArea2)
{
	return (pArea1.x0 <= pArea2.x1 && pArea1.x1 >= pArea2.x0 && pArea1.y0 <= pArea2.y1 && pArea1.y1 >= pArea2.y0);
}

// Draws the parts of the desktop & main window that are in an area, which a window was covering.
// The commands aren't sent yet.
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The corners of the area
function ripUIUncoverMain(pPen, pX0, pY0, pX1, pY1)
{
	var main = gRIPUI.main;
	var area = { x0: pX0, y0: pY0, x1: pX1, y1: pY1 };
	// The custom header is first, since its commands could draw anywhere or change the palette
	var drawHeader = (main.customHeader !== null && pY0 < main.customHeader.height);
	if (drawHeader)
		main.customHeader.paint(pPen);
	pPen.raw(RIPOnePaletteNumeric(RIPUI_BLUE, RIPUI_PALETTE.blue) + RIPOnePaletteNumeric(RIPUI_SKY, RIPUI_PALETTE.sky)
	         + RIPOnePaletteNumeric(RIPUI_AMBER, RIPUI_PALETTE.amber));
	// Whether the area is completely inside of the main window
	var isInside = (pX0 > main.x0 + 1 && pX1 < main.x1 - 1 && pY0 > main.bodyY + 1 && pY1 < main.y1 - 1);
	if (!isInside)
		pPen.bar(RIPUI_BLUE, pX0, Math.max(pY0, main.y0), pX1, pY1);
	pPen.bar(RIPUI_GRAY, Math.max(pX0, main.x0), Math.max(pY0, main.bodyY), Math.min(pX1, main.x1), Math.min(pY1, main.y1));
	if (!isInside)
	{
		pPen.bar(RIPUI_BLACK, main.x1 + 1, main.bodyY + 3, main.x1 + 2, main.y1 + 2);
		pPen.bar(RIPUI_BLACK, main.x0 + 3, main.y1 + 1, main.x1 + 2, main.y1 + 2);
		if (pY0 <= main.bodyY)
			ripUIDrawTab(pPen, main.x0, main.y0, main.bodyY, main.title, ripUITabRight(main.x0, main.title));
		pPen.frame(RIPUI_DKGRAY, main.x0, main.bodyY, main.x1, main.y1);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, main.x0 + 1, main.bodyY + 1, main.x1 - 1, main.y1 - 1);
	}
	// The Deskbar, with the time
	if (main.customHeader === null && ripUIOverlaps(area, { x0: 480, y0: 0, x1: 639, y1: 15 }))
	{
		pPen.bar(RIPUI_GRAY, 480, 0, 639, 15);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, 480, 0, 639, 15);
		ripUIDrawField(pPen, -1, 482, 2, 636, 13);
		ripUIDrawTrayText(pPen);
	}
	if (main.banner !== null && ripUIOverlaps(area, main.banner))
		ripUIDrawBanner(pPen);
	for (var i = 0; i < main.buttons.length; ++i)
	{
		var button = main.buttons[i];
		if (ripUIOverlaps(area, { x0: button.x, y0: button.y, x1: button.x + button.w - 1, y1: button.y + button.h - 1 }))
			ripUIDrawToolbarButton(pPen, button, i === main.focus);
	}
	if (ripUIOverlaps(area, { x0: main.x0, y0: main.headingY, x1: main.x1, y1: main.headingY + 11 }))
		ripUIDrawHeadings(pPen);
	main.list.uncover(pPen, pX0, pY0, pX1, pY1);
	if (main.pane !== null && ripUIOverlaps(area, main.paneBox))
	{
		var box = main.paneBox;
		pPen.bar(main.pane.back, Math.max(pX0, box.x0), Math.max(pY0, box.y0), Math.min(pX1, box.x1), Math.min(pY1, box.y1));
		ripUIDrawField(pPen, -1, box.x0, box.y0, box.x1, box.y1);
		main.pane.uncover(pPen, pX0, pY0, pX1, pY1);
		ripUIDrawDescription(pPen);
	}
	var infoBox = { x0: main.x0 + 4, y0: main.y1 - 29, x1: main.x1 - 4, y1: main.y1 - 3 };
	if (ripUIOverlaps(area, infoBox))
	{
		ripUIDrawField(pPen, RIPUI_GRAY, infoBox.x0, infoBox.y0, infoBox.x1, infoBox.y1);
		main.info.reset();
		ripUIDrawInfo(pPen);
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
	pen.raw(ripUIMouseFields(ripUICurrentScrollbar()));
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
	ripUIAlert("File Lister", pText, pIcon ? pIcon : "warning", [{ id: "ok", label: "OK", key: "O" }], 0);
}

// Asks a yes/no question
//
// Parameters:
//  pTitle: The title of the window
//  pQuestion: The question
//  pIcon: The name of an icon
//  pDefaultYes: Boolean - Whether the default is Yes
//
// Return value: Boolean - True for Yes, or false for No
function ripUIConfirm(pTitle, pQuestion, pIcon, pDefaultYes)
{
	var buttons = [{ id: "yes", label: "Yes", key: "Y" }, { id: "no", label: "No", key: "N" }];
	return (ripUIAlert(pTitle, pQuestion, pIcon, buttons, pDefaultYes ? 0 : 1) === "yes");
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
	if (console.inkey(K_NONE, gErrorMsgWaitMS) === RIPUI_CLICK_PREFIX)
		ripUIReadMouse();
	win.close();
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
//            focus: Optional - The index of the button that has the keyboard focus.  Defaults to the last one.
//            onOpen: Optional - A function that is called when an item is chosen.  The parameter is the RIPUIList.
//                    It returns true to keep the window open.
//
// Return value: The ID of the button that closed the window, or "close" if it was closed another way.  An item
//               is chosen with the button that has the ID "open".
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
	win.addButtons(pOptions.buttons, typeof(pOptions.focus) === "number" ? pOptions.focus : pOptions.buttons.length - 1);
	win.open();
	var numButtons = pOptions.buttons.length;
	var resultID = "";
	while (resultID === "")
	{
		var event = win.getEvent(false);
		var action = "";
		if (event.type === "button")
			action = event.id;
		else
		{
			var result = list.handle(event, true);
			if (result === "enter" || result === "again")
				action = "open";
			else if (result === "" && event.type === "key")
			{
				var key = event.key.toUpperCase();
				for (var i = 0; i < numButtons; ++i)
				{
					if (pOptions.buttons[i].key === key)
						action = pOptions.buttons[i].id;
				}
				if (action.length > 0)
				{
					// It was the key for a button
				}
				else if (key === KEY_LEFT)
					win.setFocus((win.focus + numButtons - 1) % numButtons);
				else if (key === KEY_RIGHT || key === "\t")
					win.setFocus((win.focus + 1) % numButtons);
				else if (key === KEY_ENTER || key === " ")
					action = pOptions.buttons[win.focus].id;
				else if (key === "Q" || key === KEY_ABORT)
					action = "close";
			}
		}
		if (action === "open" && pOptions.onOpen)
		{
			if (pOptions.onOpen(list))
			{
				list.update();
				continue;
			}
		}
		resultID = action;
	}
	win.close();
	return resultID;
}

///////////////////////////////////////////////////////////////////////////////////
// The file lister.  The functions with names that end with _RIP do the same as the ones in
// ddfilelister.js with a similar name.

// Creates the file list object for the functions in ddfilelister.js.  For the other user interfaces, this
// is a menu.  This has the same properties & functions that those functions use.
//
// Return value: The object
function createFileListMenu_RIP()
{
	return {
		selectedItemIndexes: {}, // The indexes of the files that are checked
		get selectedItemIdx() { return gRIPUI.main.list.sel; },
		set selectedItemIdx(pIndex) { gRIPUI.main.list.sel = pIndex; },
		get topItemIdx() { return gRIPUI.main.list.top; },
		set topItemIdx(pIndex) { gRIPUI.main.list.top = pIndex; },
		numSelectedItemIndexes: function() { return Object.keys(this.selectedItemIndexes).length; },
		NumItems: function() { return gFileList.length; },
		CanShowAllItemsInWindow: function() { return gFileList.length <= gRIPUI.main.list.grid.rows; },
		SetItemWidthsColorsAndFormatStr: function() {}
	};
}

// Shows the file list & lets the user do things with the files, until the user quits
function runFileLister_RIP()
{
	startRIPInterface();
	gFileListMenu = createFileListMenu_RIP();
	gRIPUI.main = ripUICreateMainWindow();
	ripUIEnsurePainted();
	var continueOn = true;
	while (continueOn)
	{
		var action = ripUIGetFileAction();
		if (action === QUIT)
			break;
		var oldNumFiles = gFileList.length;
		var actionRetObj = doAction(action, gFileList, gFileListMenu);
		// What the user pressed in a text screen (such as Ctrl-C) doesn't matter here
		console.aborted = false;
		continueOn = (bbs.online > 0 && !actionRetObj.exitNow && actionRetObj.continueFileLister);
		if (!continueOn)
			break;
		// Once something was done with the checked files, uncheck them
		if (actionRetObj.filesProcessed || gFileList.length !== oldNumFiles)
		{
			for (var prop in gFileListMenu.selectedItemIndexes)
				delete gFileListMenu.selectedItemIndexes[prop];
		}
		ripUIEnsurePainted();
		gRIPUI.main.list.update();
		gRIPUI.main.details.update();
	}
	var wasAborted = gRIPUI.aborted;
	stopRIPInterface();
	// For Ctrl-C, have Synchronet stop (such as when it's scanning directories)
	if (wasAborted)
		console.aborted = true;
}

// Handles the input for the main window
//
// Return value: The action code for what the user chose
function ripUIGetFileAction()
{
	var main = gRIPUI.main;
	var list = main.list;
	var buttons = main.buttons;
	var setFocus = function(pIndex) {
		if (pIndex === main.focus)
			return;
		ripUIDrawButtonEdge(gRIPUI.pen, buttons[main.focus], false);
		main.focus = pIndex;
		ripUIDrawButtonEdge(gRIPUI.pen, buttons[pIndex], true);
		gRIPUI.pen.flush();
	};
	var toggleCheck = function(pIndex) {
		if (gFileListMenu.selectedItemIndexes.hasOwnProperty(pIndex))
			delete gFileListMenu.selectedItemIndexes[pIndex];
		else
			gFileListMenu.selectedItemIndexes[pIndex] = true;
		ripUIDrawControl(list);
		ripUIDrawControl(main.details);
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
					return buttons[i].action;
				}
			}
			// The close box
			if (event.y >= main.y0 && event.y < main.bodyY && event.x >= main.x0 && event.x < main.x0 + 22)
				return QUIT;
			// A check box
			var row = Math.floor((event.y - list.grid.y) / list.grid.rowH);
			if (event.x >= list.x && event.x < list.textX && row >= 0 && row < list.grid.rows && list.top + row < gFileList.length)
			{
				list.select(list.top + row);
				toggleCheck(list.sel);
				continue;
			}
		}
		if (event.type === "click" || event.type === "thumb")
		{
			var result = list.handle(event, false);
			if (result === "again")
				return FILE_VIEW_INFO;
			if (result.length > 0)
				ripUIDrawControl(main.details);
			continue;
		}
		switch (event.key)
		{
			case null:
			case "":
			case KEY_ESC:
				return QUIT;
			case KEY_ABORT:
				gRIPUI.aborted = true;
				return QUIT;
			case KEY_LEFT:
				setFocus((main.focus + buttons.length - 1) % buttons.length);
				break;
			case KEY_RIGHT:
			case "\t":
				setFocus((main.focus + 1) % buttons.length);
				break;
			case KEY_ENTER:
				return buttons[main.focus].action;
			case " ":
				toggleCheck(list.sel);
				break;
			default:
				if (list.handle(event, false).length > 0)
				{
					ripUIDrawControl(main.details);
					break;
				}
				// Some terminals send a backspace for the delete key
				var key = (event.key === RIPUI_BACKSPACE ? KEY_DEL : event.key.toUpperCase());
				for (var i = 0; i < buttons.length; ++i)
				{
					if (key === buttons[i].key)
					{
						setFocus(i);
						return buttons[i].action;
					}
				}
				break;
		}
	}
}

// Turns the display of extended descriptions in the main window on or off, after the user setting changed
function toggleExtdDescriptions_RIP()
{
	var old = gRIPUI.main;
	gRIPUI.main = ripUICreateMainWindow();
	gRIPUI.main.focus = old.focus;
	gRIPUI.main.list.sel = old.list.sel;
	gRIPUI.main.list.top = old.list.top;
	gRIPUI.main.shownBanner = old.shownBanner;
	gRIPUI.main.customHeader = old.customHeader;
	// Only the button & what is below it are different
	gRIPUI.lateDraws = [];
	if (gRIPUI.active && !gRIPUI.needPaint)
		ripUIUncover(gRIPUI.main.x0 + 2, gRIPUI.main.buttons[0].y, gRIPUI.main.x1 - 2, gRIPUI.main.y1 - 2);
}

// Shows a message, or several of them
//
// Parameters:
//  pMsgArray: An array containing the messages to display
//  pIsError: Boolean - Whether or not the messages are an error
//  pWaitAndErase: Boolean - False for a message about something that is being done now, which is displayed
//                 until something else is
function displayMsgs_RIP(pMsgArray, pIsError, pWaitAndErase)
{
	// Messages can have more than one line.  Leave out blank lines.
	var lines = pMsgArray.join("\n").split(/\r?\n/).map(ripUIPlainText);
	var text = lines.filter(function(pLine) { return /[^\s]/.test(pLine); }).join("\n");
	if (!pWaitAndErase)
		ripUIShowStatus(text.replace(/\n/g, "  "));
	else if (pIsError)
		ripUIShowMessage(text);
	else
		ripUIShowBriefly(text, "info");
}

// Confirms with the user to perform an action with a file or set of files
//
// Parameters:
//  pFilenames: An array of filenames
//  pActionName: The name of the action to confirm (see confirmFileActionWithUser() in ddfilelister.js)
//  pDefaultYes: Boolean - True if the default is to be yes, or false if no
//
// Return value: Boolean - True if the user confirmed, or false if not
function confirmFileAction_RIP(pFilenames, pActionName, pDefaultYes)
{
	var actions = {
		"Batch DL add": { title: "Batch Download", question: "Add %s to your batch download queue?", icon: "batch" },
		"Move": { title: "Move", question: "Move %s to another directory?", icon: "move" },
		"Remove": { title: "Delete", question: "Delete %s?", icon: "remove" }
	};
	var action = (actions.hasOwnProperty(pActionName) ? actions[pActionName]
	                                                  : { title: pActionName, question: pActionName + " %s?", icon: "file" });
	if (pFilenames.length === 1)
		return ripUIConfirm(action.title, format(action.question, "\n" + ripUIMsgText(pFilenames[0]) + "\n"), action.icon, pDefaultYes);
	return ripUIRunList({
		title: action.title,
		heading: format(action.question, "these " + pFilenames.length + " files"),
		cols: 60,
		maxRows: 18,
		count: function() { return pFilenames.length; },
		item: function(pIndex) { return { text: ripUIMsgText(pFilenames[pIndex]) }; },
		sel: -1,
		buttons: [{ id: "yes", label: "Yes", key: "Y" }, { id: "close", label: "No", key: "N" }],
		focus: (pDefaultYes ? 0 : 1)
	}) === "yes";
}

// Shows the user's batch download queue, and asks whether to download it now
//
// Parameters:
//  pQueueStats: Information about the queue, from getUserDLQueueStats()
//
// Return value: Boolean - Whether to download it
function confirmBatchDownload_RIP(pQueueStats)
{
	gRIPUI.main.details.update(); // Replace the "Adding" message
	var COLS = 70;
	return ripUIRunList({
		title: "Batch Download Queue",
		heading: format("Files: %d    Credits: %s    Bytes: %s", pQueueStats.numFilesInQueue,
		                numWithCommas(pQueueStats.totalCost), numWithCommas(pQueueStats.totalSize)),
		cols: COLS,
		minRows: 5,
		maxRows: 18,
		count: function() { return pQueueStats.filenames.length; },
		item: function(pIndex) {
			var file = pQueueStats.filenames[pIndex];
			return ripUIRow([ripUIPad(shortenFilename(ripUIMsgText(file.filename), 24, false), 26), RIPUI_BLACK,
			                 ripUIShorten(ripUIMsgText(file.desc), COLS - 26), RIPUI_DKGRAY], COLS);
		},
		sel: -1,
		buttons: [{ id: "download", label: "Download Now", icon: "download", key: "Y" }, { id: "close", label: "Later", key: "N" }]
	}) === "download";
}

// Shows a list of files that something couldn't be done with
//
// Parameters:
//  pText: The text above the list
//  pFilenames: An array of filenames
function showFailedFiles_RIP(pText, pFilenames)
{
	gRIPUI.main.details.update(); // Replace the "Adding" message
	ripUIRunList({
		title: "File Lister",
		heading: pText,
		cols: 60,
		maxRows: 15,
		count: function() { return pFilenames.length; },
		item: function(pIndex) { return { text: ripUIMsgText(pFilenames[pIndex]) }; },
		sel: -1,
		buttons: [{ id: "close", label: "OK", key: "O" }]
	});
}

// Lets the user choose a file directory to move files to
//
// Parameters:
//  pCurDirCode: The internal code of the directory to have selected at first
//  pSrcDirCode: The internal code of the directory that the files are in now, which can't be chosen, or a
//               blank string if they're in different directories
//
// Return value: The internal code of the directory, or null if the user canceled it
function chooseFileDir_RIP(pCurDirCode, pSrcDirCode)
{
	var COLS = 58;
	var chosenDirCode = null;
	var areaRow = function(pNum, pDesc, pCount, pIsCurrent) {
		return ripUIRow([format("%4d  ", pNum), RIPUI_BLUE, ripUIPad(ripUIShorten(ripUIMsgText(pDesc), COLS - 15), COLS - 14),
		                 pIsCurrent ? RIPUI_DKGRAY : RIPUI_BLACK, format("%8s", numWithCommas(pCount)), RIPUI_DKGRAY], COLS);
	};
	// Lets the user choose a directory in a library.  Returns whether the user chose one.
	var chooseDirInLib = function(pLibIdx) {
		var lib = file_area.lib_list[pLibIdx];
		if (lib.dir_list.length === 0)
		{
			ripUIShowMessage("There are no directories in this file library.", "info");
			return false;
		}
		ripUIRunList({
			title: ripUIShorten(ripUIMsgText(lib.description), 50),
			heading: ripUIPad("   #  Directory", COLS - 5) + "Files",
			cols: COLS,
			minRows: 8,
			maxRows: 19,
			count: function() { return lib.dir_list.length; },
			item: function(pIndex) {
				var dir = lib.dir_list[pIndex];
				return areaRow(pIndex + 1, dir.description, dir.files, dir.code === pSrcDirCode);
			},
			sel: (file_area.dir[pCurDirCode].lib_index === pLibIdx ? file_area.dir[pCurDirCode].index : 0),
			buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "Move Here", icon: "move" }],
			onOpen: function(pList) {
				var dirCode = lib.dir_list[pList.sel].code;
				if (dirCode === pSrcDirCode)
				{
					ripUIShowMessage("That is the directory that it's in now.", "info");
					return true;
				}
				chosenDirCode = dirCode;
				return false;
			}
		});
		return (chosenDirCode !== null);
	};
	if (file_area.lib_list.length === 0)
	{
		ripUIShowMessage("There are no file libraries available.");
		return null;
	}
	ripUIRunList({
		title: "Move To: File Libraries",
		heading: ripUIPad("   #  Library", COLS - 11) + "Directories",
		cols: COLS,
		minRows: 6,
		maxRows: 19,
		count: function() { return file_area.lib_list.length; },
		item: function(pIndex) {
			var lib = file_area.lib_list[pIndex];
			return areaRow(pIndex + 1, lib.description, lib.dir_list.length, false);
		},
		sel: file_area.dir[pCurDirCode].lib_index,
		buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "Open", icon: "folder" }],
		onOpen: function(pList) { return !chooseDirInLib(pList.sel); }
	});
	return chosenDirCode;
}

// Shows extended information about a file to the user
//
// Parameters:
//  pFileMetadata: The file metadata object for the file to view information about
//
// Return value: An object with values to indicate status & screen refresh actions; see
//               getDefaultActionRetObj() in ddfilelister.js for details.
function showFileInfo_RIP(pFileMetadata)
{
	var dirCode = pFileMetadata.dirCode;
	// The one in the file list might not have all of the information
	var fileMetadata = getFileInfoFromFilebase(dirCode, pFileMetadata.name, FileBase.DETAIL.EXTENDED);
	if (fileMetadata === null)
		fileMetadata = pFileMetadata;
	var COLS = 70;
	var win = new RIPUIWindow("File Info", ripUIListWidth(COLS, false) + 16, 326);
	// The main information is at the top, next to the picture of the person who uploaded the file
	var HEADER_COLS = (gSettings.displayUserAvatars ? 52 : 64);
	var header = new RIPUIGrid(win.x + 54, win.bodyY + 9, HEADER_COLS, 5, 12, RIPUI_GRAY);
	var avatar = new RIPUIGrid(win.x + win.w - 92, win.bodyY + 8, 10, 6, 10, RIPUI_BLACK);
	var list = new RIPUIList(win, win.x + 8, win.bodyY + 76, COLS, 19, 10, false);
	var names = getLibAndDirNames(dirCode);
	var sizeText = "Unknown";
	if (ripUIFileSize(fileMetadata).length > 0)
		sizeText = format("%s bytes (%s)", numWithCommas(fileMetadata.size), ripUIFileSize(fileMetadata));
	var from = (typeof(fileMetadata.from) === "string" && fileMetadata.from.length > 0 ? fileMetadata.from : "Unknown");
	var headerItems = [
		["     Name: ", fileMetadata.name, RIPUI_BLUE],
		["  Library: ", names.libDesc, RIPUI_BLACK],
		["Directory: ", names.dirDesc, RIPUI_BLACK],
		["     Size: ", sizeText, RIPUI_BLACK],
		[" Uploader: ", from + (fileMetadata.from_protocol ? " via " + fileMetadata.from_protocol : ""), RIPUI_BLACK]
	];
	var rows = ripUIFileInfoRows(fileMetadata, COLS);
	list.sel = -1;
	list.count = function() { return rows.length; };
	list.item = function(pIndex) { return rows[pIndex]; };
	win.onPaint = function(pPen) {
		ripUIIcon(pPen, "file", this.x + 12, this.bodyY + 12, 32);
		header.reset();
		for (var i = 0; i < headerItems.length; ++i)
		{
			var valueLen = HEADER_COLS - headerItems[i][0].length;
			var row = ripUIRow([headerItems[i][0], RIPUI_DKGRAY, ripUIShorten(ripUIMsgText(headerItems[i][1]), valueLen), headerItems[i][2]],
			                   HEADER_COLS, RIPUI_GRAY);
			header.setRow(pPen, i, row.c, row.a);
		}
		if (gSettings.displayUserAvatars)
			ripUIDrawAvatar(pPen, avatar, from);
		list.paint(pPen);
	};
	win.addButtons([{ id: "close", label: "Close", key: "C" }], 0);
	win.open();
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button")
			break;
		if (list.handle(event, false) === "" && event.type === "key")
		{
			if (/^[QCI \r\x03]$/.test(event.key.toUpperCase()))
				break;
		}
	}
	win.close();
	return getDefaultActionRetObj();
}

// Makes the rows with the details & description of a file, for the file information window
//
// Parameters:
//  pFileMetadata: The file's metadata object, with extended information
//  pCols: The width in characters
//
// Return value: An array of rows (see ripUIRow())
function ripUIFileInfoRows(pFileMetadata, pCols)
{
	var LABEL_COLS = 20;
	var rows = [];
	var addItem = function(pLabel, pValue) {
		var lines = ripUIWrap(ripUIMsgText(String(pValue)), pCols - LABEL_COLS);
		for (var i = 0; i < lines.length; ++i)
			rows.push(ripUIRow([ripUIPad(i === 0 ? pLabel + ":" : "", LABEL_COLS), RIPUI_DKGRAY, lines[i], RIPUI_BLACK], pCols));
	};
	var timeText = function(pTime) {
		return (typeof(pTime) === "number" && pTime > 0 ? strftime(gTimeFormatStr, pTime) : "Unknown");
	};
	// If the name was too long for the top of the window, then it's displayed here
	var name = ripUIMsgText(pFileMetadata.name);
	if (name.length > 41)
		addItem("Full name", name);
	var desc = ripUIPlainText(ripUIPrepareAttrText(typeof(pFileMetadata.desc) === "string" ? pFileMetadata.desc : "").replace(/\n/g, " "));
	addItem("Description", desc);
	if (pFileMetadata.author)
		addItem("Author", pFileMetadata.author);
	if (pFileMetadata.author_org)
		addItem("Group", pFileMetadata.author_org);
	if (pFileMetadata.tags)
		addItem("Tags", pFileMetadata.tags);
	addItem("Uploaded on", timeText(pFileMetadata.added));
	addItem("File date", timeText(pFileMetadata.time));
	if (pFileMetadata.hasOwnProperty("last_downloaded"))
		addItem("Last downloaded", timeText(pFileMetadata.last_downloaded));
	addItem("Times downloaded", typeof(pFileMetadata.times_downloaded) === "number" ? pFileMetadata.times_downloaded : 0);
	if (typeof(pFileMetadata.size) === "number" && pFileMetadata.size >= 0)
		addItem("Time to download", secondsToTimeStr(calcDownloadTimeInSeconds(pFileMetadata.size)));
	var isFree = (Boolean(file_area.dir[pFileMetadata.dirCode].settings & DIR_FREE) || !pFileMetadata.cost);
	addItem("Credit value", isFree ? "FREE" : numWithCommas(pFileMetadata.cost));
	if (pFileMetadata.hasOwnProperty("crc32"))
		addItem("CRC-32", format("%08x", pFileMetadata.crc32));
	if (pFileMetadata.hasOwnProperty("md5"))
		addItem("MD5", pFileMetadata.md5);
	if (pFileMetadata.hasOwnProperty("sha1"))
		addItem("SHA-1", pFileMetadata.sha1);
	if (typeof(pFileMetadata.extdesc) === "string" && /[^\s]/.test(pFileMetadata.extdesc))
	{
		rows.push(ripUIRow([], pCols));
		rows.push(ripUIRow([" Extended Description", RIPUI_WHITE], pCols, RIPUI_BLUE));
		rows = rows.concat(ripUIDescriptionRows(pFileMetadata, pCols, false).rows);
	}
	return rows;
}

// Draws a user's avatar, or a generic picture if there isn't one
//
// Parameters:
//  pPen: A RIPUIPen
//  pGrid: The RIPUIGrid for the avatar
//  pUsername: The name of the user
function ripUIDrawAvatar(pPen, pGrid, pUsername)
{
	var x1 = pGrid.x + pGrid.cols * 8;
	var y1 = pGrid.y + pGrid.rows * pGrid.rowH;
	var data = "";
	try
	{
		var userNum = system.matchuser(pUsername);
		var avatarObj = (userNum > 0 ? gAvatar.read(userNum, pUsername, null, userNum) : null);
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

// Lets the user edit a file's information in a window
//
// Parameters:
//  pFileMetadata: The file's metadata object, with extended information
//
// Return value: An object with only the properties that the user changed, or null if the user canceled it
function editFileInfo_RIP(pFileMetadata)
{
	var LABEL_W = 146;
	var ROW_H = 20;
	var textOf = function(pProp) {
		return (typeof(pFileMetadata[pProp]) === "string" ? ripUIMsgText(pFileMetadata[pProp]) : "");
	};
	var numOf = function(pProp) {
		return String(typeof(pFileMetadata[pProp]) === "number" ? pFileMetadata[pProp] : 0);
	};
	var items = [
		{ prop: "name", label: "Filename", value: textOf("name"), cols: 54, maxLen: 64 },
		{ prop: "desc", label: "Description", value: textOf("desc"), cols: 54, maxLen: 127 },
		{ prop: "tags", label: "Tags", value: textOf("tags"), cols: 54, maxLen: 127 }
	];
	// Only let the sysop edit the uploader, credit value, upload time, etc.
	if (user.is_sysop)
	{
		items.push({ prop: "from", label: "Uploader", value: textOf("from"), cols: 30, maxLen: 64 });
		items.push({ prop: "cost", label: "Credit value", value: numOf("cost"), cols: 15, maxLen: 15, keys: /[0-9]/ });
		items.push({ prop: "times_downloaded", label: "Times downloaded", value: numOf("times_downloaded"), cols: 10, maxLen: 9, keys: /[0-9]/ });
		items.push({ prop: "added", label: "Upload date", value: strftime("%Y-%m-%d %H:%M", pFileMetadata.added ? pFileMetadata.added : time()), cols: 17, maxLen: 16, keys: /[-0-9: ]/,
		             note: "(Year-month-day hour:minute)" });
	}
	var win = new RIPUIWindow("Edit File Information", 600, RIPUI_TAB_H + 32 + items.length * ROW_H + 42);
	var fields = [];
	for (var i = 0; i < items.length; ++i)
	{
		// Text that is longer than what is normally allowed can still be edited
		var field = new RIPUITextField(win.x + LABEL_W, win.bodyY + 32 + i * ROW_H, items[i].cols, 1,
		                               Math.max(items[i].maxLen, items[i].value.length), items[i].value);
		field.keys = (items[i].keys ? items[i].keys : null);
		field.isNew = false; // Typing adds to the text
		field.focused = (i === 0);
		fields.push(field);
	}
	win.onPaint = function(pPen) {
		ripUIIcon(pPen, "edit", this.x + 10, this.bodyY + 7, 20);
		pPen.text(RIPUI_BLACK, this.x + 38, this.bodyY + 13, ripUIShorten(ripUIMsgText(getLibAndDirDesc(pFileMetadata.dirCode)), 66));
		for (var i = 0; i < items.length; ++i)
		{
			pPen.text(RIPUI_BLACK, fields[i].x - 8 - items[i].label.length * 8, fields[i].y + 4, items[i].label);
			if (items[i].note)
				pPen.text(RIPUI_DKGRAY, fields[i].x + fields[i].w + 8, fields[i].y + 4, items[i].note);
			fields[i].paint(pPen);
		}
	};
	win.addButtons([{ id: "extdesc", label: "Extended Description...", icon: "descriptions" }, { id: "close", label: "Cancel" },
	                { id: "save", label: "Save" }], -1);

	// The index of a field, or after those, the index of a button
	var focus = 0;
	var numFocuses = fields.length + win.buttons.length;
	var setFocus = function(pFocus) {
		if (pFocus === focus)
			return;
		var oldFocus = focus;
		focus = pFocus;
		[oldFocus, focus].forEach(function(pWhich) {
			if (pWhich < fields.length)
			{
				fields[pWhich].focused = (pWhich === focus);
				fields[pWhich].draw(gRIPUI.pen);
			}
		});
		win.setFocus(focus >= fields.length ? focus - fields.length : -1);
		gRIPUI.pen.flush();
	};

	win.open();
	var changes = {};
	var result = null;
	while (result === null)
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
		}
		else if (event.type === "key")
		{
			if (event.key === KEY_ABORT)
				action = "close";
			else if (event.key === "\t")
				setFocus((focus + 1) % numFocuses);
			else if (focus < fields.length && fields[focus].handle(event))
				continue;
			else if (event.key === KEY_ENTER)
			{
				if (focus >= fields.length)
					action = win.buttons[focus - fields.length].id;
				else if (focus < fields.length - 1)
					setFocus(focus + 1);
				else
					setFocus(numFocuses - 1); // The save button
			}
			else if (event.key === KEY_DOWN || event.key === KEY_RIGHT)
				setFocus((focus + 1) % numFocuses);
			else if (event.key === KEY_UP || event.key === KEY_LEFT)
				setFocus((focus + numFocuses - 1) % numFocuses);
		}

		if (action === "extdesc")
		{
			var current = {};
			for (var prop in pFileMetadata)
				current[prop] = pFileMetadata[prop];
			if (changes.hasOwnProperty("extdesc"))
				current.extdesc = changes.extdesc;
			var newDesc = editExtendedDesc(current);
			console.aborted = false;
			ripUIEnsurePainted();
			if (newDesc !== null)
				changes.extdesc = newDesc;
		}
		else if (action === "close")
		{
			var isChanged = changes.hasOwnProperty("extdesc");
			for (var i = 0; i < fields.length; ++i)
				isChanged = isChanged || (fields[i].value !== items[i].value);
			if (!isChanged || !bbs.online || ripUIConfirm("Edit File Information", "Discard your changes?", "warning", false))
				break;
		}
		else if (action === "save")
		{
			var errorField = -1;
			var errorMsg = "";
			for (var i = 0; i < fields.length && errorField < 0; ++i)
			{
				var value = trimSpaces(fields[i].value, true, false, true);
				delete changes[items[i].prop];
				if (fields[i].value === items[i].value)
					continue;
				if (items[i].prop === "name" && (value.length === 0 || /[\\\/:*?"<>|]/.test(value)))
				{
					errorField = i;
					errorMsg = "That can't be used as a filename.";
				}
				else if (items[i].prop === "added")
				{
					var date = parseDateAndTime(value);
					if (date === null)
					{
						errorField = i;
						errorMsg = "That isn't a valid date & time.  It should look like this:\n" + items[i].value;
					}
					else
						changes.added = date;
				}
				else if (items[i].keys)
					changes[items[i].prop] = (value.length > 0 ? parseInt(value, 10) : 0);
				else
					changes[items[i].prop] = value;
			}
			if (errorField >= 0)
			{
				ripUIShowMessage(errorMsg);
				setFocus(errorField);
			}
			else
				result = changes;
		}
	}
	win.close();
	return result;
}

// Parses a date & time
//
// Parameters:
//  pText: The text, in the format "YYYY-MM-DD HH:MM"
//
// Return value: The time as a number (time_t), or null if it isn't valid
function parseDateAndTime(pText)
{
	var match = /^(\d{4})-(\d{1,2})-(\d{1,2}) +(\d{1,2}):(\d{2})$/.exec(pText);
	if (match === null)
		return null;
	var nums = match.slice(1).map(function(pNum) { return parseInt(pNum, 10); });
	var date = new Date(nums[0], nums[1] - 1, nums[2], nums[3], nums[4], 0);
	// An invalid date (such as February 30) turns into a different one
	if (nums[0] < 1970 || date.getMonth() !== nums[1] - 1 || date.getDate() !== nums[2] || nums[3] > 23 || nums[4] > 59)
		return null;
	return Math.floor(date.getTime() / 1000);
}

// Displays the help window
//
// Return value: An object with values to indicate status & screen refresh actions; see
//               getDefaultActionRetObj() in ddfilelister.js for details.
function displayHelpScreen_RIP()
{
	var COLS = 70;
	var KEY_COLS = 20;
	var rows = [];
	var addHeading = function(pText) {
		if (rows.length > 0)
			rows.push(ripUIRow([], COLS));
		rows.push(ripUIRow([" " + pText, RIPUI_WHITE], COLS, RIPUI_BLUE));
	};
	var addText = function(pText) {
		ripUIWrap(pText, COLS).forEach(function(pLine) { rows.push(ripUIRow([pLine, RIPUI_BLACK], COLS)); });
	};
	var addKey = function(pKey, pText) {
		ripUIWrap(pText, COLS - KEY_COLS).forEach(function(pLine, pIndex) {
			rows.push(ripUIRow([ripUIPad(pIndex === 0 ? " " + pKey : "", KEY_COLS), RIPUI_BLUE, pLine, RIPUI_BLACK], COLS));
		});
	};
	addHeading("Digital Distortion File Lister " + LISTER_VERSION + " (" + LISTER_DATE + ")");
	if (isDoingFileSearch())
		addText("This is the list of files that were found.");
	else
	{
		var names = getLibAndDirNames(gDirCode);
		addText("Library: " + ripUIMsgText(names.libDesc));
		addText("Directory: " + ripUIMsgText(names.dirDesc));
	}
	addText(gFileList.length === 1 ? "There is 1 file in the list." : "There are " + numWithCommas(gFileList.length) + " files in the list.");
	addHeading("What you can do");
	addKey("I", "Info: See all of the information about the file, including its extended description");
	addKey("V", "View: View the contents of the file");
	addKey("B", "Batch: Add the file(s) to your batch download queue");
	addKey("D", "Download: Download the file now");
	addKey("E", user.is_sysop ? "Edit: Edit the information about the file" : "Edit: Edit the information about a file that you uploaded");
	if (user.is_sysop)
	{
		addKey("M", "Move: Move the file(s) to another directory");
		addKey("Delete", "Delete: Delete the file(s)");
	}
	if (userCanEnableExtendedDescriptions())
		addKey("X", "Ext Desc: Turn extended descriptions on or off (now " + (extendedDescEnabled() ? "on" : "off") + ")");
	addKey("?", "Help: Show this window");
	addKey("Q or ESC", "Quit: Go back to the BBS");
	addKey("Ctrl-C", "Abort (also stops searching)");
	addHeading("Using the keyboard");
	addKey("Up, Down", "Choose a file");
	addKey("Page Up, Page Down", "Go up or down a page");
	addKey("Home, End", "Go to the first or last file");
	addKey("Space", "Select or unselect the file.  If files are selected, then Batch" + (user.is_sysop ? ", Move, and Delete are" : " is") + " for all of them.");
	addKey("Left, Right", "Choose a button");
	addKey("Enter", "Use the chosen button, which has a blue edge");
	addHeading("Using the mouse");
	addText("Click a file to choose it, and click it again to see its information.  Click the box to the left of a file to select it.  "
	        + "The scrollbar can be clicked or dragged.  The box at the left of a yellow tab closes the window.");
	ripUIRunList({
		title: "Help",
		cols: COLS,
		maxRows: 26,
		rowHeight: 10,
		count: function() { return rows.length; },
		item: function(pIndex) { return rows[pIndex]; },
		sel: -1,
		buttons: [{ id: "close", label: "Close", key: "C" }]
	});
	return getDefaultActionRetObj();
}
