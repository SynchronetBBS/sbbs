/* This contains the RIP user interface for SlyEdit, for terminals that support
 * RIPscrip graphics (such as SyncTERM in RIP mode).  The look is inspired by
 * BeOS and Haiku: Yellow window tabs, beveled gray controls, and a blue desktop.
 *
 * This file is only loaded when the user's terminal supports RIP and the user
 * has the RIP setting enabled (useRIPForRIPTerminal in the user settings).
 * EDITOR_STYLE is then "RIP".
 *
 * How the drawing works:
 *  - Text areas (the message, lists, text fields, the status bar) are RIPUIGrid
 *    objects.  A grid remembers which character is in each cell on the screen, so
 *    when its text changes, only the cells that are different are sent.
 *  - The editing code in SlyEdit.js doesn't draw the message itself in this style.
 *    Before waiting for a key, the edit loop calls getRIPEditKey(), which shows
 *    the current state of gEditLines.  If the user is typing faster than the
 *    screen is drawn, the drawing waits until there is no more input.
 *  - When a window closes, only what was behind it is drawn again.
 *  - There are only 1 or 2 mouse fields on the screen at a time.  They send the
 *    mouse coordinates, and the script figures out what was clicked.  Thus, opening
 *    a window doesn't require sending a mouse field for each of its controls.
 *
 * Some RIPscrip/SyncTERM details that affect the code below:
 *  - The terminal may stretch the 350 rows of RIP graphics to a taller screen (such
 *    as 480 rows), which can leave an unpainted row between two bars that only
 *    touch.  Therefore, stacked bars of the same color overlap by a row.
 *  - The "off" pixels of a line pattern are left alone, so shading is done with
 *    patterned lines rather than fill patterns.
 *  - A black outline of a filled polygon isn't drawn, so it's sent separately.
 */

"use strict";

if (typeof(require) === "function")
{
	require("sbbsdefs.js", "K_NOCRLF");
	require("rip_lib.js", "RIPWindow");
	require("rip_scrollbar.js", "RIPScrollbar");
	require("slyedit_misc.js", "gUserSettingsFilename");
}
else
{
	load("sbbsdefs.js");
	load("rip_lib.js");
	load("rip_scrollbar.js");
	load("slyedit_misc.js");
}

///////////////////////////////////////////////////////////////////////////////////
// Colors & the palette

var RIPUI_BLACK   = RIP_COLOR_BLACK;
var RIPUI_BLUE    = RIP_COLOR_BLUE;       // Changed to a softer blue
var RIPUI_GREEN   = RIP_COLOR_GREEN;
var RIPUI_CYAN    = RIP_COLOR_CYAN;
var RIPUI_RED     = RIP_COLOR_RED;
var RIPUI_BROWN   = RIP_COLOR_BROWN;
var RIPUI_GRAY    = RIP_COLOR_LT_GRAY;
var RIPUI_DKGRAY  = RIP_COLOR_DK_GRAY;
var RIPUI_SKY     = RIP_COLOR_LT_BLUE;    // Changed to sky blue
var RIPUI_LTGREEN = RIP_COLOR_LT_GREEN;
var RIPUI_LTCYAN  = RIP_COLOR_LT_CYAN;
var RIPUI_LTRED   = RIP_COLOR_LT_RED;
var RIPUI_AMBER   = RIP_COLOR_LT_MAGENTA; // Changed to amber.  Use ripUIAmber() to get it.
var RIPUI_YELLOW  = RIP_COLOR_YELLOW;
var RIPUI_WHITE   = RIP_COLOR_WHITE;

// Values from the 64-color EGA palette for the colors that are changed
var RIPUI_PALETTE = {
	blue: 17, sky: 43, amber: 38,          // 0055AA, 55AAFF, FFAA00
	origBlue: 1, origSky: 57, origAmber: 61
};

// Character attributes for the grids: The text color + the background color * 16
var RIPUI_ATTR_PAGE  = RIPUI_BLACK + RIPUI_WHITE * 16;
var RIPUI_ATTR_QUOTE = RIPUI_BLUE + RIPUI_WHITE * 16;
var RIPUI_ATTR_SEL   = RIPUI_WHITE + RIPUI_BLUE * 16;
var RIPUI_ATTR_DIM   = RIPUI_DKGRAY + RIPUI_WHITE * 16;

// Synchronet attribute code letters -> RIP color numbers
var RIPUI_CTRLA_FG = { K: 0, B: 1, G: 2, C: 3, R: 4, M: 5, Y: 6, W: 7 };
var RIPUI_CTRLA_BG = { "0": 0, "1": 4, "2": 2, "3": 6, "4": 1, "5": 5, "6": 3, "7": 7 };
// For showing colored text that was made for a black screen on a white page
var RIPUI_WHITE_PAGE_COLORS = [
	RIPUI_BLACK, RIPUI_BLUE, RIPUI_GREEN, RIPUI_BLACK, RIPUI_RED, RIPUI_RED, RIPUI_BROWN, RIPUI_BLACK,
	RIPUI_DKGRAY, RIPUI_BLUE, RIPUI_GREEN, RIPUI_BLUE, RIPUI_RED, RIPUI_RED, RIPUI_BROWN, RIPUI_BLACK
];

///////////////////////////////////////////////////////////////////////////////////
// Screen layout (in pixels; the RIP screen is 640x350)

var RIPUI_BODY_Y    = 18;  // The top of the main window's body, below its tab
var RIPUI_MENU_Y    = 20;  // Menu bar
var RIPUI_MENU_H    = 14;
var RIPUI_TOOL_Y    = 36;  // Toolbar
var RIPUI_TOOL_H    = 22;
var RIPUI_HEADER_Y  = 60;  // To, from, subject, etc.
var RIPUI_HEADER_ROW_H = 13;
var RIPUI_DOC_Y0    = 87;  // The frame around the message
var RIPUI_DOC_Y1    = 330;
var RIPUI_DOC_ROWS  = 24;
var RIPUI_ROW_H     = 10;  // The height of a row of text
var RIPUI_STATUS_Y  = 333; // Status bar
var RIPUI_TAB_H     = 16;  // The height of the title tab of a window
var RIPUI_BUTTON_H  = 20;
var RIPUI_SCROLLBAR_W = 14;

// What the mouse fields send first.  This isn't used by anything else in SlyEdit.
var RIPUI_CLICK_PREFIX = "\x1f"; // Ctrl-_

// The input mode for windows
var RIPUI_KEY_MODE = K_NOCRLF|K_NOSPIN|K_NOECHO;

// The state of the RIP user interface
var gRIPUI = {
	active: false,           // Whether the RIP screen is displayed now
	needPaint: true,         // Whether everything has to be drawn
	wide: false,             // Whether the edit area is 80 columns wide, without a scrollbar
	colorPage: false,        // Whether the message is shown on black, with its real colors
	pen: null,               // The RIPUIPen that is used for everything
	doc: null,               // The RIPUIGrid for the message
	status: null,            // The RIPUIGrid for the status bar
	statusMsg: "",           // A message to display in the status bar
	lateDraws: [],           // Controls that have to be drawn when there is no more input waiting (see ripUIDrawControl())
	scrollbar: null,         // The RIPScrollbar for the message
	docRows: RIPUI_DOC_ROWS, // The number of rows that aren't covered by the quote window
	topLineIdx: 0,           // The index of the message line at the top
	position: "",            // The cursor position text in the status bar
	insertMode: "INS",
	toolbar: [],
	menus: [],
	menuToOpen: 0,           // The index of the menu to open first
	windows: [],             // The open windows, with the top one last
	cursorRow: -1,           // Where the last RIP commands left the text cursor
	cursorColumn: -1,
	curpos: null,            // The edit loop's cursor position
	cursorMoved: false,      // Whether the mouse moved the cursor since the last key
	menuAction: -1,          // An ESC_MENU_* code to use instead of opening the menu
	shownTray: "",           // What is displayed in some parts of the screen
	shownSubject: "",
	highlight: null,         // Text to highlight in the message: { line, col, len }
	pendingKeys: [],         // Keys that getRIPEditKey() should return
	skippedDraws: 0,
	oldSysStatus: 0,
	exitFnSet: false,
	savedGeometry: null      // The edit area's size for the other styles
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
// characters, they're represented by RIPUI_SYMBOL_BASE + the code (see ripUIPlainText()).
var RIPUI_SYMBOL_BASE = 0xe000;
var RIPUI_FONT_LOW =
	"00000000000000007e81a581bd99817e7effdbffc3e7ff7e6cfefefe7c38100010387cfe7c381000387c38fefe7c387c" +
	"1010387cfe7c387c0000183c3c180000ffffe7c3c3e7ffff003c664242663c00ffc399bdbd99c3ff0f070f7dcccccc78" +
	"3c6666663c187e183f333f303070f0e07f637f636367e6c0995a3ce7e73c5a9980e0f8fef8e08000020e3efe3e0e0200" +
	"183c7e18187e3c1866666666660066007fdbdb7b1b1b1b003e63386c6c38cc78000000007e7e7e00183c7e187e3c18ff" +
	"183c7e1818181800181818187e3c180000180cfe0c180000003060fe603000000000c0c0c0fe0000002466ff66240000" +
	"00183c7effff000000ffff7e3c1800000010386cc6c6fe00";
var RIPUI_SYMBOLS = "\u263a\u263b\u2665\u2666\u2663\u2660\u2022\u25d8\u25cb\u25d9\u2642\u2640\u266a\u266b\u263c" +
                    "\u25ba\u25c4\u2195\u203c\xb6\xa7\u25ac\u21a8\u2191\u2193\u2192\u2190\u221f\u2194\u25b2\u25bc";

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

// Returns the color to use for amber.  When the message has colors, the palette has
// the original light magenta in its place.
function ripUIAmber()
{
	return (gRIPUI.colorPage ? RIPUI_YELLOW : RIPUI_AMBER);
}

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

// Makes text that can be displayed in the RIP font: Removes attribute codes,
// replaces control characters with spaces, and converts Unicode characters to CP437.
//
// Parameters:
//  pText: The text, in the format of the message lines (see cp437ToEditText() in
//         slyedit_misc.js).  Text from files should be converted with fileTextToEditText() first.
//
// Return value: The converted text.  Other than attribute codes, it has the same length.
function ripUIPlainText(pText)
{
	var text = (typeof(pText) === "string" ? pText : String(pText));
	if (/[\x00-\x1f\x7f]/.test(text))
		text = text.replace(/\x01./g, "").replace(/[\x00-\x1f\x7f]/g, " ");
	// For UTF-8 terminals, the text can have symbols that CP437 has as control characters
	if (gUserConsoleSupportsUTF8 && /[^\x00-\x7f]/.test(text))
	{
		text = text.replace(/[\xa7\xb6\u2022-\u266b]/g, function(pChar) {
			var idx = (pChar === "\u2302" ? 126 : RIPUI_SYMBOLS.indexOf(pChar));
			return (idx < 0 ? pChar : String.fromCharCode(RIPUI_SYMBOL_BASE + idx + 1));
		});
		// Convert the rest to CP437
		var parts = text.match(/[\ue000-\ue07f]+|[^\ue000-\ue07f]+/g);
		for (var i = 0; i < parts.length; ++i)
		{
			if (!/[\ue000-\ue07f]/.test(parts[i]))
				parts[i] = editTextToCP437(parts[i]);
		}
		text = parts.join("");
	}
	return text.replace(/[^\x00-\xff\ue000-\ue07f]/g, "?");
}

// Converts text from a file or the BBS configuration to CP437, for use with format() (which
// only supports 8-bit characters).  Use cp437ToEditText() on the result before displaying it.
//
// Parameters:
//  pText: The text, which can be UTF-8 or CP437
//
// Return value: The CP437 text
function ripUIFileText(pText)
{
	return editTextToCP437(fileTextToEditText(pText));
}

// Shortens text if it's too long, with 2 periods at the end
//
// Parameters:
//  pText: The text
//  pMaxLen: The maximum length
//
// Return value: The CP437 text
function ripUIShorten(pText, pMaxLen)
{
	var text = ripUIPlainText(pText);
	if (text.length <= pMaxLen)
		return text;
	return text.substr(0, Math.max(0, pMaxLen - 2)) + "..";
}

// Creates an object to keep track of the color while reading attribute codes
//
// Return value: The object, for the normal attribute
function RIPUIAttrState()
{
	this.reset();
}
RIPUIAttrState.prototype.reset = function()
{
	this.fore = 7;
	this.high = false;
	this.blink = false;
	this.back = 0;
};
// Changes the color according to the attribute codes in a string
//
// Parameters:
//  pCodes: A string with Synchronet attribute codes.  Anything else is ignored.
RIPUIAttrState.prototype.apply = function(pCodes)
{
	for (var i = pCodes.indexOf("\x01"); i >= 0 && i + 1 < pCodes.length; i = pCodes.indexOf("\x01", i + 2))
	{
		var code = pCodes.charAt(i + 1).toUpperCase();
		if (RIPUI_CTRLA_FG.hasOwnProperty(code))
			this.fore = RIPUI_CTRLA_FG[code];
		else if (RIPUI_CTRLA_BG.hasOwnProperty(code))
			this.back = RIPUI_CTRLA_BG[code];
		else if (code === "N")
			this.reset();
		else if (code === "H")
			this.high = true;
		else if (code === "I")
			this.blink = true;
	}
};
// Returns whether this is the normal attribute
RIPUIAttrState.prototype.isNormal = function()
{
	return (this.fore === 7 && !this.high && !this.blink && this.back === 0);
};
// Returns the attribute for a grid, for text on black
RIPUIAttrState.prototype.gridAttr = function()
{
	return this.fore + (this.high ? 8 : 0) + this.back * 16;
};

// Converts a line of text with attribute codes to text & attributes for a white grid
//
// Parameters:
//  pLine: The text, which may have attribute codes
//  pCols: The number of columns
//  pState: A RIPUIAttrState, which is updated
//
// Return value: An object with the properties c (text) and a (attributes)
function ripUIColoredRow(pLine, pCols, pState)
{
	var parts = pLine.split("\x01");
	var chars = "";
	var attrs = "";
	for (var i = 0; i < parts.length; ++i)
	{
		var text = parts[i];
		if (i > 0)
		{
			pState.apply("\x01" + text.charAt(0));
			text = text.substr(1);
		}
		var color = RIPUI_WHITE_PAGE_COLORS[pState.fore + (pState.high ? 8 : 0)];
		chars += ripUIPlainText(text);
		attrs += charStr(String.fromCharCode(color + RIPUI_WHITE * 16), text.length);
	}
	var padding = charStr(" ", pCols - chars.length);
	return {
		c: (chars + padding).substr(0, pCols),
		a: (attrs + charStr(String.fromCharCode(RIPUI_ATTR_PAGE), pCols - attrs.length)).substr(0, pCols)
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
	save: function(g)
	{
		g.poly(RIPUI_BLUE, [2,2, 26,2, 29,5, 29,29, 2,29]);
		g.bar(RIPUI_SKY, 4, 4, 5, 27);
		g.box(RIPUI_WHITE, 8, 2, 23, 13);
		g.bar(RIPUI_DKGRAY, 17, 4, 20, 11);
		g.box(RIPUI_GRAY, 7, 18, 24, 29);
		if (g.big)
		{
			g.line(RIPUI_DKGRAY, 10, 22, 21, 22);
			g.line(RIPUI_DKGRAY, 10, 25, 21, 25);
		}
	},
	abort: function(g)
	{
		g.ball(RIPUI_RED, RIPUI_LTRED);
		g.poly(RIPUI_WHITE, [8,10, 10,8, 15,13, 20,8, 22,10, 17,15, 22,20, 20,22, 15,17, 10,22, 8,20, 13,15], true);
	},
	quote: function(g)
	{
		g.poly(RIPUI_WHITE, [4,3, 27,3, 29,5, 29,20, 27,22, 13,22, 6,29, 7,22, 4,22, 2,20, 2,5]);
		g.bar(RIPUI_BLUE, 7, 8, 24, 9);
		g.bar(RIPUI_BLUE, 7, 12, 21, 13);
		g.bar(RIPUI_BLUE, 7, 16, 16, 17);
	},
	find: function(g)
	{
		g.poly(RIPUI_BROWN, [17,21, 21,17, 30,26, 26,30]);
		g.oval(RIPUI_DKGRAY, true, 12, 12, 11, 11);
		g.oval(RIPUI_LTCYAN, true, 12, 12, 8, 8);
		g.line(RIPUI_WHITE, 7, 12, 12, 7);
	},
	spell: function(g)
	{
		g.page();
		g.bar(RIPUI_DKGRAY, 9, 11, 16, 12);
		g.bar(RIPUI_DKGRAY, 9, 16, 14, 17);
		g.poly(RIPUI_LTGREEN, [8,20, 12,16, 16,21, 26,10, 30,14, 16,29]);
	},
	color: function(g)
	{
		g.poly(RIPUI_WHITE, [3,13, 9,5, 19,3, 28,8, 29,16, 24,19, 19,18, 17,21, 19,26, 15,29, 7,26, 3,20]);
		g.oval(RIPUI_LTRED, false, 9, 12, 3, 3);
		g.oval(ripUIAmber(), false, 16, 8, 3, 3);
		g.oval(RIPUI_GREEN, false, 23, 12, 3, 3);
		g.oval(RIPUI_BLUE, false, 9, 20, 3, 3);
	},
	meme: function(g)
	{
		g.box(RIPUI_BROWN, 1, 4, 30, 27);
		g.line(ripUIAmber(), 2, 5, 29, 5);
		g.box(RIPUI_SKY, 4, 7, 27, 24);
		g.oval(RIPUI_YELLOW, false, 21, 12, 3, 3);
		g.poly(RIPUI_GREEN, [5,23, 12,13, 19,23], true);
		g.poly(RIPUI_LTGREEN, [14,23, 20,17, 26,23], true);
	},
	crossPost: function(g)
	{
		g.box(RIPUI_WHITE, 2, 9, 22, 23);
		g.line(RIPUI_DKGRAY, 3, 10, 12, 17);
		g.line(RIPUI_DKGRAY, 12, 17, 21, 10);
		g.poly(RIPUI_LTGREEN, [15,16, 22,16, 22,11, 31,20, 22,29, 22,24, 15,24]);
	},
	settings: function(g)
	{
		g.poly(RIPUI_GRAY, [13,2, 18,2, 19,6, 23,4, 27,8, 25,12, 29,13, 29,18, 25,19, 27,23, 23,27, 19,25, 18,29, 13,29,
		                    12,25, 8,27, 4,23, 6,19, 2,18, 2,13, 6,12, 4,8, 8,4, 12,6]);
		g.oval(RIPUI_BLUE, true, 15, 15, 6, 6);
		g.oval(RIPUI_SKY, false, 14, 14, 2, 2);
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
		g.poly(ripUIAmber(), [15,2, 17,2, 30,27, 29,29, 2,29, 1,27]);
		g.poly(RIPUI_YELLOW, [16,6, 26,26, 5,26], true);
		g.bar(RIPUI_BLACK, 15, 12, 17, 20);
		g.bar(RIPUI_BLACK, 15, 23, 17, 25);
	},
	pencil: function(g)
	{
		g.page();
		g.line(RIPUI_SKY, 9, 11, 17, 11);
		g.line(RIPUI_SKY, 9, 15, 15, 15);
		g.line(RIPUI_SKY, 9, 19, 12, 19);
		g.poly(ripUIAmber(), [24,8, 29,13, 17,26, 12,21]);
		g.line(RIPUI_YELLOW, 24, 10, 14, 21);
		g.poly(RIPUI_LTRED, [24,8, 27,5, 31,9, 29,13]);
		g.poly(RIPUI_WHITE, [12,21, 17,26, 10,28]);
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

// Draws a yellow window tab, like BeOS has
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0: The upper-left corner
//  pY1: The bottom
//  pTitle: The title
//
// Return value: The X coordinate of the right side
function ripUIDrawTab(pPen, pX0, pY0, pY1, pTitle)
{
	var x1 = pX0 + 32 + pTitle.length * 8;
	if (gRIPUI.colorPage)
		pPen.bar(RIPUI_YELLOW, pX0 + 1, pY0 + 1, x1 - 1, pY1);
	else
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
	return x1;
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

// Waits for a key or a mouse click
//
// Parameters:
//  pMode: Optional - The input mode for console.getkey()
//
// Return value: An object with the following properties:
//               type: "key", "click", or "thumb" (when a scrollbar thumb was dragged)
//               key: For a key, the key (which can be null or blank, if the input timed out or the
//                    user is no longer online)
//               x and y: For the other types, the position of the mouse pointer
function ripUIGetEvent(pMode)
{
	while (true)
	{
		if (!ripUIInputWaiting())
			ripUIDoLateDraws();
		var key = console.getkey(typeof(pMode) === "number" ? pMode : RIPUI_KEY_MODE);
		// If Synchronet displayed something while waiting (such as a warning about the time
		// left), then it's on top of the graphics
		if (console.current_row !== gRIPUI.cursorRow || console.current_column !== gRIPUI.cursorColumn)
			ripUIRepaintAll();
		if (key !== RIPUI_CLICK_PREFIX)
			return { type: "key", key: key };
		// The mouse fields send a letter and two 4-digit coordinates after the prefix.
		// What the warning about inactivity puts in the input buffer is also read here.
		var type = console.inkey(K_NONE, 500);
		if (type === "R")
		{
			ripUIRepaintAll();
			continue;
		}
		if (type !== "C" && type !== "T")
			continue;
		var digits = "";
		while (digits.length < 8)
		{
			var digit = console.inkey(K_NONE, 500);
			if (typeof(digit) !== "string" || !/^[0-9]$/.test(digit))
				break;
			digits += digit;
		}
		if (digits.length === 8)
			return { type: (type === "T" ? "thumb" : "click"), key: "", x: parseInt(digits.substr(0, 4), 10), y: parseInt(digits.substr(4), 10) };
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
// RIPUIWindow: A window on top of the editor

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
	this.y = (typeof(pY) === "number" ? pY : Math.max(20, Math.floor((350 - pHeight) / 2) + 14));
	// Don't cover the status bar
	if (this.y + pHeight > RIPUI_DOC_Y1)
		this.y = Math.max(0, RIPUI_DOC_Y1 - pHeight);
	this.bodyY = this.y + (this.title.length > 0 ? RIPUI_TAB_H : 0);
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
//            (an uppercase key that does the same as the button)
//  pFocus: The index of the button that has the keyboard focus, or -1 for none
RIPUIWindow.prototype.addButtons = function(pButtons, pFocus)
{
	var x = this.x + this.w - 6;
	for (var i = pButtons.length - 1; i >= 0; --i)
	{
		var button = pButtons[i];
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
		ripUIDrawTab(pPen, this.x, this.y, this.bodyY, this.title);
	pPen.bar(RIPUI_GRAY, this.x, this.bodyY, x1, y1);
	pPen.frame(RIPUI_DKGRAY, this.x, this.bodyY, x1, y1);
	pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, this.x + 1, this.bodyY + 1, x1 - 1, y1 - 1);
	if (this.onPaint)
		this.onPaint(pPen);
	for (var i = 0; i < this.buttons.length; ++i)
		ripUIDrawButton(pPen, this.buttons[i], i === this.focus);
};

// Opens the window and draws it
RIPUIWindow.prototype.open = function()
{
	ripUIDoLateDraws(); // For the window behind this one
	ripUIEnsurePainted();
	// If the user typed something quickly, it might not be on the screen yet
	if (gRIPUI.skippedDraws > 0 && gRIPUI.windows.length === 0)
	{
		gRIPUI.skippedDraws = 0;
		syncRIPScreen(gRIPUI.curpos, gRIPUI.highlight, true);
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
	pen.raw(ripUIMouseFields(windows.length > 0 ? windows[windows.length-1].scrollbar : gRIPUI.scrollbar));
	pen.flush();
}

///////////////////////////////////////////////////////////////////////////////////
// RIPUIList: A scrolling list of items in a window

// Constructor for a list.  The caller can set the following functions:
//  count(): Returns the number of items
//  item(pIndex): Returns an object for an item, with the following properties:
//    text: The text (or a & c from a grid row, for text with colors)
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
	while (this.value.length - start > this.cols)
	{
		var spaceIdx = this.value.lastIndexOf(" ", start + this.cols);
		start = (spaceIdx > start ? spaceIdx + 1 : start + this.cols);
		this.lineStarts.push(start);
	}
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
		this.grid.setCursor(pPen, 0, this.pos - this.first, false);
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
	this.grid.setCursor(pPen, line - this.first, Math.min(this.cols, this.pos - this.lineStarts[line]), false);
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
				if (line >= 0 && line < this.lineStarts.length)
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
			case BACKSPACE:
			case KEY_DEL:
				if (this.isNew)
				{
					this.value = "";
					this.pos = 0;
				}
				// Some terminals send a delete for the backspace key
				else if (key === BACKSPACE || this.pos === this.value.length)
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
				if (key.length !== 1 || !isPrintableChar(key))
					return false;
				key = cp437ToEditText(key);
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
// The main screen

// Changes the edit area (gEditTop, etc.) to the size of the one on the RIP screen.
// The size for the other styles is saved, for restoreGeometryFromRIP().
//
// Parameters:
//  pWide: Boolean - True for 79 columns of text without a scrollbar, or false for 76
//         columns with a scrollbar.
function setRIPGeometry(pWide)
{
	if (gRIPUI.savedGeometry === null)
	{
		gRIPUI.savedGeometry = {
			editTop: gEditTop, editBottom: gEditBottom, editLeft: gEditLeft, editRight: gEditRight,
			editWidth: gEditWidth, editHeight: gEditHeight,
			formatStr: gFormatStr, formatStrWithAttr: gFormatStrWithAttr
		};
	}
	gRIPUI.wide = pWide;
	gEditTop = 1;
	gEditBottom = RIPUI_DOC_ROWS;
	gEditLeft = 1;
	gEditRight = (pWide ? 80 : 77); // The last column is only for the cursor
	gEditWidth = gEditRight;
	gEditHeight = RIPUI_DOC_ROWS;
	gFormatStr = "%-" + gEditWidth + "s";
	gFormatStrWithAttr = "%s%-" + gEditWidth + "s";
	gRIPUI.doc = new RIPUIGrid(pWide ? 3 : 6, RIPUI_DOC_Y0 + 2, gEditWidth, RIPUI_DOC_ROWS, RIPUI_ROW_H,
	                           gRIPUI.colorPage ? RIPUI_BLACK : RIPUI_WHITE);
	gRIPUI.doc.maxX = (pWide ? 637 : 621);
	gRIPUI.scrollbar = (pWide ? null : ripUICreateScrollbar(623, RIPUI_DOC_Y0 + 1, RIPUI_DOC_Y1 - RIPUI_DOC_Y0 - 1));
	gRIPUI.needPaint = true;
}

// Changes the edit area back to the size for the other styles
function restoreGeometryFromRIP()
{
	var saved = gRIPUI.savedGeometry;
	if (saved === null)
		return;
	gEditTop = saved.editTop;
	gEditBottom = saved.editBottom;
	gEditLeft = saved.editLeft;
	gEditRight = saved.editRight;
	gEditWidth = saved.editWidth;
	gEditHeight = saved.editHeight;
	gFormatStr = saved.formatStr;
	gFormatStrWithAttr = saved.formatStrWithAttr;
	gRIPUI.savedGeometry = null;
}

// Changes to the wider edit area if there are lines that need it.  This doesn't change
// back to the other one, since lines might have been wrapped to the wider size.
//
// Parameters:
//  pLines: Optional - An array of strings to check.  If this isn't given, then
//          the lines of the message are checked.
function useWideRIPLayoutIfNeeded(pLines)
{
	if (gRIPUI.wide)
		return;
	var NORMAL_WIDTH = 76;
	var needsWide = (gJustEditingAFile && !pLines);
	var lines = (pLines ? pLines : gEditLines);
	for (var i = 0; i < lines.length && !needsWide; ++i)
	{
		if (typeof(lines[i]) === "string")
			needsWide = (ripUIPlainText(lines[i]).length > NORMAL_WIDTH);
		else if (lines[i])
			needsWide = (lines[i].text.length > NORMAL_WIDTH && lines[i].screenLength() > NORMAL_WIDTH);
	}
	if (needsWide)
		setRIPGeometry(true);
}

// Shows the normal text screen, for something that can't be done with graphics.  The
// RIP screen will be drawn again when it's needed.  This does nothing if
// the text screen is displayed already.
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
	console.line_counter = 0;
}

// Returns the toolbar buttons that are available, with their positions
function ripUIBuildToolbar()
{
	var buttons = [{ label: "Save", icon: "save", key: CTRL_Z }];
	if (gUseQuotes)
		buttons.push({ label: "Quote", icon: "quote", key: gUserSettings.ctrlQQuote ? CTRL_Q : CTRL_Y });
	if (gConfigSettings.allowSpellCheck)
		buttons.push({ label: "Spell", icon: "spell", key: CTRL_R });
	if (gConfigSettings.allowColorSelection)
		buttons.push({ label: "Color", icon: "color", key: CTRL_K });
	buttons.push({ label: "Meme", icon: "meme", action: ESC_MENU_INSERT_MEME });
	if (gCanCrossPost)
		buttons.push({ label: "X-Post", icon: "crossPost", key: CTRL_C });
	if (gConfigSettings.allowUserSettings)
		buttons.push({ label: "Setup", icon: "settings", key: CTRL_U });
	buttons.push({ label: "Help", icon: "help", key: CTRL_L });
	buttons.push({ label: "Abort", icon: "abort", key: CTRL_A });
	var x = 4;
	for (var i = 0; i < buttons.length; ++i)
	{
		buttons[i].x = x;
		buttons[i].y = RIPUI_TOOL_Y;
		buttons[i].w = buttons[i].label.length * 8 + 29;
		buttons[i].h = RIPUI_TOOL_H;
		x += buttons[i].w + 2;
	}
	// The abort button is away from the others
	buttons[buttons.length-1].x = 635 - buttons[buttons.length-1].w;
	return buttons;
}

// Returns the pull-down menus that are available.  Each item has text, hint (the hotkey), and either
// action (an ESC_MENU_* code) or key (a key for the edit loop).
function ripUIBuildMenus()
{
	var file = [{ text: "Save", hint: "Ctrl-Z", action: ESC_MENU_SAVE }];
	if (gCanCrossPost)
		file.push({ text: "Cross-post", hint: "Ctrl-C", action: ESC_MENU_CROSS_POST_MESSAGE });
	file.push({ text: "Upload a message", hint: "/UPLOAD", action: ESC_MENU_UPLOAD_MESSAGE });
	file.push({ text: "Abort", hint: "Ctrl-A", action: ESC_MENU_ABORT });
	var edit = [{ text: "Insert/overwrite", hint: "Ctrl-I", action: ESC_MENU_INS_OVR_TOGGLE }];
	if (gCanChangeSubject)
		edit.push({ text: "Subject", hint: "Ctrl-S", key: CTRL_S });
	if (gConfigSettings.allowColorSelection)
		edit.push({ text: "Color of the text", hint: "Ctrl-K", key: CTRL_K });
	edit.push({ text: "Delete line", hint: "Ctrl-D", key: CTRL_D });
	edit.push({ text: "Find text", hint: "Ctrl-W", action: ESC_MENU_FIND_TEXT });
	var tools = [];
	if (gUseQuotes)
		tools.push({ text: "Quote message", hint: gUserSettings.ctrlQQuote ? "Ctrl-Q" : "Ctrl-Y", key: gUserSettings.ctrlQQuote ? CTRL_Q : CTRL_Y });
	if (gConfigSettings.allowSpellCheck)
		tools.push({ text: "Spell checker", hint: "Ctrl-R", action: ESC_MENU_SPELL_CHECK });
	tools.push({ text: "Graphic character", hint: "Ctrl-G", action: ESC_MENU_HELP_GRAPHIC_CHAR });
	tools.push({ text: "Meme", hint: "/M", action: ESC_MENU_INSERT_MEME });
	if (gConfigSettings.enableTextReplacements)
		tools.push({ text: "Text replacements", hint: "Ctrl-T", action: ESC_MENU_LIST_TEXT_REPLACEMENTS });
	if (gConfigSettings.allowUserSettings)
		tools.push({ text: "User settings", hint: "Ctrl-U", key: CTRL_U });
	var menus = [{ title: "File", items: file }, { title: "Edit", items: edit }, { title: "Tools", items: tools }];
	if (user.is_sysop)
	{
		menus.push({ title: "SysOp", items: [
			{ text: "Import a file", hint: "Ctrl-O", action: ESC_MENU_SYSOP_IMPORT_FILE },
			{ text: "Export to a file", hint: "Ctrl-X", action: ESC_MENU_SYSOP_EXPORT_FILE }
		]});
	}
	menus.push({ title: "Help", items: [
		{ text: "Command list", hint: "Ctrl-L", action: ESC_MENU_HELP_COMMAND_LIST },
		{ text: "About " + EDITOR_PROGRAM_NAME, hint: "", action: ESC_MENU_HELP_PROGRAM_INFO }
	]});
	var x = 6;
	for (var i = 0; i < menus.length; ++i)
	{
		menus[i].x = x;
		menus[i].y = RIPUI_MENU_Y;
		menus[i].w = menus[i].title.length * 8 + 16;
		menus[i].h = RIPUI_MENU_H;
		x += menus[i].w;
	}
	return menus;
}

// Updates the toolbar, menus, and status bar after the user settings changed, since they
// have the hotkey for quoting
function updateRIPHotkeys()
{
	gRIPUI.toolbar = ripUIBuildToolbar();
	gRIPUI.menus = ripUIBuildMenus();
}

// Draws the title of a pull-down menu in the menu bar
//
// Parameters:
//  pPen: A RIPUIPen
//  pMenu: The menu from ripUIBuildMenus()
//  pIsOpen: Boolean - Whether the menu is open
function ripUIDrawMenuTitle(pPen, pMenu, pIsOpen)
{
	pPen.bar(pIsOpen ? RIPUI_BLUE : RIPUI_GRAY, pMenu.x, pMenu.y + 1, pMenu.x + pMenu.w - 1, pMenu.y + pMenu.h - 2);
	pPen.text(pIsOpen ? RIPUI_WHITE : RIPUI_BLACK, pMenu.x + 8, pMenu.y + 3, pMenu.title);
}

// Returns the text for the time at the upper-right of the screen
function ripUITrayText()
{
	return format("%5dm left  %s", Math.floor(bbs.time_left / 60), getCurrentTimeStr());
}

// The parts of the main screen other than the message.  Each has its area and a function
// to draw all of it.
var RIPUI_MAIN_PARTS = [
	// The title tab
	{ x0: 0, y0: 0, x1: 300, y1: 18, paint: function(pPen) {
		var title = EDITOR_PROGRAM_NAME + " " + EDITOR_VERSION;
		if (gJustEditingAFile)
			title += ": " + ripUIShorten(fileTextToEditText(gMsgSubj), 18);
		ripUIDrawTab(pPen, 0, 0, RIPUI_BODY_Y, title);
	}},
	// The Deskbar, with the time
	{ x0: 480, y0: 0, x1: 639, y1: 17, paint: function(pPen) {
		pPen.bar(RIPUI_GRAY, 480, 0, 639, 15);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, 480, 0, 639, 15);
		gRIPUI.shownTray = ripUITrayText();
		ripUIDrawField(pPen, -1, 482, 2, 636, 13);
		pPen.text(RIPUI_BLACK, 486, 4, gRIPUI.shownTray);
	}},
	// The edge of the window
	{ x0: 0, y0: RIPUI_BODY_Y, x1: 639, y1: 349, paint: function(pPen) {
		pPen.frame(RIPUI_DKGRAY, 0, RIPUI_BODY_Y, 639, 349);
		pPen.bevel(RIPUI_WHITE, RIPUI_DKGRAY, 1, RIPUI_BODY_Y + 1, 638, 348);
	}},
	{ x0: 2, y0: RIPUI_MENU_Y, x1: 637, y1: RIPUI_MENU_Y + RIPUI_MENU_H, paint: function(pPen) {
		pPen.bar(RIPUI_GRAY, 2, RIPUI_MENU_Y, 637, RIPUI_MENU_Y + RIPUI_MENU_H);
		for (var i = 0; i < gRIPUI.menus.length; ++i)
			ripUIDrawMenuTitle(pPen, gRIPUI.menus[i], false);
		pPen.line(RIPUI_DKGRAY, 2, RIPUI_MENU_Y + RIPUI_MENU_H, 637, RIPUI_MENU_Y + RIPUI_MENU_H);
	}},
	// To, from, subject, and area
	{ x0: 4, y0: RIPUI_HEADER_Y, x1: 636, y1: RIPUI_HEADER_Y + RIPUI_HEADER_ROW_H * 2 - 1, paint: function(pPen) {
		var toLabel = (gToName.length === 0 && gJustEditingAFile ? "File" : "To");
		ripUIDrawHeaderField(pPen, 0, 0, toLabel, toLabel === "File" ? gMsgSubj : gToName);
		ripUIDrawHeaderField(pPen, 1, 0, "From", gFromName);
		ripUIDrawHeaderField(pPen, 0, 1, "Subject", gMsgSubj);
		ripUIDrawHeaderField(pPen, 1, 1, "Area", gMsgArea);
		gRIPUI.shownSubject = gMsgSubj;
	}},
	// The scrollbar
	{ x0: 622, y0: RIPUI_DOC_Y0, x1: 637, y1: RIPUI_DOC_Y1, paint: function(pPen) {
		if (gRIPUI.scrollbar !== null)
			ripUIDrawScrollbar(pPen, gRIPUI.scrollbar, gEditLines.length, RIPUI_DOC_ROWS, gRIPUI.topLineIdx, true);
	}},
	// The status bar
	{ x0: 3, y0: RIPUI_STATUS_Y - 1, x1: 636, y1: 347, paint: function(pPen) {
		pPen.bar(RIPUI_GRAY, 3, RIPUI_STATUS_Y, 636, 347);
		pPen.bevel(RIPUI_DKGRAY, RIPUI_WHITE, 4, RIPUI_STATUS_Y - 1, 411, 347);
		pPen.bevel(RIPUI_DKGRAY, RIPUI_WHITE, 413, RIPUI_STATUS_Y - 1, 443, 347);
		pPen.bevel(RIPUI_DKGRAY, RIPUI_WHITE, 445, RIPUI_STATUS_Y - 1, 635, 347);
		gRIPUI.status.reset();
		ripUIDrawStatus(pPen);
	}}
];

// Draws one of the fields with the information about the message
//
// Parameters:
//  pPen: A RIPUIPen
//  pCol, pRow: Which field (0 or 1)
//  pLabel: The label
//  pValue: The text
function ripUIDrawHeaderField(pPen, pCol, pRow, pLabel, pValue)
{
	var x0 = (pCol === 0 ? 68 : 440);
	var numCols = (pCol === 0 ? 40 : 23);
	var y = RIPUI_HEADER_Y + pRow * RIPUI_HEADER_ROW_H;
	pPen.text(RIPUI_BLACK, x0 - 6 - pLabel.length * 8, y + 2, pLabel);
	ripUIDrawField(pPen, RIPUI_WHITE, x0, y, x0 + numCols * 8 + 7, y + RIPUI_HEADER_ROW_H - 2);
	pPen.text(pCol === 0 && pRow === 1 ? RIPUI_BLUE : RIPUI_BLACK, x0 + 4, y + 2, ripUIShorten(fileTextToEditText(pValue), numCols));
}

// Draws the parts of the status bar that changed
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawStatus(pPen)
{
	var MSG_COLS = 49;
	var text = gRIPUI.statusMsg;
	var attr = RIPUI_WHITE + RIPUI_BLUE * 16;
	if (text.length === 0)
	{
		attr = RIPUI_BLACK + RIPUI_GRAY * 16;
		text = "Esc Menu  ^Z Save  ^A Abort  ";
		if (gUseQuotes)
			text += (gUserSettings.ctrlQQuote ? "^Q" : "^Y") + " Quote  ";
		text += "^L Help";
	}
	// Update the message, insert mode, and position one at a time, so that drawing a change in two
	// of them doesn't also fill the lines between them
	var status = gRIPUI.status;
	var grayAttr = String.fromCharCode(RIPUI_BLACK + RIPUI_GRAY * 16);
	var chars = ripUIPad(text, MSG_COLS) + ripUIPad("  " + gInsertMode + "  " + gRIPUI.position, status.cols - MSG_COLS);
	var attrs = charStr(String.fromCharCode(attr), MSG_COLS) + charStr(grayAttr, status.cols - MSG_COLS);
	var partEnds = [MSG_COLS, MSG_COLS + 6, status.cols];
	for (var i = 0; i < partEnds.length; ++i)
	{
		var shown = status.shown[0];
		status.setRow(pPen, 0, chars.substr(0, partEnds[i]) + shown.c.substr(partEnds[i]),
		              attrs.substr(0, partEnds[i]) + shown.a.substr(partEnds[i]));
	}
}

// Displays a message in the status bar
//
// Parameters:
//  pText: The message, or a blank string for the normal text
//  pPauseMS: Optional - The number of milliseconds to display it.  If this isn't specified, the
//            message stays there until the next one.
function showRIPStatus(pText, pPauseMS)
{
	ripUIEnsurePainted();
	gRIPUI.statusMsg = pText;
	ripUIDrawStatus(gRIPUI.pen);
	gRIPUI.pen.flush();
	if (typeof(pPauseMS) === "number")
	{
		mswait(pPauseMS);
		showRIPStatus("");
	}
}

// Draws the page that the message is on, without the text
//
// Parameters:
//  pPen: A RIPUIPen
//  pX0, pY0, pX1, pY1: The part to draw
function ripUIDrawPage(pPen, pX0, pY0, pX1, pY1)
{
	var x0 = (gRIPUI.wide ? 1 : 4);
	var x1 = (gRIPUI.wide ? 638 : 623); // Of the page, not including the scrollbar
	pPen.bar(gRIPUI.doc.back, Math.max(pX0, x0 + 1), Math.max(pY0, RIPUI_DOC_Y0 + 1), Math.min(pX1, x1 - 1), Math.min(pY1, RIPUI_DOC_Y1 - 1));
	pPen.bevel(RIPUI_DKGRAY, RIPUI_WHITE, x0, RIPUI_DOC_Y0, gRIPUI.wide ? x1 : 637, RIPUI_DOC_Y1);
}

// Draws the whole screen, including any open windows
function ripUIPaintAll()
{
	var pen = gRIPUI.pen;
	pen.forget();
	if (!gRIPUI.active)
	{
		gRIPUI.active = true;
		gRIPUI.oldSysStatus = bbs.sys_status;
		bbs.sys_status |= SS_MOFF; // Messages from other nodes would be on top of the graphics
		if (!gRIPUI.exitFnSet)
		{
			gRIPUI.exitFnSet = true;
			js.on_exit("leaveRIPScreen()");
		}
		// SyncTERM can hold back clearing the text screen and then draw it over graphics that
		// arrive right after it.  Reading a pixel makes it finish that first.
		pen.raw(RIPGetImageNumeric(0, 0, 0, 0, 0) + RIPWriteMode(0) + RIPOnePaletteNumeric(RIPUI_BLUE, RIPUI_PALETTE.blue)
		        + RIPOnePaletteNumeric(RIPUI_SKY, RIPUI_PALETTE.sky));
	}
	gRIPUI.needPaint = false;
	gRIPUI.lateDraws = [];
	gRIPUI.toolbar = ripUIBuildToolbar();
	gRIPUI.menus = ripUIBuildMenus();
	pen.raw(RIPOnePaletteNumeric(RIPUI_AMBER, gRIPUI.colorPage ? RIPUI_PALETTE.origAmber : RIPUI_PALETTE.amber));
	pen.bar(RIPUI_BLUE, 0, 0, 639, RIPUI_BODY_Y);
	pen.bar(RIPUI_GRAY, 0, RIPUI_BODY_Y, 639, 349);
	for (var i = 0; i < RIPUI_MAIN_PARTS.length; ++i)
		RIPUI_MAIN_PARTS[i].paint(pen);
	for (var i = 0; i < gRIPUI.toolbar.length; ++i)
		ripUIDrawButton(pen, gRIPUI.toolbar[i], false);
	ripUIDrawPage(pen, 0, 0, 639, 349);
	gRIPUI.doc.reset();
	ripUIDrawDoc(pen);
	for (var i = 0; i < gRIPUI.windows.length; ++i)
		gRIPUI.windows[i].paint(pen);
	pen.raw(ripUIMouseFields(gRIPUI.windows.length > 0 ? gRIPUI.windows[gRIPUI.windows.length-1].scrollbar : gRIPUI.scrollbar));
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
	{
		ripUIUpdateState();
		ripUIPaintAll();
		gRIPUI.pen.flush();
	}
}

// Draws the parts of the main screen that are in an area, which a window was covering.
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
	if (pY0 < RIPUI_BODY_Y)
		pPen.bar(RIPUI_BLUE, pX0, pY0, pX1, Math.min(pY1, RIPUI_BODY_Y));
	// The message covers most of the window, so only fill what is above & below it with gray
	if (pY0 < RIPUI_DOC_Y0 && pY1 >= RIPUI_BODY_Y)
		pPen.bar(RIPUI_GRAY, pX0, Math.max(pY0, RIPUI_BODY_Y), pX1, Math.min(pY1, RIPUI_DOC_Y0));
	if (pY1 > RIPUI_DOC_Y1)
		pPen.bar(RIPUI_GRAY, pX0, Math.max(pY0, RIPUI_DOC_Y1), pX1, pY1);
	for (var i = 0; i < RIPUI_MAIN_PARTS.length; ++i)
	{
		var part = RIPUI_MAIN_PARTS[i];
		// The edge only has to be drawn if the area has an edge in it
		if (inArea(part.x0, part.y0, part.x1, part.y1) && !(part.y1 === 349 && pX0 > 1 && pX1 < 638 && pY0 > RIPUI_BODY_Y + 1 && pY1 < 348))
			part.paint(pPen);
	}
	for (var i = 0; i < gRIPUI.toolbar.length; ++i)
	{
		var button = gRIPUI.toolbar[i];
		if (inArea(button.x, button.y, button.x + button.w - 1, button.y + button.h - 1))
			ripUIDrawButton(pPen, button, false);
	}
	if (inArea(0, RIPUI_DOC_Y0, 639, RIPUI_DOC_Y1))
	{
		ripUIDrawPage(pPen, pX0, pY0, pX1, pY1);
		gRIPUI.doc.uncover(pPen, pX0, pY0, pX1, pY1);
	}
}

// Figures out what has to be displayed, from the variables of the editor: The line at the
// top, and whether the message has colors.
function ripUIUpdateState()
{
	if (gRIPUI.pen === null)
	{
		gRIPUI.pen = new RIPUIPen();
		gRIPUI.status = new RIPUIGrid(10, RIPUI_STATUS_Y, 77, 1, 14, RIPUI_GRAY);
	}
	if (gRIPUI.curpos === null)
		gRIPUI.curpos = { x: gEditLeft, y: gEditTop };
	var curpos = gRIPUI.curpos;
	// Keep the cursor in the part of the page that can be seen
	curpos.y = Math.max(gEditTop, Math.min(curpos.y, gEditTop + gRIPUI.docRows - 1));
	gRIPUI.topLineIdx = gEditLinesIndex - (curpos.y - gEditTop);
	if (gRIPUI.topLineIdx < 0)
	{
		gRIPUI.topLineIdx = 0;
		curpos.y = gEditTop + Math.max(0, gEditLinesIndex);
	}
	gRIPUI.position = format("Ln %d/%d Col %d", gEditLinesIndex + 1, Math.max(gEditLines.length, gEditLinesIndex + 1), curpos.x - gEditLeft + 1);

	// If the message has colors in it, then it's displayed on black, since colors are chosen for that
	var hasColors = false;
	var state = new RIPUIAttrState();
	var editLines = gEditLines;
	for (var i = 0; i < editLines.length && !hasColors; ++i)
	{
		var line = editLines[i];
		if (!line || (line.isQuoteLine && line.isAQuoteLine()))
			continue;
		for (var idx in line.attrs)
		{
			state.apply(line.attrs[idx]);
			hasColors = hasColors || !state.isNormal();
		}
	}
	if (hasColors !== gRIPUI.colorPage)
	{
		gRIPUI.colorPage = hasColors;
		gRIPUI.doc.setBackColor(hasColors ? RIPUI_BLACK : RIPUI_WHITE);
		gRIPUI.needPaint = true;
	}
}

// Draws what changed in the message
//
// Parameters:
//  pPen: A RIPUIPen
function ripUIDrawDoc(pPen)
{
	var doc = gRIPUI.doc;
	var normalAttr = (gRIPUI.colorPage ? RIPUI_GRAY : RIPUI_ATTR_PAGE);
	var quoteAttr = (gRIPUI.colorPage ? RIPUI_CYAN : RIPUI_ATTR_QUOTE);
	var state = new RIPUIAttrState();
	if (gRIPUI.colorPage)
		state.apply(getAllEditLineAttrsUntilLineIdx(gRIPUI.topLineIdx));
	for (var row = 0; row < doc.rows; ++row)
	{
		var lineIdx = gRIPUI.topLineIdx + row;
		var line = (lineIdx < gEditLines.length ? gEditLines[lineIdx] : null);
		var chars = doc.blankChars;
		var attrs = doc.blankAttrs;
		if (line)
		{
			var isQuote = isQuoteLine(gEditLines, lineIdx);
			if (line.text.length > 0)
				chars = ripUIPad(line.text, doc.cols);
			if (isQuote)
			{
				state.reset();
				attrs = charStr(String.fromCharCode(quoteAttr), doc.cols);
			}
			else if (!gRIPUI.colorPage)
				attrs = charStr(String.fromCharCode(normalAttr), doc.cols);
			else
			{
				// The background color is only for the text, not the rest of the row
				var textLen = Math.min(doc.cols, ripUIPlainText(line.text).length);
				var keys = (line.hasAttrs() ? line.getSortedAttrKeysArray() : []);
				attrs = "";
				for (var i = 0; i <= keys.length; ++i)
				{
					var end = (i < keys.length ? Math.min(keys[i], textLen) : textLen);
					attrs += charStr(String.fromCharCode(state.gridAttr()), end - attrs.length);
					if (i < keys.length)
						state.apply(line.attrs[keys[i]]);
				}
				attrs += charStr(String.fromCharCode(RIPUI_GRAY), doc.cols - attrs.length);
			}
			if (gRIPUI.highlight !== null && gRIPUI.highlight.line === lineIdx)
			{
				var start = Math.max(0, Math.min(gRIPUI.highlight.col, doc.cols));
				var length = Math.min(gRIPUI.highlight.len, doc.cols - start);
				attrs = attrs.substr(0, start) + charStr(String.fromCharCode(RIPUI_ATTR_SEL), length) + attrs.substr(start + length);
			}
		}
		if (row < gRIPUI.docRows)
			doc.setRow(pPen, row, chars, attrs);
		else
		{
			// It's behind the quote window, and will be drawn when that closes
			doc.want[row].c = chars;
			doc.want[row].a = attrs;
		}
	}
	doc.setCursor(pPen, gRIPUI.curpos.y - gEditTop, Math.min(gRIPUI.curpos.x - gEditLeft, doc.cols - 1), gInsertMode !== "INS");
}

// Shows the current state of the message, and everything else on the main screen that
// might have changed.  Only what is different from what is on the screen is sent.
//
// Parameters:
//  pCurpos: The position of the cursor, with x and y.  This is corrected if it's outside of
//           the message.
//  pHighlight: Optional - An object with the properties line (an index of a message line), col, and
//              len, for text to highlight
//  pDontSend: Optional boolean - Whether to leave the commands in gRIPUI.pen, to send them with others
function syncRIPScreen(pCurpos, pHighlight, pDontSend)
{
	gRIPUI.curpos = pCurpos;
	gRIPUI.highlight = (pHighlight ? pHighlight : null);
	ripUIUpdateState();
	var pen = gRIPUI.pen;
	if (gRIPUI.needPaint || !gRIPUI.active)
		ripUIPaintAll();
	else
	{
		ripUIDrawDoc(pen);
		if (gRIPUI.shownSubject !== gMsgSubj)
		{
			gRIPUI.shownSubject = gMsgSubj;
			ripUIDrawHeaderField(pen, 0, 1, "Subject", gMsgSubj);
		}
		var tray = ripUITrayText();
		if (tray !== gRIPUI.shownTray)
			RIPUI_MAIN_PARTS[1].paint(pen);
		ripUIDrawStatus(pen);
		if (gRIPUI.scrollbar !== null && gRIPUI.windows.length === 0)
		{
			if (ripUIDrawScrollbar(pen, gRIPUI.scrollbar, gEditLines.length, RIPUI_DOC_ROWS, gRIPUI.topLineIdx, false))
				pen.raw(ripUIMouseFields(gRIPUI.scrollbar));
		}
	}
	if (!pDontSend)
		pen.flush();
}

// Gets a key for the edit loop, after showing the current state of the message.  Mouse clicks are
// either handled here (such as to move the cursor) or translated to a key.
//
// Parameters:
//  pCurpos: The position of the cursor, with x and y.  This is changed if the user
//           moves the cursor with the mouse, along with gEditLinesIndex & gTextLineIndex.  In that
//           case, gRIPUI.cursorMoved is set to true.
//  pMode: The input mode for console.getkey()
//
// Return value: The key from console.getkey()
function getRIPEditKey(pCurpos, pMode)
{
	// When the user is typing faster than it can be shown, show it at least this often
	var MAX_SKIPPED_DRAWS = 40;
	gRIPUI.cursorMoved = false;
	while (true)
	{
		if (gRIPUI.pendingKeys.length > 0)
			return gRIPUI.pendingKeys.shift();
		if (!gRIPUI.needPaint && ripUIInputWaiting() && gRIPUI.skippedDraws < MAX_SKIPPED_DRAWS)
			++gRIPUI.skippedDraws;
		else
		{
			gRIPUI.skippedDraws = 0;
			syncRIPScreen(pCurpos);
		}
		var event = ripUIGetEvent(pMode);
		if (event.type === "key")
			return event.key;
		// A click is for what was on the screen
		if (gRIPUI.skippedDraws > 0)
		{
			gRIPUI.skippedDraws = 0;
			syncRIPScreen(pCurpos);
		}
		ripUIMainClick(event, pCurpos);
	}
}

// Handles a mouse click on the main screen, by moving the cursor or adding a key to
// gRIPUI.pendingKeys.
//
// Parameters:
//  pEvent: The event from ripUIGetEvent()
//  pCurpos: The position of the cursor, which is updated
function ripUIMainClick(pEvent, pCurpos)
{
	// The scrollbar
	if (gRIPUI.scrollbar !== null)
	{
		var newTop = ripUIScrollbarClick(gRIPUI.scrollbar, pEvent);
		if (newTop >= 0)
		{
			// Keep the cursor on the same line if it's still visible
			var line = Math.max(newTop, Math.min(gEditLinesIndex, newTop + RIPUI_DOC_ROWS - 1));
			ripUIMoveCursor(pCurpos, line, gTextLineIndex, newTop);
			return;
		}
	}
	if (pEvent.type !== "click")
		return;
	// The message
	if (pEvent.y > RIPUI_DOC_Y0 && pEvent.y < RIPUI_DOC_Y1)
	{
		var cell = gRIPUI.doc.cellAt(pEvent.x, Math.min(pEvent.y, RIPUI_DOC_Y1 - 3));
		if (cell !== null)
			ripUIMoveCursor(pCurpos, gRIPUI.topLineIdx + cell.row, cell.col, gRIPUI.topLineIdx);
		return;
	}
	for (var i = 0; i < gRIPUI.toolbar.length; ++i)
	{
		if (ripUIContains(gRIPUI.toolbar[i], pEvent.x, pEvent.y))
		{
			ripUIDoCommand(gRIPUI.toolbar[i]);
			return;
		}
	}
	for (var i = 0; i < gRIPUI.menus.length; ++i)
	{
		if (ripUIContains(gRIPUI.menus[i], pEvent.x, pEvent.y))
		{
			gRIPUI.menuToOpen = i;
			gRIPUI.pendingKeys.push(KEY_ESC);
			return;
		}
	}
	if (pEvent.y < RIPUI_BODY_Y && pEvent.x < 22)
		gRIPUI.pendingKeys.push(CTRL_A); // The close box
	else if (pEvent.x < 400 && pEvent.y >= RIPUI_HEADER_Y + RIPUI_HEADER_ROW_H && pEvent.y < RIPUI_DOC_Y0)
		gRIPUI.pendingKeys.push(CTRL_S); // The subject
	else if (pEvent.y > RIPUI_DOC_Y1 && pEvent.x >= 413 && pEvent.x <= 443)
		gRIPUI.pendingKeys.push(CTRL_I); // Insert/overwrite
}

// Does what a toolbar button or menu item is for, by adding a key for the edit loop
//
// Parameters:
//  pCommand: An object with key or action (an ESC_MENU_* code)
function ripUIDoCommand(pCommand)
{
	if (typeof(pCommand.key) === "string")
		gRIPUI.pendingKeys.push(pCommand.key);
	else
	{
		gRIPUI.menuAction = pCommand.action;
		gRIPUI.pendingKeys.push(KEY_ESC);
	}
}

// Moves the cursor to a position in the message
//
// Parameters:
//  pCurpos: The position of the cursor on the screen, which is updated
//  pLineIdx: The index of the line
//  pCol: The index of the character in the line
//  pTopLineIdx: The index of the line that will be at the top of the page
function ripUIMoveCursor(pCurpos, pLineIdx, pCol, pTopLineIdx)
{
	if (gEditLines.length === 0)
		return;
	gEditLinesIndex = Math.max(0, Math.min(pLineIdx, gEditLines.length - 1));
	gTextLineIndex = Math.max(0, Math.min(pCol, gEditLines[gEditLinesIndex].screenLength(), gEditWidth - 1));
	pCurpos.x = gEditLeft + gTextLineIndex;
	pCurpos.y = gEditTop + gEditLinesIndex - pTopLineIdx;
	gRIPUI.cursorMoved = true;
}

///////////////////////////////////////////////////////////////////////////////////
// The functions that each SlyEdit style has.  In this style, most of the screen is
// updated by syncRIPScreen(), so there is little to do here.

// Prepares for drawing the screen.  It's only drawn again if something else is displayed
// now, since windows restore what was behind them.
function redrawScreen_RIPStyle()
{
	if (!gRIPUI.active)
		gRIPUI.needPaint = true;
}

// For the functions that update a part of the screen which syncRIPScreen() takes care of
function updateScreenLater_RIPStyle()
{
}

// Sets up the variables for the position of the subject, etc., which aren't used in this style
function globalScreenVarsSetup_RIPStyle()
{
	gSubjPos.x = 1;
	gSubjPos.y = 1;
	gSubjScreenLen = 70;
}

// Asks a yes/no question
//
// Parameters:
//  pQuestion: The question, without the question mark
//  pDefaultYes: Boolean - Whether the default is Yes
//  pTitle: The title of the window
//
// Return value: Boolean - True for Yes, or false for No
function promptYesNo_RIPStyle(pQuestion, pDefaultYes, pTitle)
{
	var question = ripUIPlainText(pQuestion) + "?";
	var width = Math.max(260, question.length * 8 + 80);
	var win = new RIPUIWindow(typeof(pTitle) === "string" ? pTitle : EDITOR_PROGRAM_NAME, width, RIPUI_TAB_H + 74);
	win.onPaint = function(pPen) {
		// Alerts have a dark stripe at the left, with the icon on its edge
		pPen.bar(RIPUI_DKGRAY, this.x + 2, this.bodyY + 2, this.x + 24, this.y + this.h - 3);
		ripUIIcon(pPen, pDefaultYes ? "info" : "warning", this.x + 10, this.bodyY + 9, 32);
		pPen.text(RIPUI_BLACK, this.x + 58, this.bodyY + 21, question);
	};
	win.addButtons([{ id: "yes", label: "Yes", key: "Y" }, { id: "no", label: "No", key: "N" }], pDefaultYes ? 0 : 1);
	win.open();
	var event = null;
	do
	{
		event = win.getEvent(true);
	}
	while (event.type !== "button" && event.key !== CTRL_C);
	win.close();
	return (event.id === "yes");
}

// Lets the user type some text in a window
//
// Parameters:
//  pOptions: An object with the following properties:
//            title: The title of the window
//            prompt: The text above the field
//            value: Optional - The initial text
//            maxLen: The maximum length
//            icon: Optional - The name of an icon
//            okLabel: Optional - The label of the OK button
//            y: Optional - The Y coordinate of the window
//
// Return value: The text, or null if the user canceled it
function ripUIInput(pOptions)
{
	var cols = Math.min(60, Math.max(24, pOptions.maxLen));
	var value = (typeof(pOptions.value) === "string" ? pOptions.value : "");
	var textX = 50;
	var width = Math.max(cols * 8 + 13, pOptions.prompt.length * 8) + textX + 12;
	var win = new RIPUIWindow(pOptions.title, width, RIPUI_TAB_H + 78, undefined, pOptions.y);
	var field = new RIPUITextField(win.x + textX, win.bodyY + 24, cols, 1, pOptions.maxLen, value);
	win.onPaint = function(pPen) {
		ripUIIcon(pPen, pOptions.icon ? pOptions.icon : "pencil", this.x + 10, this.bodyY + 10, 32);
		pPen.text(RIPUI_BLACK, this.x + textX, this.bodyY + 11, pOptions.prompt);
		field.paint(pPen);
	};
	win.addButtons([{ id: "close", label: "Cancel" }, { id: "ok", label: pOptions.okLabel ? pOptions.okLabel : "OK" }], 1);
	win.open();
	var text = null;
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button" || event.key === KEY_ENTER || event.key === CTRL_C)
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
//            checkBoxes: Optional boolean - Whether the items have check boxes
//            count, item: The functions for the list (see RIPUIList)
//            sel: The index of the item to select at first, or -1 for a list that is only for reading
//            buttons: The buttons (see RIPUIWindow.addButtons())
//            keys: Optional - An object with the action for other keys (in uppercase)
//            useDigits: Optional boolean - Whether typing the number of an item selects it
//            anyKeyCloses: Optional boolean - Whether the other keys close the window
//            onAction: A function that does an action.  The parameters are the action and the RIPUIList.  Actions are
//                      the IDs of the buttons, as well as "open" for choosing an item, "toggle" for its check
//                      box, and "close" for closing the window.  It returns true to keep the window open (which
//                      it can't do for "close").
function ripUIRunList(pOptions)
{
	var rowH = (pOptions.rowHeight ? pOptions.rowHeight : 12);
	var rows = Math.max(pOptions.minRows ? pOptions.minRows : 3, Math.min(pOptions.count(), pOptions.maxRows));
	var headingH = (pOptions.heading ? 13 : 0);
	var win = new RIPUIWindow(pOptions.title, ripUIListWidth(pOptions.cols, pOptions.checkBoxes) + 16,
	                          RIPUI_TAB_H + 8 + headingH + rows * rowH + 4 + RIPUI_BUTTON_H + 12);
	var list = new RIPUIList(win, win.x + 8, win.bodyY + 8 + headingH, pOptions.cols, rows, rowH, pOptions.checkBoxes === true);
	list.count = pOptions.count;
	list.item = pOptions.item;
	list.sel = pOptions.sel;
	win.onPaint = function(pPen) {
		if (pOptions.heading)
			pPen.text(RIPUI_BLACK, list.textX, this.bodyY + 9, pOptions.heading);
		list.paint(pPen);
	};
	win.addButtons(pOptions.buttons, -1);
	win.open();
	while (true)
	{
		var event = win.getEvent(false);
		var action = "";
		if (event.type === "button")
			action = event.id;
		else
		{
			switch (list.handle(event, pOptions.useDigits))
			{
				case "enter":
					action = "open";
					break;
				case "again":
					action = (pOptions.checkBoxes ? "toggle" : "open");
					break;
				case "click":
					// A click on a check box changes it right away
					action = (pOptions.checkBoxes ? "toggle" : "");
					break;
				case "moved":
					continue;
				default:
					if (event.type !== "key")
						break;
					var key = event.key.toUpperCase();
					if (pOptions.keys && pOptions.keys.hasOwnProperty(key))
						action = pOptions.keys[key];
					else if (key === "Q" || key === CTRL_C)
						action = "close";
					else if (key === " " && list.sel >= 0)
						action = (pOptions.checkBoxes ? "toggle" : "open");
					else if (pOptions.anyKeyCloses)
						action = "close";
					break;
			}
		}
		if (action === "")
			continue;
		var keepOpen = pOptions.onAction(action, list);
		if (action === "close" || !keepOpen)
			break;
		list.update();
	}
	win.close();
}

// Shows text in a scrolling window
//
// Parameters:
//  pTitle: The title of the window
//  pRows: An array of objects with c (text) and a (attributes), from ripUIColoredRow()
//  pCols: The width of the text
function ripUIShowText(pTitle, pRows, pCols)
{
	ripUIRunList({
		title: pTitle,
		cols: pCols,
		maxRows: 22,
		rowHeight: 10,
		count: function() { return pRows.length; },
		item: function(pIndex) { return pRows[pIndex]; },
		sel: -1,
		buttons: [{ id: "close", label: "Close" }],
		anyKeyCloses: true,
		onAction: function() { return false; }
	});
}

// Shows a pull-down menu, and lets the user choose something from the menus
//
// Parameters:
//  pCurpos: The current cursor position
//
// Return value: One of the ESC_MENU_* values
function callRIPESCMenu(pCurpos)
{
	// See if it was chosen with the mouse
	if (gRIPUI.menuAction >= 0)
	{
		var action = gRIPUI.menuAction;
		gRIPUI.menuAction = -1;
		return action;
	}
	ripUIEnsurePainted();
	var menuIdx = gRIPUI.menuToOpen;
	gRIPUI.menuToOpen = 0;
	var chosenItem = null;
	while (menuIdx >= 0)
	{
		var result = ripUIRunMenu(gRIPUI.menus[menuIdx]);
		chosenItem = result.item;
		menuIdx = (result.move === 0 ? result.menuIdx : (menuIdx + result.move + gRIPUI.menus.length) % gRIPUI.menus.length);
	}
	if (chosenItem === null)
		return ESC_MENU_EDIT_MESSAGE;
	if (typeof(chosenItem.key) === "string")
	{
		gRIPUI.pendingKeys.push(chosenItem.key);
		return ESC_MENU_EDIT_MESSAGE;
	}
	return chosenItem.action;
}

// Helper for callRIPESCMenu(): Shows one of the menus and waits for the user to do something with it
//
// Parameters:
//  pMenu: The menu from ripUIBuildMenus()
//
// Return value: An object with the following properties:
//               item: The item that was chosen, or null
//               move: -1 to open the previous menu, 1 for the next one, or 0
//               menuIdx: The index of a menu that was clicked, or -1
function ripUIRunMenu(pMenu)
{
	var ITEM_H = 14;
	var retObj = { item: null, move: 0, menuIdx: -1 };
	var textCols = 0;
	for (var i = 0; i < pMenu.items.length; ++i)
		textCols = Math.max(textCols, pMenu.items[i].text.length + pMenu.items[i].hint.length + 3);
	var sel = 0;
	var win = new RIPUIWindow("", textCols * 8 + 16, pMenu.items.length * ITEM_H + 6, pMenu.x, RIPUI_MENU_Y + RIPUI_MENU_H - 1);
	var drawItem = function(pPen, pIndex) {
		var item = pMenu.items[pIndex];
		var y = win.y + 3 + pIndex * ITEM_H;
		var x1 = win.x + win.w - 4;
		pPen.bar(pIndex === sel ? RIPUI_BLUE : RIPUI_GRAY, win.x + 3, y, x1, y + ITEM_H - 1);
		var color = (pIndex === sel ? RIPUI_WHITE : RIPUI_BLACK);
		pPen.text(color, win.x + 8, y + 3, item.text);
		pPen.line(color, win.x + 8, y + 11, win.x + 14, y + 11); // Underline the first letter
		if (item.hint.length > 0)
			pPen.text(pIndex === sel ? RIPUI_WHITE : RIPUI_DKGRAY, x1 - 4 - item.hint.length * 8, y + 3, item.hint);
	};
	win.onPaint = function(pPen) {
		ripUIDrawMenuTitle(pPen, pMenu, true);
		for (var i = 0; i < pMenu.items.length; ++i)
			drawItem(pPen, i);
	};
	win.open();
	var select = function(pIndex) {
		var oldSel = sel;
		sel = (pIndex + pMenu.items.length) % pMenu.items.length;
		drawItem(gRIPUI.pen, oldSel);
		drawItem(gRIPUI.pen, sel);
		gRIPUI.pen.flush();
	};
	var done = false;
	while (!done)
	{
		var event = win.getEvent(false);
		if (event.type === "button")
			break;
		if (event.type === "key")
		{
			switch (event.key)
			{
				case KEY_UP:
					select(sel - 1);
					break;
				case KEY_DOWN:
					select(sel + 1);
					break;
				case KEY_HOME:
					select(0);
					break;
				case KEY_END:
					select(pMenu.items.length - 1);
					break;
				case KEY_LEFT:
				case KEY_RIGHT:
					retObj.move = (event.key === KEY_LEFT ? -1 : 1);
					done = true;
					break;
				case KEY_ENTER:
				case " ":
					retObj.item = pMenu.items[sel];
					done = true;
					break;
				case CTRL_C:
					done = true;
					break;
				default:
					for (var i = 0; i < pMenu.items.length && !done; ++i)
					{
						if (pMenu.items[i].text.charAt(0).toUpperCase() === event.key.toUpperCase())
						{
							retObj.item = pMenu.items[i];
							done = true;
						}
					}
					break;
			}
			continue;
		}
		done = true;
		if (ripUIContains(win, event.x, event.y))
		{
			var index = Math.floor((event.y - win.y - 3) / ITEM_H);
			retObj.item = pMenu.items[Math.max(0, Math.min(index, pMenu.items.length - 1))];
		}
		else
		{
			for (var i = 0; i < gRIPUI.menus.length; ++i)
			{
				// Clicking on the title of the open menu closes it
				if (gRIPUI.menus[i] !== pMenu && ripUIContains(gRIPUI.menus[i], event.x, event.y))
					retObj.menuIdx = i;
			}
		}
	}
	ripUIDrawMenuTitle(gRIPUI.pen, pMenu, false);
	win.close();
	return retObj;
}

///////////////////////////////////////////////////////////////////////////////////
// The windows for SlyEdit's features

// Lets the user type a filename (for importing or exporting)
//
// Parameters:
//  pTitle: The title of the window
//
// Return value: The filename, or a blank string if the user canceled it
function inputFilename_RIPStyle(pTitle)
{
	var filename = ripUIInput({ title: pTitle, prompt: "Full path & filename:", maxLen: 255, icon: "save" });
	return (filename === null ? "" : filename);
}

// Lets the user type text to search for
//
// Parameters:
//  pLastText: The text from the last search
//
// Return value: The text, or a blank string if the user canceled it
function inputSearchText_RIPStyle(pLastText)
{
	var text = ripUIInput({ title: "Find", prompt: "Text to find:", maxLen: 78, value: pLastText, icon: "find", okLabel: "Find" });
	return (text === null ? "" : text);
}

// Lets the user change the subject
//
// Parameters:
//  pSubject: The current subject
//
// Return value: The new subject, or a blank string if the user canceled it
function inputSubject_RIPStyle(pSubject)
{
	var subject = ripUIInput({ title: "Subject", prompt: "The subject of the message:", maxLen: 70, value: fileTextToEditText(pSubject) });
	return (subject === null ? "" : editTextToSubject(subject));
}

// Lets the user correct a misspelled word, which should be highlighted already
//
// Parameters:
//  pWord: The misspelled word
//  pY: The row of the word in the edit area (1-based)
//
// Return value: An object with newWord and aborted, like inputWordCorrection() returns
function inputWordCorrection_RIPStyle(pWord, pY)
{
	// Don't cover the word
	var y = (pY <= RIPUI_DOC_ROWS / 2 ? 226 : 92);
	var word = ripUIInput({
		title: "Spell check", prompt: "Not in the dictionary: " + ripUIShorten(pWord, 36), maxLen: 60, value: pWord,
		icon: "spell", okLabel: "Next", y: y
	});
	return { newWord: (word === null ? "" : word), aborted: (word === null) };
}

// Shows information about SlyEdit
function displayProgramInfoBox_RIPStyle()
{
	var win = new RIPUIWindow("About " + EDITOR_PROGRAM_NAME, 420, RIPUI_TAB_H + 158);
	win.onPaint = function(pPen) {
		pPen.bar(RIPUI_DKGRAY, this.x + 2, this.bodyY + 2, this.x + 40, this.y + this.h - 3);
		ripUIIcon(pPen, "pencil", this.x + 16, this.bodyY + 12, 48);
		var x = this.x + 80;
		pPen.bigText(RIPUI_BLUE, x, this.bodyY + 14, EDITOR_PROGRAM_NAME);
		pPen.text(RIPUI_BLACK, x, this.bodyY + 36, "Version " + EDITOR_VERSION + " (" + EDITOR_VER_DATE + ")");
		pPen.text(RIPUI_BLACK, x, this.bodyY + 56, "Copyright (C) 2009-" + COPYRIGHT_YEAR + " Eric Oulashin");
		pPen.text(RIPUI_DKGRAY, x, this.bodyY + 76, "BBS tools web page:");
		pPen.text(RIPUI_BLUE, x, this.bodyY + 88, "digdist.synchro.net/DDBBSStuff.html");
		pPen.text(RIPUI_BLACK, x, this.bodyY + 108, "Thanks for using " + EDITOR_PROGRAM_NAME + "!");
	};
	win.addButtons([{ id: "close", label: "OK" }], 0);
	win.open();
	// Any key or a click closes it
	ripUIGetEvent();
	win.close();
}

// Shows the list of commands & hotkeys
//
// Parameters:
//  pHelpLines: The lines from getCommandListHelpText()
function displayCommandList_RIPStyle(pHelpLines)
{
	var COLS = 74;
	var rows = [];
	var addRow = function(pKey, pDesc, pKey2, pDesc2) {
		rows.push(ripUIColoredRow(format("\x01n\x01h\x01c%-13s \x01n\x01w%-28s \x01h\x01c%-8s \x01n\x01w%s", pKey, pDesc, pKey2, pDesc2), COLS, new RIPUIAttrState()));
	};
	for (var i = 0; i < pHelpLines.length; ++i)
	{
		var lines = pHelpLines[i].replace(/\x01./g, "").split("\r\n");
		for (var j = 0; j < lines.length; ++j)
		{
			var line = lines[j];
			// Skip the lines below the headings
			if (line.length > 0 && line.charAt(0) === CP437_BOX_DRAWINGS_HORIZONTAL_SINGLE)
				continue;
			// The format of these is from getCmdKeyFormattedDouble()
			if (line.charAt(13) === ":" || line.charAt(54) === ":")
				addRow(truncsp(line.substr(0, 13)), truncsp(line.substr(15, 28)), truncsp(line.substr(46, 8)), line.substr(56, 22));
			else if (/\S/.test(line))
				rows.push(ripUIColoredRow(format("\x01r%-43s%s", truncsp(line.substr(0, 44)), line.substr(46)), COLS, new RIPUIAttrState()));
			else if (rows.length > 0)
				addRow("", "", "", "");
		}
	}
	ripUIShowText("SlyEdit commands", rows, COLS);
}

// Shows text that has attribute codes in a scrolling window
//
// Parameters:
//  pTitle: The title
//  pText: The text, with lines separated by CRLF
//  pCols: The width of the text
function displayText_RIPStyle(pTitle, pText, pCols)
{
	var state = new RIPUIAttrState();
	var rows = [];
	var lines = truncsp(pText).split(/\r?\n/);
	for (var i = 0; i < lines.length; ++i)
		rows.push(ripUIColoredRow(lines[i], pCols, state));
	ripUIShowText(pTitle, rows, pCols);
}

// Lets the user choose a graphic character (codes 128-255)
//
// Return value: The character, or null if the user canceled it
function promptForGraphicsChar_RIPStyle()
{
	var COLS = 16;
	var ROWS = 8;
	var win = new RIPUIWindow("Graphic character", COLS * 24 + 22, RIPUI_TAB_H + ROWS * 16 + 62);
	var grid = new RIPUIGrid(win.x + 11, win.bodyY + 11, COLS * 3, ROWS, 16, RIPUI_WHITE);
	grid.connectRows = false; // So that the characters are easy to tell apart
	var info = new RIPUIGrid(win.x + 11, win.y + win.h - 21, 26, 1, 12, RIPUI_GRAY);
	// Remember the last one, since the same character is often used more than once
	if (typeof(promptForGraphicsChar_RIPStyle.lastCode) === "undefined")
		promptForGraphicsChar_RIPStyle.lastCode = 176;
	var sel = promptForGraphicsChar_RIPStyle.lastCode;
	var typed = "";
	var draw = function(pPen) {
		for (var row = 0; row < ROWS; ++row)
		{
			var chars = "";
			var attrs = "";
			for (var col = 0; col < COLS; ++col)
			{
				var code = 128 + row * COLS + col;
				chars += " " + ascii(code) + " ";
				attrs += charStr(String.fromCharCode(code === sel ? RIPUI_ATTR_SEL : RIPUI_ATTR_PAGE), 3);
			}
			grid.setRow(pPen, row, chars, attrs);
		}
		info.setRowText(pPen, 0, typed.length > 0 ? "Code: " + typed : "Code: " + sel, RIPUI_BLACK + RIPUI_GRAY * 16);
	};
	win.onPaint = function(pPen) {
		ripUIDrawField(pPen, RIPUI_WHITE, this.x + 8, this.bodyY + 8, this.x + this.w - 9, this.bodyY + 13 + ROWS * 16);
		grid.reset();
		info.reset();
		draw(pPen);
	};
	win.addButtons([{ id: "close", label: "Cancel" }, { id: "ok", label: "Insert" }], -1);
	win.open();
	// For ripUIDrawControl()
	var control = {
		update: function() {
			draw(gRIPUI.pen);
			gRIPUI.pen.flush();
		}
	};
	var chosen = false;
	while (!chosen)
	{
		var event = win.getEvent(false);
		if (event.type === "button")
		{
			if (event.id === "close")
				break;
			chosen = true;
		}
		else if (event.type === "click")
		{
			var col = Math.floor((event.x - grid.x) / 24);
			var row = Math.floor((event.y - grid.y) / 16);
			if (col < 0 || col >= COLS || row < 0 || row >= ROWS)
				continue;
			var clicked = 128 + row * COLS + col;
			chosen = (clicked === sel); // Clicking on the selected one inserts it
			sel = clicked;
			typed = "";
		}
		else if (event.type === "key")
		{
			var newSel = sel;
			if (/^[0-9]$/.test(event.key))
			{
				typed += event.key;
				if (typed.length === 3)
				{
					newSel = parseInt(typed, 10);
					typed = "";
					if (newSel < 128 || newSel > 255)
					{
						console.beep();
						newSel = sel;
					}
				}
			}
			else
			{
				typed = "";
				switch (event.key)
				{
					case KEY_LEFT:
						--newSel;
						break;
					case KEY_RIGHT:
						++newSel;
						break;
					case KEY_UP:
						newSel -= COLS;
						break;
					case KEY_DOWN:
						newSel += COLS;
						break;
					case KEY_HOME:
						newSel = 128;
						break;
					case KEY_END:
						newSel = 255;
						break;
					case KEY_ENTER:
					case " ":
						chosen = true;
						break;
				}
				if (event.key === CTRL_C)
					break;
			}
			if (newSel >= 128 && newSel <= 255)
				sel = newSel;
		}
		if (!chosen)
			ripUIDrawControl(control);
	}
	win.close();
	if (!chosen)
		return null;
	promptForGraphicsChar_RIPStyle.lastCode = sel;
	return (gUserConsoleSupportsUTF8 ? CP437CodeToUTF8Code(sel) : ascii(sel));
}

// Lets the user choose a text color
//
// Parameters:
//  pTxtAttrs: The current attribute codes
//
// Return value: The attribute codes for the color, or null if the user canceled it
function doColorSelection_RIPStyle(pTxtAttrs)
{
	var FORE_KEYS = "KRGYBMCW";
	var BACK_KEYS = "01234567";
	var SWATCH_W = 30;
	var SWATCH_H = 20;
	var state = new RIPUIAttrState();
	state.apply(pTxtAttrs);
	var win = new RIPUIWindow("Text color", 410, RIPUI_TAB_H + 176);
	var swatchX = win.x + 102;
	var rowY = [win.bodyY + 10, win.bodyY + 48];
	var preview = new RIPUIGrid(win.x + 14, win.bodyY + 118, 47, 1, 14, RIPUI_BLACK);
	// Returns a color number that looks right.  Amber is in the place of light magenta when the
	// message doesn't have colors yet.
	var screenColor = function(pColor) {
		return (pColor === RIPUI_AMBER && !gRIPUI.colorPage ? RIP_COLOR_MAGENTA : pColor);
	};
	var drawSwatches = function(pPen, pRow) {
		var keys = (pRow === 0 ? FORE_KEYS : BACK_KEYS);
		for (var i = 0; i < keys.length; ++i)
		{
			var key = keys.charAt(i);
			var color = (pRow === 0 ? RIPUI_CTRLA_FG[key] : RIPUI_CTRLA_BG[key]);
			var isSel = (color === (pRow === 0 ? state.fore : state.back));
			var x = swatchX + i * (SWATCH_W + 6);
			pPen.frame(isSel ? RIPUI_BLUE : RIPUI_GRAY, x - 3, rowY[pRow] - 3, x + SWATCH_W + 2, rowY[pRow] + SWATCH_H + 2);
			pPen.frame(isSel ? RIPUI_BLUE : RIPUI_GRAY, x - 2, rowY[pRow] - 2, x + SWATCH_W + 1, rowY[pRow] + SWATCH_H + 1);
			pPen.bar(screenColor(color + (pRow === 0 && state.high ? 8 : 0)), x, rowY[pRow], x + SWATCH_W - 1, rowY[pRow] + SWATCH_H - 1);
			pPen.frame(RIPUI_BLACK, x, rowY[pRow], x + SWATCH_W - 1, rowY[pRow] + SWATCH_H - 1);
			pPen.text(RIPUI_BLACK, x + 11, rowY[pRow] + SWATCH_H + 4, key);
		}
	};
	var drawRest = function(pPen) {
		ripUIDrawCheckBox(pPen, swatchX, win.bodyY + 92, state.high);
		ripUIDrawCheckBox(pPen, swatchX + 150, win.bodyY + 92, state.blink);
		var attr = screenColor(state.fore + (state.high ? 8 : 0)) + state.back * 16;
		preview.setRowText(pPen, 0, "  This is how the text will look.", attr);
	};
	win.onPaint = function(pPen) {
		pPen.text(RIPUI_BLACK, this.x + 14, rowY[0] + 6, "Text");
		pPen.text(RIPUI_BLACK, this.x + 14, rowY[1] + 6, "Background");
		drawSwatches(pPen, 0);
		drawSwatches(pPen, 1);
		pPen.text(RIPUI_BLACK, swatchX + 16, this.bodyY + 93, "High (H)");
		pPen.text(RIPUI_BLACK, swatchX + 166, this.bodyY + 93, "Blinking (I)");
		ripUIDrawField(pPen, RIPUI_BLACK, this.x + 11, this.bodyY + 115, this.x + this.w - 12, this.bodyY + 134);
		preview.reset();
		drawRest(pPen);
	};
	win.addButtons([{ id: "normal", label: "Normal (N)" }, { id: "close", label: "Cancel" }, { id: "ok", label: "OK" }], 2);
	win.open();
	var accepted = false;
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button" && event.id !== "normal")
		{
			accepted = (event.id === "ok");
			break;
		}
		if (event.key === KEY_ENTER || event.key === CTRL_C)
		{
			accepted = (event.key === KEY_ENTER);
			break;
		}
		var oldState = [state.fore, state.back, state.high];
		if (event.type === "click")
		{
			var col = Math.floor((event.x - swatchX + 3) / (SWATCH_W + 6));
			for (var row = 0; row < 2; ++row)
			{
				if (col >= 0 && col < 8 && event.y >= rowY[row] - 3 && event.y < rowY[row] + SWATCH_H + 12)
					state.apply("\x01" + (row === 0 ? FORE_KEYS : BACK_KEYS).charAt(col));
			}
			if (event.y >= win.bodyY + 88 && event.y <= win.bodyY + 106 && event.x >= swatchX - 4)
			{
				if (event.x < swatchX + 140)
					state.high = !state.high;
				else
					state.blink = !state.blink;
			}
		}
		else
		{
			var key = (event.type === "button" ? "N" : event.key.toUpperCase());
			var foreIdx = FORE_KEYS.split("").map(function(pKey) { return RIPUI_CTRLA_FG[pKey]; }).indexOf(state.fore);
			var backIdx = BACK_KEYS.split("").map(function(pKey) { return RIPUI_CTRLA_BG[pKey]; }).indexOf(state.back);
			if (key === KEY_LEFT || key === KEY_RIGHT)
				state.apply("\x01" + FORE_KEYS.charAt((foreIdx + (key === KEY_RIGHT ? 1 : 7)) % 8));
			else if (key === KEY_UP || key === KEY_DOWN)
				state.apply("\x01" + BACK_KEYS.charAt((backIdx + (key === KEY_DOWN ? 1 : 7)) % 8));
			else if (key === "H")
				state.high = !state.high;
			else if (key === "I")
				state.blink = !state.blink;
			else if (key.length === 1 && (key === "N" || FORE_KEYS.indexOf(key) >= 0 || BACK_KEYS.indexOf(key) >= 0))
				state.apply("\x01" + key);
			else
				continue;
		}
		if (oldState[0] !== state.fore || oldState[2] !== state.high)
			drawSwatches(gRIPUI.pen, 0);
		if (oldState[1] !== state.back)
			drawSwatches(gRIPUI.pen, 1);
		drawRest(gRIPUI.pen);
		gRIPUI.pen.flush();
	}
	win.close();
	if (!accepted)
		return null;
	var codes = "\x01n";
	for (var foreKey in RIPUI_CTRLA_FG)
	{
		if (RIPUI_CTRLA_FG[foreKey] === state.fore && foreKey !== "W")
			codes += "\x01" + foreKey;
	}
	if (state.high)
		codes += "\x01H";
	if (state.blink)
		codes += "\x01I";
	for (var backKey in RIPUI_CTRLA_BG)
	{
		if (RIPUI_CTRLA_BG[backKey] === state.back && backKey !== "0")
			codes += "\x01" + backKey;
	}
	return codes;
}

// Lets the user choose quote lines to insert into the message.  This is called by doQuoteSelection()
// after the quote lines have been prepared.  The quote lines are displayed below the message, and
// the message is updated while lines are inserted.
//
// Parameters:
//  pCurpos: The position of the cursor, which is updated
//  pRetObj: The object that doQuoteSelection() will return.  Its currentWordLength is updated.
//  pQuoteKey: The key that opens & closes the quote window
//  pInsertLine: A function that inserts a quote line into the message & updates the position of
//               the cursor.  Its parameter is the index of the quote line.
//  pFirstIdx: The index of the quote line to select at first
//  pTopIdx: The index of the quote line at the top, or -1 if it isn't known
//
// Return value: An object with selectedIdx and topIdx, for the next time
function doQuoteSelection_RIPStyle(pCurpos, pRetObj, pQuoteKey, pInsertLine, pFirstIdx, pTopIdx)
{
	var QUOTE_ROWS = 10;
	var COLS = 75;
	var panelH = RIPUI_TAB_H + QUOTE_ROWS * RIPUI_ROW_H + 12;
	var panelY = RIPUI_DOC_Y1 - 1 - panelH;
	ripUIEnsurePainted();
	// The rows of the message above the window are still visible
	gRIPUI.docRows = Math.floor((panelY - RIPUI_DOC_Y0 - 2) / RIPUI_ROW_H);
	gRIPUI.statusMsg = "Enter: Insert line   Esc/" + (pQuoteKey === CTRL_Q ? "^Q" : "^Y") + ": Done";
	syncRIPScreen(pCurpos);
	var win = new RIPUIWindow("Quote lines", ripUIListWidth(COLS, false) + 8, panelH, 4, panelY);
	var list = new RIPUIList(win, win.x + 4, win.bodyY + 4, COLS, QUOTE_ROWS, RIPUI_ROW_H, false);
	list.count = function() { return gQuoteLines.length; };
	list.item = function(pIndex) { return { text: getQuoteTextLine(pIndex, gEditWidth) }; };
	list.sel = pFirstIdx;
	if (pTopIdx >= 0)
		list.top = pTopIdx;
	win.onPaint = function(pPen) { list.paint(pPen); };
	win.open();
	// For ripUIDrawControl(): Sends the changes of the message & the list together
	var control = {
		update: function() {
			syncRIPScreen(pCurpos, null, true);
			list.update();
		}
	};
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button" || event.key === pQuoteKey || event.key === CTRL_C)
			break;
		var result = list.handle(event, false);
		if (result === "enter" || result === "again" || event.key === " ")
		{
			pInsertLine(list.sel);
			list.sel = Math.min(list.sel + 1, gQuoteLines.length - 1);
			list.adjust();
			ripUIDrawControl(control);
		}
	}
	syncRIPScreen(pCurpos, null, true); // In case drawing was skipped
	gRIPUI.docRows = RIPUI_DOC_ROWS;
	gRIPUI.statusMsg = "";
	win.close();
	return { selectedIdx: list.sel, topIdx: list.top };
}

// Lets the user choose sub-boards to cross-post the message into.  This updates gCrossPostMsgSubs.
function doCrossPosting_RIPStyle()
{
	var curSub = (msg_area.sub.hasOwnProperty(bbs.cursub_code) ? msg_area.sub[bbs.cursub_code] : null);
	var groups = msg_area.grp_list;
	var numLen = String(groups.length).length;
	ripUIRunList({
		title: "Cross-posting",
		heading: "Message groups",
		cols: 60,
		maxRows: 15,
		minRows: 6,
		count: function() { return groups.length; },
		item: function(pIndex) {
			var mark = (curSub !== null && curSub.grp_index === pIndex ? "*" : " ");
			// Show how many of its sub-boards are selected
			var numSelected = 0;
			if (gCrossPostMsgSubs.hasOwnProperty(pIndex))
			{
				for (var subCode in gCrossPostMsgSubs[pIndex])
				{
					if (gCrossPostMsgSubs[pIndex].hasOwnProperty(subCode))
						++numSelected;
				}
			}
			return { text: cp437ToEditText(format("%s%*d %-44.44s %s", mark, numLen, pIndex + 1, ripUIFileText(groups[pIndex].description),
			                      numSelected > 0 ? numSelected + " selected" : "")) };
		},
		sel: (curSub !== null ? curSub.grp_index : 0),
		useDigits: true,
		keys: { "?": "help" },
		buttons: [{ id: "help", label: "Help" }, { id: "open", label: "Open" }, { id: "close", label: "Done" }],
		onAction: function(pAction, pList) {
			if (pAction === "help")
				displayCrossPostHelp_RIPStyle();
			else if (pAction === "open" && groups.length > 0)
				chooseCrossPostSubBoards_RIPStyle(pList.sel);
			return true;
		}
	});
}

// Helper for doCrossPosting_RIPStyle(): Lets the user choose sub-boards in a message group
//
// Parameters:
//  pGrpIdx: The index of the message group
function chooseCrossPostSubBoards_RIPStyle(pGrpIdx)
{
	var subs = msg_area.grp_list[pGrpIdx].sub_list;
	if (subs.length === 0)
	{
		showRIPStatus("There are no sub-boards in that group", ERRORMSG_PAUSE_MS);
		return;
	}
	var numLen = String(subs.length).length;
	var selected = {};
	for (var i = 0; i < subs.length; ++i)
		selected[i] = gCrossPostMsgSubs.subCodeExists(subs[i].code);
	var curIdx = -1;
	if (msg_area.sub.hasOwnProperty(bbs.cursub_code) && msg_area.sub[bbs.cursub_code].grp_index === pGrpIdx)
		curIdx = msg_area.sub[bbs.cursub_code].index;
	ripUIRunList({
		title: "Cross-posting: " + cp437ToEditText(ripUIShorten(fileTextToEditText(msg_area.grp_list[pGrpIdx].description), 36)),
		cols: 58,
		maxRows: 15,
		minRows: 6,
		checkBoxes: true,
		count: function() { return subs.length; },
		item: function(pIndex) {
			return { text: cp437ToEditText(format("%s%*d %s", pIndex === curIdx ? "*" : " ", numLen, pIndex + 1, ripUIFileText(subs[pIndex].description))),
			         checked: selected[pIndex], dim: !subs[pIndex].can_post };
		},
		sel: Math.max(0, curIdx),
		useDigits: true,
		keys: { "?": "help" },
		buttons: [{ id: "help", label: "Help" }, { id: "close", label: "Cancel" }, { id: "open", label: "OK" }],
		onAction: function(pAction, pList) {
			switch (pAction)
			{
				case "help":
					displayCrossPostHelp_RIPStyle();
					return true;
				case "toggle":
					if (subs[pList.sel].can_post)
						selected[pList.sel] = !selected[pList.sel];
					else
						showRIPStatus("You're not allowed to post in area " + (pList.sel + 1), ERRORMSG_PAUSE_MS);
					return true;
				case "open":
					for (var i = 0; i < subs.length; ++i)
					{
						if (selected[i])
							gCrossPostMsgSubs.add(subs[i].code);
						else if (gCrossPostMsgSubs.subCodeExists(subs[i].code))
							gCrossPostMsgSubs.remove(subs[i].code);
					}
					return false;
				default:
					return false;
			}
		}
	});
}

// Helper for doCrossPosting_RIPStyle(): Shows help for cross-posting
function displayCrossPostHelp_RIPStyle()
{
	var text = "\x01n\x01h\x01cCross-posting\x01n lets you post a message in more than one message area.\r\n\r\n"
	         + "1. Choose a message group from the list with the Enter key, or type its number first. You can also click on it, and click on it again to open it.\r\n\r\n"
	         + "2. Choose sub-boards in the group with the space bar or the mouse. The selected ones have an X in their check box. Press Enter or click on OK to use your selection.\r\n\r\n"
	         + "You can do this for more than one group. Your current message group and sub-board have an asterisk (*), and the current sub-board is selected at first. You can't post in the ones that are gray.\r\n\r\n"
	         + "Use the arrow keys, PageUp, PageDown, Home, and End to go through the list. To close the list without using your selection, press ESC, Q, or Ctrl-C.";
	displayText_RIPStyle("Cross-posting help", lfexpand(word_wrap(text, 60, null, false)), 60);
}

// Shows the list of text replacements
//
// Parameters:
//  pReplacements: An object with the text as the properties, and the replacements as the values
function listTextReplacements_RIPStyle(pReplacements)
{
	var keys = [];
	for (var text in pReplacements)
	{
		if (pReplacements.hasOwnProperty(text))
			keys.push(text);
	}
	ripUIRunList({
		title: "Text replacements",
		heading: format("%-32s %s", "Text", "Replacement"),
		cols: 66,
		maxRows: 16,
		count: function() { return keys.length; },
		item: function(pIndex) {
			return { text: cp437ToEditText(ripUIPad(ripUIShorten(keys[pIndex], 32), 33) + ripUIShorten(pReplacements[keys[pIndex]], 33)) };
		},
		sel: 0,
		keys: { "\x01": "close", "\x14": "close", "C": "close" }, // Ctrl-A, Ctrl-T
		buttons: [{ id: "close", label: "Close" }],
		onAction: function() { return true; }
	});
}

// Lets the user change their settings.  This updates gUserSettings, but doesn't save the file.
//
// Parameters:
//  pDictionaryFilenames: An array of the filenames of the available dictionaries
function doUserSettings_RIPStyle(pDictionaryFilenames)
{
	var options = [{ text: "Use this RIP interface on RIP terminals", name: "useRIPForRIPTerminal" },
	               { text: "Ctrl-Q to quote (if not, then Ctrl-Y)", name: "ctrlQQuote" },
	               { text: "Taglines", name: "enableTaglines" }];
	if (gConfigSettings.allowSpellCheck)
		options.push({ text: "Prompt for spell checker on save", name: "promptSpellCheckOnSave" });
	options.push({ text: "Wrap quote lines to terminal width", name: "wrapQuoteLines" });
	options.push({ text: "Join quote lines when wrapping", name: "joinQuoteLinesWhenWrapping" });
	options.push({ text: "Quote with author's initials", name: "useQuoteLineInitials" });
	options.push({ text: "Indent quote lines containing initials", name: "indentQuoteLinesWithInitials" });
	options.push({ text: "Trim spaces from quote lines", name: "trimSpacesFromQuoteLines" });
	options.push({ text: "Auto-sign messages", name: "autoSignMessages" });
	options.push({ text: "  When using real name, use only first name", name: "autoSignRealNameOnlyFirst" });
	options.push({ text: "  Sign emails with real name", name: "autoSignEmailsRealName" });
	var styleNames = { ICE: "Ice", DCT: "DCT", RANDOM: "Random" };
	options.push({ text: "", run: chooseTextStyle_RIPStyle });
	if (pDictionaryFilenames.length > 1)
		options.push({ text: "Spell-check dictionaries...", run: function() { chooseDictionaries_RIPStyle(pDictionaryFilenames); } });
	ripUIRunList({
		title: "User settings",
		cols: 50,
		maxRows: 16,
		rowHeight: 14,
		checkBoxes: true,
		count: function() { return options.length; },
		item: function(pIndex) {
			var option = options[pIndex];
			if (option.name)
				return { text: option.text, checked: gUserSettings[option.name] === true };
			if (option.run === chooseTextStyle_RIPStyle)
			{
				var style = (styleNames.hasOwnProperty(gUserSettings.slyEditMode) ? styleNames[gUserSettings.slyEditMode] : "Not chosen");
				return { text: "Style for text terminals: " + style + "..." };
			}
			return { text: option.text };
		},
		sel: 0,
		keys: { "?": "help", "\x15": "close" }, // Ctrl-U
		buttons: [{ id: "help", label: "Help" }, { id: "close", label: "Close" }],
		onAction: function(pAction, pList) {
			if (pAction === "help")
				displayText_RIPStyle("User settings help", getUserSettingsHelpText(66), 66);
			else if (pAction === "open" || pAction === "toggle")
			{
				var option = options[pList.sel];
				if (option.name)
					gUserSettings[option.name] = !gUserSettings[option.name];
				else
					option.run();
			}
			return true;
		}
	});
}

// Helper for doUserSettings_RIPStyle(): Lets the user choose the style for terminals without RIP
function chooseTextStyle_RIPStyle()
{
	var modes = ["ICE", "DCT", "RANDOM"];
	var names = ["IceEdit style", "DCT Edit style", "Choose one randomly"];
	ripUIRunList({
		title: "Text style",
		cols: 26,
		maxRows: 3,
		rowHeight: 14,
		count: function() { return modes.length; },
		item: function(pIndex) { return { text: names[pIndex] }; },
		sel: Math.max(0, modes.indexOf(gUserSettings.slyEditMode)),
		buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "OK" }],
		onAction: function(pAction, pList) {
			if (pAction === "open")
				gUserSettings.slyEditMode = modes[pList.sel];
			return false;
		}
	});
}

// Helper for doUserSettings_RIPStyle(): Lets the user choose dictionaries for the spell checker
//
// Parameters:
//  pDictionaryFilenames: An array of the filenames of the available dictionaries
function chooseDictionaries_RIPStyle(pDictionaryFilenames)
{
	var dictionaries = [];
	for (var i = 0; i < pDictionaryFilenames.length; ++i)
	{
		dictionaries.push({
			name: getLanguageNameFromDictFilename(pDictionaryFilenames[i]),
			filename: pDictionaryFilenames[i],
			selected: languageIsSelectedInUserSettings(gUserSettings, pDictionaryFilenames[i])
		});
	}
	dictionaries.sort(languageNameDictFilenameSort);
	ripUIRunList({
		title: "Dictionaries",
		cols: 44,
		maxRows: 14,
		rowHeight: 14,
		checkBoxes: true,
		count: function() { return dictionaries.length; },
		item: function(pIndex) { return { text: dictionaries[pIndex].name, checked: dictionaries[pIndex].selected }; },
		sel: 0,
		buttons: [{ id: "close", label: "Cancel" }, { id: "open", label: "OK" }],
		onAction: function(pAction, pList) {
			if (pAction === "toggle")
			{
				dictionaries[pList.sel].selected = !dictionaries[pList.sel].selected;
				return true;
			}
			if (pAction === "open")
			{
				// Use a new array, since the current one can be the same as in the configuration
				gUserSettings.dictionaryFilenames = [];
				for (var i = 0; i < dictionaries.length; ++i)
				{
					if (dictionaries[i].selected)
						gUserSettings.dictionaryFilenames.push(dictionaries[i].filename);
				}
			}
			return false;
		}
	});
}

// Lets the user choose a tagline
//
// Parameters:
//  pTaglines: An array of the taglines
//
// Return value: The tagline, or null if the user canceled it
function chooseTagline_RIPStyle(pTaglines)
{
	var tagline = null;
	ripUIRunList({
		title: "Taglines",
		cols: 74,
		maxRows: 18,
		count: function() { return pTaglines.length; },
		item: function(pIndex) { return { text: fileTextToEditText(pTaglines[pIndex]) }; },
		sel: 0,
		keys: { "R": "random", "F": "first", "L": "last" },
		buttons: [{ id: "random", label: "Random" }, { id: "close", label: "Cancel" }, { id: "open", label: "Add" }],
		onAction: function(pAction, pList) {
			switch (pAction)
			{
				case "first":
					pList.sel = 0;
					return true;
				case "last":
					pList.sel = pTaglines.length - 1;
					return true;
				case "random":
					tagline = pTaglines[random(pTaglines.length)];
					return false;
				case "open":
					tagline = pTaglines[pList.sel];
					return false;
				default:
					return false;
			}
		}
	});
	return tagline;
}

// Lets the user make a meme
//
// Parameters:
//  pOptions: The options for meme_chooser.js: random, border, color, justify, and width
//  pMaxWidth: The maximum width
//  pMaxLen: The maximum length of the text
//
// Return value: The meme, with lines separated by CRLF, or a blank string if the user canceled it
function inputMeme_RIPStyle(pOptions, pMaxWidth, pMaxLen)
{
	var width = Math.max(10, Math.min(pOptions.width, pMaxWidth));
	// Input the text & the width
	var win = new RIPUIWindow("Meme", 560, RIPUI_TAB_H + 152);
	var textField = new RIPUITextField(win.x + 50, win.bodyY + 24, 60, 6, pMaxLen, "");
	var widthField = new RIPUITextField(win.x + 50 + 15 * 8, win.bodyY + 102, 3, 1, 2, String(width));
	widthField.isNew = false;
	var fields = [textField, widthField];
	var focus = 0;
	win.onPaint = function(pPen) {
		ripUIIcon(pPen, "meme", this.x + 10, this.bodyY + 10, 32);
		pPen.text(RIPUI_BLACK, this.x + 50, this.bodyY + 11, "What do you want to say?");
		pPen.text(RIPUI_BLACK, this.x + 50, this.bodyY + 107, "Width (10-" + pMaxWidth + "):");
		for (var i = 0; i < fields.length; ++i)
		{
			fields[i].paint(pPen);
			if (i !== focus)
				fields[i].grid.setCursor(pPen, -1, 0, false);
		}
	};
	win.addButtons([{ id: "close", label: "Cancel" }, { id: "ok", label: "Next" }], 1);
	win.open();
	var accepted = false;
	while (true)
	{
		var event = win.getEvent(false);
		if (event.type === "button" || event.key === KEY_ENTER || event.key === CTRL_C)
		{
			accepted = (event.id === "ok" || event.key === KEY_ENTER);
			break;
		}
		var newFocus = focus;
		if (event.key === "\t")
			newFocus = 1 - focus;
		else if (event.type === "click")
		{
			for (var i = 0; i < fields.length; ++i)
			{
				if (ripUIContains(fields[i], event.x, event.y))
					newFocus = i;
			}
		}
		if (newFocus !== focus)
		{
			fields[focus].draw(gRIPUI.pen);
			fields[focus].grid.setCursor(gRIPUI.pen, -1, 0, false);
			focus = newFocus;
			fields[focus].draw(gRIPUI.pen);
			gRIPUI.pen.flush();
		}
		// Only digits can be in the width
		if (focus === 1 && event.type === "key" && event.key.length === 1 && event.key > " " && event.key < "\x7f" && !/[0-9]/.test(event.key))
			continue;
		if (event.key !== "\t")
			fields[focus].handle(event);
	}
	win.close();
	var text = textField.value.replace(/\s+$/, "");
	if (!accepted || text.length === 0)
		return "";
	var typedWidth = parseInt(widthField.value, 10);
	if (!isNaN(typedWidth))
		width = Math.max(10, Math.min(typedWidth, pMaxWidth));
	return chooseMemeLook_RIPStyle(text, pOptions, width, pMaxWidth);
}

// Helper for inputMeme_RIPStyle(): Lets the user choose the color, border, etc. of a meme
//
// Parameters:
//  pText: The text
//  pOptions: The options for meme_chooser.js
//  pWidth: The width
//  pMaxWidth: The maximum width
//
// Return value: The meme, or a blank string if the user canceled it
function chooseMemeLook_RIPStyle(pText, pOptions, pWidth, pMaxWidth)
{
	var memeLib = load({}, "meme_lib.js");
	var memeText = ripUIPlainText(pText).replace(/[^\x00-\xff]/g, "?"); // The meme is made with CP437 characters
	// These are the same colors as in meme_chooser.js
	var colors = ["\x01H\x01W\x011", "\x01H\x01W\x012", "\x01H\x01W\x013", "\x01H\x01W\x014", "\x01H\x01W\x015", "\x01H\x01W\x016", "\x01N\x01K\x017"];
	var width = pWidth;
	var border = (pOptions.random ? random(memeLib.BORDER_COUNT) : (pOptions.border || 0) % memeLib.BORDER_COUNT);
	var color = (pOptions.random ? random(colors.length) : (pOptions.color || 0) % colors.length);
	var justify = (pOptions.justify || 0) % memeLib.JUSTIFY_COUNT;
	// The preview has to fit the widest meme, which is 79 columns with the wide edit area.  That
	// uses the whole width of the screen, so the margins are smaller then.
	var COLS = Math.max(76, pMaxWidth);
	var ROWS = 21;
	var margin = Math.min(10, Math.floor((638 - COLS * 8) / 2));
	var fieldX = margin - (margin >= 10 ? 3 : 1); // The left edge of the field around the preview
	var win = new RIPUIWindow("Meme", COLS * 8 + margin * 2, RIPUI_TAB_H + ROWS * RIPUI_ROW_H + 58);
	var grid = new RIPUIGrid(win.x + margin, win.bodyY + 9, COLS, ROWS, RIPUI_ROW_H, RIPUI_BLACK);
	var info = new RIPUIGrid(win.x + margin, win.bodyY + ROWS * RIPUI_ROW_H + 14, COLS, 1, 10, RIPUI_GRAY);
	var meme = "";
	var draw = function(pPen) {
		meme = memeLib.generate(width, colors[color], border, memeText, justify);
		var lines = meme.split("\r\n");
		for (var row = 0; row < ROWS; ++row)
		{
			var chars = "";
			var attrs = "";
			var parts = (row < lines.length ? lines[row].split("\x01") : [""]);
			var state = new RIPUIAttrState();
			for (var i = 0; i < parts.length; ++i)
			{
				if (i > 0)
					state.apply("\x01" + parts[i].charAt(0));
				var part = (i > 0 ? parts[i].substr(1) : parts[i]);
				chars += part;
				attrs += charStr(String.fromCharCode(state.gridAttr()), part.length);
			}
			chars = (chars + charStr(" ", COLS)).substr(0, COLS);
			attrs = (attrs + charStr(String.fromCharCode(RIPUI_GRAY), COLS)).substr(0, COLS);
			grid.setRow(pPen, row, chars, attrs);
		}
		info.setRowText(pPen, 0, format("Border %d/%d (left, right)   Color %d/%d (up, down)   Width %d (+, -)", border + 1,
		                                memeLib.BORDER_COUNT, color + 1, colors.length, width), RIPUI_BLACK + RIPUI_GRAY * 16);
	};
	win.onPaint = function(pPen) {
		ripUIDrawField(pPen, RIPUI_BLACK, this.x + fieldX, this.bodyY + 7, this.x + this.w - 1 - fieldX, this.bodyY + 10 + ROWS * RIPUI_ROW_H);
		grid.reset();
		info.reset();
		draw(pPen);
	};
	win.addButtons([{ id: "B", label: "Border" }, { id: "C", label: "Color" }, { id: "J", label: "Justify" },
	                { id: "close", label: "Cancel" }, { id: "A", label: "Insert" }], -1);
	win.open();
	// For ripUIDrawControl()
	var control = {
		update: function() {
			draw(gRIPUI.pen);
			gRIPUI.pen.flush();
		}
	};
	var accepted = false;
	while (true)
	{
		var event = win.getEvent(false);
		var command = (event.type === "button" ? event.id : (event.type === "key" ? event.key : ""));
		if (command !== "close")
			command = command.toUpperCase();
		if (command === "close" || command === "Q" || command === CTRL_C)
			break;
		if (command === "A" || command === KEY_ENTER)
		{
			accepted = true;
			break;
		}
		switch (command)
		{
			case "B":
			case KEY_RIGHT:
				border = (border + 1) % memeLib.BORDER_COUNT;
				break;
			case KEY_LEFT:
				border = (border + memeLib.BORDER_COUNT - 1) % memeLib.BORDER_COUNT;
				break;
			case "C":
			case KEY_DOWN:
				color = (color + 1) % colors.length;
				break;
			case KEY_UP:
				color = (color + colors.length - 1) % colors.length;
				break;
			case KEY_HOME:
				color = 0;
				break;
			case KEY_END:
				color = colors.length - 1;
				break;
			case "J":
				justify = (justify + 1) % memeLib.JUSTIFY_COUNT;
				break;
			case "+":
			case "=":
				width = Math.min(width + 1, pMaxWidth);
				break;
			case "-":
				width = Math.max(width - 1, 10);
				break;
			default:
				continue;
		}
		ripUIDrawControl(control);
	}
	if (accepted)
		meme = memeLib.generate(width, colors[color], border, memeText, justify);
	win.close();
	return (accepted ? meme : "");
}
