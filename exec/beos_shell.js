// beos_shell.js - BeOS/Haiku-style command shell for Synchronet
//
// The commands and keys are those of the stock shell (default.js), but callers
// with a RIPscrip terminal (such as SyncTERM in a RIP mode) get a BeOS/Haiku-like
// desktop: tabbed windows, icon buttons, lists and dialogs that can be used with
// the mouse or the keyboard. Callers with any other terminal get default.js.
//
// To install: In SCFG->Command Shells, add a shell with an internal code of BEOS_SHELL
// (which is what makes Synchronet run beos_shell.js). Its access requirements are best left
// blank. If they include RIP, then Synchronet permanently changes the shell of a user
// who logs on once with another terminal; this script runs default.js for them instead.
//
// This is a single file. It only needs files that come with Synchronet, and all
// names shown are taken from the BBS's own configuration.
//
// Sections that have a window here: e-mail (menu, mailbox and message viewer),
// chat, QWK packets & settings, text files, external programs, message and file
// area selection, scan configuration, file lists, batch transfers, temp files,
// user settings, who's online, user lists, information and sysop commands.
// Reading and posting messages, file transfers and door games use the terminal's
// text screen, as they do in other shells.
//
// - The options in ctrl/modopts.ini that turn off commands in the stock modules
//   ([email_sec], [chat_sec], [msgscancfg], [filescancfg], [batchxfer],
//   [tempxfer], and the info commands in [shell]) also turn them off here.
// - The settings window is made from what user_settings.js puts in its menu, so it
//   follows any changes to that module (including a modified copy in mods).
// - If SCFG has another module in place of a stock one (e.g. a custom e-mail
//   section, message reader, file lister, or node list), that module is run instead
//   of the window. This goes by what is in SCFG: except for the settings, a modified
//   copy of a stock module that is only in the mods directory isn't noticed.

// @format.tab-size 4

"use strict";

require("sbbsdefs.js", "K_UPPER");
require("userdefs.js", "USER_RIP");
require("nodedefs.js", "NODE_MAIN");
require("smbdefs.js", "MSG_READ");
require("key_defs.js", "KEY_UP");
require("cga_defs.js", "LIGHTGRAY");
require("gettext.js", "gettext");
require("rip_lib.js", "RIPBarNumeric");
require("rip_scrollbar.js", "RIPScrollbar");
require("rip_lightbar_menu.js", "RIPLightbarMenu");
require("utf8_cp437.js", "utf8_cp437");
require("html2asc.js", "html2asc");
var mimehdr = load("mimehdr.js"); // It uses this name itself

// Another shell can use the windows here by loading this file into an object that has
// this variable, in which case nothing is displayed until it calls a function:
//   var beos = { BEOS_SHELL_LIBRARY: true };
//   load(beos, "beos_shell.js");
//   beos.openQWK();
var gIsLibrary = (typeof BEOS_SHELL_LIBRARY !== "undefined");

if (!gIsLibrary)
{
	if (!console.term_supports(USER_RIP))
	{
		load("default.js");
		exit(0);
	}
	load("termsetup.js");
	system.settings &= ~SYS_RA_EMU; // Use (R)e-read and (A)uto-reply keys
}
var shell = load({}, "shell_lib.js");

// ---- Drawing --------------------------------------------------------------------
// Some RIPscrip details that affect the code below:
//   - A filled polygon's outline isn't drawn when the drawing color is black (0),
//     so a black outline is sent as a separate polygon.
//   - SyncTERM doesn't draw the outline of an oval until it has received a "reset
//     windows" command. An outlined oval is therefore two filled ovals, one inside
//     the other.
//   - The "off" pixels of a fill pattern are painted with color 0, but the "off"
//     pixels of a line pattern are left alone. That is why shading is done with
//     patterned lines rather than fill patterns.
//   - A terminal can stretch the 350 rows of RIP graphics to a taller screen (such
//     as 480 rows). A bar is filled without gaps, but there can be an unpainted row
//     between two bars that only touch. Stacked bars must therefore overlap.

// ---- Palette ----------------------------------------------------------------
// Four of the 16 colors are replaced from the 64-color EGA master palette.
// The others keep their usual values. The replacements stay readable as text,
// in case something prints a message while this palette is loaded.

var BEOS_BLACK    = 0;
var BEOS_BLUE     = 1;   // 0055AA: Haiku desktop blue
var BEOS_GREEN    = 2;
var BEOS_TEAL     = 3;
var BEOS_RED      = 4;
var BEOS_SLATE    = 5;   // 5555AA: blended with BEOS_BLUE for the desktop
var BEOS_BROWN    = 6;
var BEOS_GRAY     = 7;
var BEOS_DKGRAY   = 8;
var BEOS_SKY      = 9;   // 55AAFF
var BEOS_LTGREEN  = 10;
var BEOS_LTCYAN   = 11;
var BEOS_LTRED    = 12;
var BEOS_AMBER    = 13;  // FFAA00: BeOS window tab
var BEOS_YELLOW   = 14;
var BEOS_WHITE    = 15;

// Each entry: color number, BeOS master color, default master color
var BEOS_PALETTE_CHANGES = [
	[BEOS_BLUE,  17, 1],
	[BEOS_SLATE, 49, 5],
	[BEOS_SKY,   43, 57],
	[BEOS_AMBER, 38, 61]
];

// Returns the RIP commands to load the BeOS palette
function beosPaletteLoadRIP()
{
	var rip = "";
	for (var i = 0; i < BEOS_PALETTE_CHANGES.length; ++i)
		rip += RIPOnePaletteNumeric(BEOS_PALETTE_CHANGES[i][0], BEOS_PALETTE_CHANGES[i][1]);
	return rip;
}

// Returns the RIP commands to go back to the default palette
function beosPaletteRestoreRIP()
{
	var rip = "";
	for (var i = 0; i < BEOS_PALETTE_CHANGES.length; ++i)
		rip += RIPOnePaletteNumeric(BEOS_PALETTE_CHANGES[i][0], BEOS_PALETTE_CHANGES[i][2]);
	return rip;
}

// ---- Pen --------------------------------------------------------------------

// Line patterns for blending, by coverage in quarters. Even and odd rows use
// different patterns so the dots don't line up in columns.
var BEOS_BLEND_PATTERNS = [
	null,
	[0x1111, 0x4444],
	[0x5555, 0xAAAA],
	[0xEEEE, 0xBBBB]
];

// Collects RIP drawing commands. The commands are in the 'rip' property.
function BeOSPen()
{
	this.rip = "";
	this.curColor = -1;
	this.curFill = -1;
	this.curPattern = -1;
	this.fontIsSet = false;
}

// Appends RIP commands that don't change the color, fill, line style, or font
BeOSPen.prototype.raw = function(pRIP)
{
	this.rip += pRIP;
};

// Appends RIP commands from another library, which can change any of those
BeOSPen.prototype.foreign = function(pRIP)
{
	this.rip += pRIP;
	this.curColor = -1;
	this.curFill = -1;
	this.curPattern = -1;
	this.fontIsSet = false;
};

BeOSPen.prototype.setColor = function(pColor)
{
	if (this.curColor !== pColor)
	{
		this.rip += RIPColorNumeric(pColor);
		this.curColor = pColor;
	}
};

BeOSPen.prototype.setFill = function(pColor)
{
	if (this.curFill !== pColor)
	{
		this.rip += RIPFillStyleNumeric(1, pColor);
		this.curFill = pColor;
	}
};

// pPattern: A 16-bit line pattern, or 0xFFFF for a solid line
BeOSPen.prototype.setPattern = function(pPattern)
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

// Filled rectangle, with no outline
BeOSPen.prototype.bar = function(pColor, pX0, pY0, pX1, pY1)
{
	this.setFill(pColor);
	this.rip += RIPBarNumeric(pX0, pY0, pX1, pY1);
};

BeOSPen.prototype.line = function(pColor, pX0, pY0, pX1, pY1)
{
	this.setPattern(0xFFFF);
	this.setColor(pColor);
	this.rip += RIPLineNumeric(pX0, pY0, pX1, pY1);
};

// Rectangle outline
BeOSPen.prototype.frame = function(pColor, pX0, pY0, pX1, pY1)
{
	this.setPattern(0xFFFF);
	this.setColor(pColor);
	this.rip += RIPRectangleNumeric(pX0, pY0, pX1, pY1);
};

// One-pixel bevel: one color for the top & left, another for the bottom & right
BeOSPen.prototype.bevel = function(pTopLeft, pBottomRight, pX0, pY0, pX1, pY1)
{
	this.line(pTopLeft, pX0, pY0, pX1, pY0);
	this.line(pTopLeft, pX0, pY0, pX0, pY1);
	this.line(pBottomRight, pX0, pY1, pX1, pY1);
	this.line(pBottomRight, pX1, pY0, pX1, pY1);
};

// Lays pColor over what is already on the screen, covering pQuarters/4 of the
// pixels. This is used for soft shadows and for blending two colors.
BeOSPen.prototype.blend = function(pColor, pQuarters, pX0, pY0, pX1, pY1)
{
	if (pQuarters <= 0 || pX1 < pX0)
		return;
	if (pQuarters >= 4)
	{
		this.bar(pColor, pX0, pY0, pX1, pY1);
		return;
	}
	this.setColor(pColor);
	// All rows that share a pattern are sent together, to save style changes
	for (var parity = 0; parity < 2; ++parity)
	{
		for (var y = pY0; y <= pY1; ++y)
		{
			if ((y & 1) !== parity)
				continue;
			this.setPattern(BEOS_BLEND_PATTERNS[pQuarters][parity]);
			this.rip += RIPLineNumeric(pX0, y, pX1, y);
		}
	}
};

// Vertical gradient through a list of colors, from top to bottom. Each step is
// filled down to the bottom of the gradient, and the next step is drawn over it,
// so that no gaps show between the steps on a stretched screen.
BeOSPen.prototype.gradient = function(pColors, pX0, pY0, pX1, pY1)
{
	var height = pY1 - pY0 + 1;
	var numSteps = (pColors.length - 1) * 4;
	for (var step = 0; step <= numSteps; ++step)
	{
		var top = pY0 + Math.floor(step * height / (numSteps + 1));
		var bottom = pY0 + Math.floor((step + 1) * height / (numSteps + 1)) - 1;
		if (bottom < top)
			continue;
		var colorIdx = Math.floor(step / 4);
		this.bar(pColors[colorIdx], pX0, top, pX1, pY1);
		if (step % 4 > 0)
			this.blend(pColors[colorIdx + 1], step % 4, pX0, top, pX1, bottom);
	}
};

// Filled polygon.
//
// Parameters:
//  pFill: The fill color
//  pOutline: The outline color, or null for no outline
//  pCoords: The points, as [x0, y0, x1, y1, ...]
BeOSPen.prototype.polygon = function(pFill, pOutline, pCoords)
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

// Filled oval. pOutline can be null for no outline.
BeOSPen.prototype.oval = function(pFill, pOutline, pX, pY, pRadX, pRadY)
{
	this.setPattern(0xFFFF);
	var radX = pRadX;
	var radY = pRadY;
	if (typeof(pOutline) === "number")
	{
		this.setFill(pOutline);
		this.setColor(pOutline);
		this.rip += RIPFilledOvalNumeric(pX, pY, radX, radY);
		--radX;
		--radY;
		if (radX < 1 || radY < 1)
			return;
	}
	this.setFill(pFill);
	this.setColor(pFill);
	this.rip += RIPFilledOvalNumeric(pX, pY, radX, radY);
};

// Backslash, vertical bar, and exclamation mark are special in RIPscrip text
function escapeRIP(pText)
{
	return pText.replace(/([\\|!])/g, "\\$1");
}

// Text in the 8x8 font. pBold draws it twice, one pixel apart.
BeOSPen.prototype.text = function(pColor, pX, pY, pText, pBold)
{
	if (typeof(pText) !== "string" || pText.length === 0)
		return;
	if (!this.fontIsSet)
	{
		this.rip += RIPFontStyleNumeric(0, 0, 1, 0);
		this.fontIsSet = true;
	}
	this.setColor(pColor);
	var text = escapeRIP(pText);
	this.rip += RIPTextXYNumeric(pX, pY, text);
	if (pBold)
		this.rip += RIPTextXYNumeric(pX + 1, pY, text);
};

// Double-size (16x16) text
BeOSPen.prototype.bigText = function(pColor, pX, pY, pText)
{
	this.rip += RIPFontStyleNumeric(0, 0, 2, 0);
	this.fontIsSet = true;
	this.text(pColor, pX, pY, pText, false);
	this.rip += RIPFontStyleNumeric(0, 0, 1, 0);
};

// ---- Icons ------------------------------------------------------------------
// The icons are drawn on a 32x32 grid and lit from the upper left, with dark
// outlines, as BeOS icons are. Each function in BEOS_ICONS gets a BeOSIconGrid,
// which converts grid coordinates to screen coordinates. 'big' is false when
// the icon is scaled down, and is used to leave out details that won't fit.

function BeOSIconGrid(pPen, pX, pY, pSize)
{
	this.pen = pPen;
	this.x = pX;
	this.y = pY;
	this.scale = (pSize - 1) / 31;
	this.big = (pSize >= 28);
	this.tilted = false;
}
BeOSIconGrid.prototype.gx = function(pX)
{
	return this.x + Math.round(pX * this.scale);
};
// The X coordinate is needed because the right side is higher when tilted
BeOSIconGrid.prototype.gy = function(pY, pX)
{
	var y = pY;
	if (this.tilted)
		y = 16 + (pY - 16) * 0.86 + (15 - pX) * 0.25;
	return this.y + Math.max(0, Math.min(Math.round(31 * this.scale), Math.round(y * this.scale)));
};
BeOSIconGrid.prototype.points = function(pCoords)
{
	var coords = [];
	for (var i = 0; i < pCoords.length; ++i)
		coords.push(i % 2 === 0 ? this.gx(pCoords[i]) : this.gy(pCoords[i], pCoords[i-1]));
	return coords;
};
// Polygon with a black outline
BeOSIconGrid.prototype.poly = function(pFill, pCoords)
{
	this.pen.polygon(pFill, BEOS_BLACK, this.points(pCoords));
};
// Polygon without an outline, for highlights and shading
BeOSIconGrid.prototype.shade = function(pFill, pCoords)
{
	this.pen.polygon(pFill, null, this.points(pCoords));
};
BeOSIconGrid.prototype.bar = function(pFill, pX0, pY0, pX1, pY1)
{
	if (this.tilted)
		this.shade(pFill, [pX0,pY0, pX1,pY0, pX1,pY1, pX0,pY1]);
	else
		this.pen.bar(pFill, this.gx(pX0), this.gy(pY0, pX0), this.gx(pX1), this.gy(pY1, pX1));
};
// Rectangle with a black outline
BeOSIconGrid.prototype.box = function(pFill, pX0, pY0, pX1, pY1)
{
	if (this.tilted)
	{
		this.poly(pFill, [pX0,pY0, pX1,pY0, pX1,pY1, pX0,pY1]);
		return;
	}
	this.bar(pFill, pX0, pY0, pX1, pY1);
	this.pen.frame(BEOS_BLACK, this.gx(pX0), this.gy(pY0, pX0), this.gx(pX1), this.gy(pY1, pX1));
};
BeOSIconGrid.prototype.line = function(pColor, pX0, pY0, pX1, pY1)
{
	this.pen.line(pColor, this.gx(pX0), this.gy(pY0, pX0), this.gx(pX1), this.gy(pY1, pX1));
};
// Oval. pOutlined is true for a black outline.
BeOSIconGrid.prototype.oval = function(pFill, pOutlined, pX, pY, pRadX, pRadY)
{
	this.pen.oval(pFill, pOutlined ? BEOS_BLACK : null, this.gx(pX), this.gy(pY, pX),
	              Math.max(1, Math.round(pRadX * this.scale)), Math.max(1, Math.round(pRadY * this.scale)));
};
// Shaded ball: dark rim, body color, and a highlight at the upper left
BeOSIconGrid.prototype.ball = function(pDark, pBody, pLight, pX, pY, pRadius)
{
	this.oval(pDark, true, pX, pY, pRadius, pRadius);
	this.oval(pBody, false, pX - 1, pY - 1, pRadius - 2.5, pRadius - 2.5);
	this.oval(pLight, false, pX - pRadius * 0.35, pY - pRadius * 0.4, pRadius * 0.25, pRadius * 0.22);
};
// Soft shadow on the ground, to the lower right
BeOSIconGrid.prototype.shadow = function(pX0, pY0, pX1, pY1)
{
	// The shadow is on the ground, so it is never tilted
	this.pen.blend(BEOS_DKGRAY, 2, this.gx(pX0), this.y + Math.round(pY0 * this.scale),
	               this.gx(pX1), this.y + Math.round(pY1 * this.scale));
};

// ---- Parts that several icons use ----

function beosIconFolderBack(g)
{
	g.shadow(9, 27, 31, 30);
	g.poly(BEOS_AMBER, [2,9, 4,6, 11,4, 13,6, 25,4, 27,8, 27,24, 5,28]);
}
function beosIconFolderFront(g)
{
	g.poly(BEOS_YELLOW, [1,14, 24,10, 29,24, 6,29]);
	g.shade(BEOS_AMBER, [6,25, 27,21, 28,23, 7,27]);
	g.line(BEOS_WHITE, 3, 15, 23, 11);
}
function beosIconFolder(g)
{
	beosIconFolderBack(g);
	g.poly(BEOS_WHITE, [6,9, 24,6, 25,20, 8,23]);
	beosIconFolderFront(g);
}
// Sheet of paper with a folded corner
function beosIconPage(g)
{
	g.shadow(9, 28, 28, 30);
	g.poly(BEOS_WHITE, [6,2, 19,2, 25,8, 25,28, 6,28]);
	g.poly(BEOS_GRAY, [19,2, 19,8, 25,8]);
	g.line(BEOS_GRAY, 24, 10, 24, 27);
	g.line(BEOS_GRAY, 8, 27, 24, 27);
}
function beosIconLines(g, pColor, pX0, pX1, pYs)
{
	for (var i = 0; i < pYs.length; ++i)
		g.line(pColor, pX0, pYs[i], pX1, pYs[i]);
}
function beosIconPencil(g)
{
	g.poly(BEOS_AMBER, [24,8, 29,13, 17,26, 12,21]);
	g.line(BEOS_YELLOW, 24, 10, 14, 21);
	g.poly(BEOS_LTRED, [24,8, 27,5, 31,9, 29,13]);
	g.poly(BEOS_WHITE, [12,21, 17,26, 10,28]);
	g.line(BEOS_BLACK, 10, 28, 12, 26);
}
// Head and shoulders
function beosIconPerson(g, pX, pY, pDark, pBody, pLight)
{
	g.poly(pDark, [pX-8,pY+17, pX-7,pY+10, pX-3,pY+7, pX+4,pY+7, pX+8,pY+10, pX+9,pY+17]);
	g.shade(pBody, [pX-6,pY+15, pX-5,pY+11, pX-2,pY+9, pX+2,pY+9, pX+4,pY+11, pX+4,pY+15]);
	g.line(pLight, pX-5, pY+11, pX-2, pY+9);
	g.oval(BEOS_AMBER, true, pX, pY+2, 5, 6);
	g.oval(BEOS_YELLOW, false, pX-1, pY+1, 2, 3);
}
function beosIconLens(g, pX, pY)
{
	g.poly(BEOS_BROWN, [pX+5,pY+7, pX+7,pY+5, pX+14,pY+12, pX+12,pY+14]);
	g.line(BEOS_AMBER, pX+7, pY+7, pX+12, pY+12);
	g.oval(BEOS_DKGRAY, true, pX, pY, 9, 9);
	g.oval(BEOS_LTCYAN, true, pX, pY, 6, 6);
	g.shade(BEOS_WHITE, [pX-4,pY, pX-1,pY-4, pX+1,pY-4, pX-3,pY+1]);
}
// Arrow pointing left or right
function beosIconArrow(g, pRight, pX, pDark, pBody, pLight)
{
	var dir = (pRight ? 1 : -1);
	g.poly(pBody, [pX-10*dir,11, pX,11, pX,4, pX+12*dir,16, pX,28, pX,21, pX-10*dir,21]);
	g.shade(pDark, [pX-9*dir,18, pX+1*dir,18, pX+1*dir,25, pX+10*dir,16, pX+1*dir,16, pX-9*dir,16]);
	g.line(pLight, pX-9*dir, 12, pX+1*dir, 12);
	g.line(pLight, pX+1*dir, 7, pX+9*dir, 15);
}
function beosIconBubble(g, pX, pY, pW, pH, pTailLeft, pFill, pShade)
{
	var x1 = pX + pW;
	var y1 = pY + pH;
	if (pTailLeft)
		g.poly(pFill, [pX+2,pY, x1-2,pY, x1,pY+2, x1,y1-2, x1-2,y1, pX+9,y1, pX+3,y1+5, pX+4,y1, pX+2,y1, pX,y1-2, pX,pY+2]);
	else
		g.poly(pFill, [pX+2,pY, x1-2,pY, x1,pY+2, x1,y1-2, x1-2,y1, x1-3,y1, x1-2,y1+5, x1-8,y1, pX+2,y1, pX,y1-2, pX,pY+2]);
	g.line(pShade, pX+3, y1-1, x1-2, y1-1);
	g.line(pShade, x1-1, pY+3, x1-1, y1-2);
}
function beosIconMonitor(g, pScreen)
{
	g.shadow(8, 27, 30, 30);
	g.poly(BEOS_GRAY, [9,24, 21,24, 25,28, 5,28]);
	g.poly(BEOS_DKGRAY, [26,4, 29,7, 29,21, 26,24]);
	g.box(BEOS_GRAY, 3, 3, 26, 24);
	g.line(BEOS_WHITE, 4, 4, 25, 4);
	g.line(BEOS_WHITE, 4, 4, 4, 23);
	g.box(pScreen, 6, 7, 23, 20);
}
function beosIconBadge(g, pBody, pLight)
{
	g.oval(pBody, true, 23, 23, 8, 8);
	g.oval(pLight, false, 20, 20, 2, 2);
}

var BEOS_ICONS = {
	folder: beosIconFolder,
	mail: function(g)
	{
		g.shadow(6, 25, 31, 28);
		g.box(BEOS_WHITE, 2, 7, 28, 25);
		g.shade(BEOS_GRAY, [3,24, 11,16, 19,16, 27,24]);
		g.line(BEOS_DKGRAY, 3, 24, 11, 16);
		g.line(BEOS_DKGRAY, 27, 24, 19, 16);
		g.poly(BEOS_WHITE, [2,7, 28,7, 15,18]);
		if (g.big)
		{
			g.line(BEOS_GRAY, 6, 9, 15, 16);
			g.line(BEOS_GRAY, 15, 16, 24, 9);
			g.oval(BEOS_LTRED, true, 15, 18, 3, 3);
			g.bar(BEOS_WHITE, 14, 17, 14, 17);
		}
		else
			g.oval(BEOS_LTRED, false, 15, 18, 2, 2);
	},
	inbox: function(g)
	{
		beosIconFolderBack(g);
		g.poly(BEOS_WHITE, [6,6, 24,3, 26,16, 8,20]);
		g.line(BEOS_DKGRAY, 7, 7, 16, 11);
		g.line(BEOS_DKGRAY, 16, 11, 23, 4);
		beosIconFolderFront(g);
	},
	hourglass: function(g)
	{
		g.shadow(10, 28, 28, 30);
		g.poly(BEOS_LTCYAN, [8,6, 23,6, 22,11, 17,16, 22,21, 23,26, 8,26, 9,21, 14,16, 9,11]);
		g.shade(BEOS_WHITE, [10,7, 12,7, 12,11, 10,10]);
		g.shade(BEOS_AMBER, [11,11, 20,11, 16,15, 15,15]);
		g.shade(BEOS_AMBER, [10,25, 15,20, 16,20, 21,25]);
		g.line(BEOS_AMBER, 15, 15, 15, 20);
		g.box(BEOS_BROWN, 5, 2, 26, 6);
		g.line(BEOS_AMBER, 6, 3, 25, 3);
		g.box(BEOS_BROWN, 5, 26, 26, 30);
		g.line(BEOS_AMBER, 6, 27, 25, 27);
	},
	chart: function(g)
	{
		g.shadow(6, 28, 31, 30);
		g.box(BEOS_WHITE, 2, 3, 28, 28);
		if (g.big)
			beosIconLines(g, BEOS_GRAY, 4, 26, [8, 13, 18]);
		g.box(BEOS_LTGREEN, 5, 17, 10, 26);
		g.bar(BEOS_GREEN, 9, 18, 9, 25);
		g.box(BEOS_SKY, 12, 7, 17, 26);
		g.bar(BEOS_BLUE, 16, 8, 16, 25);
		g.box(BEOS_YELLOW, 19, 12, 24, 26);
		g.bar(BEOS_AMBER, 23, 13, 23, 25);
	},
	phone: function(g)
	{
		g.shadow(6, 26, 31, 29);
		g.poly(BEOS_RED, [7,14, 23,14, 28,26, 2,26]);
		g.shade(BEOS_LTRED, [8,15, 22,15, 23,18, 6,18]);
		g.poly(BEOS_LTRED, [1,7, 6,4, 24,4, 29,7, 29,13, 22,13, 21,9, 9,9, 8,13, 1,13]);
		g.line(BEOS_WHITE, 6, 5, 23, 5);
		g.oval(BEOS_WHITE, true, 15, 20, 5, 4);
		if (g.big)
			g.oval(BEOS_GRAY, true, 15, 20, 2, 1);
	},
	people: function(g)
	{
		g.shadow(6, 27, 31, 29);
		beosIconPerson(g, 21, 3, BEOS_GREEN, BEOS_LTGREEN, BEOS_WHITE);
		beosIconPerson(g, 10, 10, BEOS_BLUE, BEOS_SKY, BEOS_WHITE);
	},
	person: function(g)
	{
		g.shadow(8, 27, 30, 29);
		g.poly(BEOS_BLUE, [4,28, 5,20, 10,16, 21,16, 26,20, 27,28]);
		g.shade(BEOS_SKY, [6,26, 7,21, 11,18, 17,18, 20,21, 20,26]);
		g.oval(BEOS_AMBER, true, 15, 9, 7, 8);
		g.oval(BEOS_YELLOW, false, 13, 8, 4, 5);
	},
	calendar: function(g)
	{
		g.shadow(6, 28, 30, 30);
		g.box(BEOS_WHITE, 3, 5, 27, 28);
		g.box(BEOS_RED, 3, 5, 27, 12);
		g.line(BEOS_LTRED, 4, 6, 26, 6);
		g.box(BEOS_GRAY, 8, 2, 10, 8);
		g.box(BEOS_GRAY, 20, 2, 22, 8);
		for (var row = 0; row < 3; ++row)
		{
			for (var col = 0; col < 4; ++col)
			{
				var isToday = (row === 1 && col === 2);
				g.bar(isToday ? BEOS_LTRED : BEOS_DKGRAY, 6 + col * 5, 15 + row * 4, 8 + col * 5, 16 + row * 4);
			}
		}
	},
	ballot: function(g)
	{
		g.shadow(7, 27, 31, 30);
		g.poly(BEOS_BLUE, [23,15, 28,11, 28,23, 23,28]);
		g.box(BEOS_SKY, 3, 15, 23, 28);
		g.line(BEOS_WHITE, 4, 16, 22, 16);
		g.poly(BEOS_LTCYAN, [3,15, 8,11, 28,11, 23,15]);
		g.line(BEOS_BLACK, 9, 13, 22, 13);
		g.poly(BEOS_WHITE, [9,2, 21,2, 21,13, 9,13]);
		g.line(BEOS_RED, 12, 7, 14, 10);
		g.line(BEOS_RED, 14, 10, 18, 4);
		g.line(BEOS_RED, 13, 7, 14, 9);
		if (g.big)
			g.shade(BEOS_WHITE, [10,20, 12,20, 13,22, 16,18, 17,19, 13,25]);
	},
	globe: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_BLUE, true, 15, 15, 13, 13);
		g.oval(BEOS_SKY, false, 13, 13, 10, 10);
		g.shade(BEOS_GREEN, [6,9, 11,4, 17,5, 16,10, 12,12, 11,17, 6,14]);
		g.shade(BEOS_LTGREEN, [8,8, 11,5, 15,6, 14,9, 10,11]);
		g.shade(BEOS_GREEN, [17,14, 23,12, 26,16, 22,22, 18,25, 16,19]);
		g.shade(BEOS_LTGREEN, [18,15, 22,13, 23,16, 19,20]);
		g.shade(BEOS_WHITE, [7,7, 9,5, 10,5, 7,9]);
	},
	pencil: function(g)
	{
		beosIconPage(g);
		beosIconLines(g, BEOS_SKY, 9, 16, [9, 13, 17]);
		beosIconPencil(g);
	},
	quote: function(g)
	{
		beosIconBubble(g, 2, 3, 26, 19, true, BEOS_WHITE, BEOS_GRAY);
		beosIconLines(g, BEOS_BLUE, 6, 23, [8]);
		beosIconLines(g, BEOS_BLUE, 6, 20, [12]);
		beosIconLines(g, BEOS_BLUE, 6, 15, [16]);
	},
	terminal: function(g)
	{
		beosIconMonitor(g, BEOS_BLACK);
		g.line(BEOS_LTGREEN, 8, 10, 11, 13);
		g.line(BEOS_LTGREEN, 11, 13, 8, 16);
		g.line(BEOS_LTGREEN, 13, 17, 18, 17);
	},
	computer: function(g)
	{
		beosIconMonitor(g, BEOS_BLUE);
		g.shade(BEOS_SKY, [7,8, 18,8, 9,19, 7,19]);
		g.line(BEOS_WHITE, 8, 9, 13, 9);
	},
	key: function(g)
	{
		g.shadow(12, 26, 30, 28);
		g.poly(BEOS_AMBER, [14,12, 18,10, 28,21, 28,26, 23,26, 23,23, 20,23, 20,20, 17,20]);
		g.line(BEOS_YELLOW, 17, 13, 26, 23);
		g.oval(BEOS_AMBER, true, 10, 9, 8, 8);
		g.oval(BEOS_YELLOW, false, 9, 8, 5, 5);
		g.oval(BEOS_DKGRAY, true, 8, 7, 2, 2);
	},
	wrench: function(g)
	{
		g.shadow(12, 27, 30, 29);
		g.poly(BEOS_GRAY, [3,8, 8,13, 13,11, 13,6, 9,2, 14,1, 19,6, 18,12, 29,23, 29,28, 24,28, 13,17, 8,18, 3,13]);
		g.line(BEOS_WHITE, 14, 3, 17, 7);
		g.line(BEOS_WHITE, 16, 13, 27, 24);
		g.line(BEOS_DKGRAY, 14, 16, 25, 27);
	},
	gear: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.poly(BEOS_GRAY, [13,2, 18,2, 19,6, 23,4, 27,8, 25,12, 29,13, 29,18, 25,19, 27,23, 23,27, 19,25, 18,29, 13,29,
		                   12,25, 8,27, 4,23, 6,19, 2,18, 2,13, 6,12, 4,8, 8,4, 12,6]);
		g.oval(BEOS_WHITE, false, 14, 14, 8, 8);
		g.oval(BEOS_GRAY, false, 16, 16, 8, 8);
		g.oval(BEOS_BLUE, true, 15, 15, 5, 5);
		g.oval(BEOS_SKY, false, 14, 14, 2, 2);
	},
	book: function(g)
	{
		g.shadow(5, 26, 31, 28);
		g.poly(BEOS_BLUE, [1,7, 15,10, 30,7, 30,25, 15,28, 1,25]);
		g.poly(BEOS_WHITE, [3,4, 10,3, 15,7, 15,26, 10,22, 3,23]);
		g.poly(BEOS_WHITE, [28,4, 21,3, 15,7, 15,26, 21,22, 28,23]);
		g.shade(BEOS_GRAY, [16,8, 18,6, 18,23, 16,25]);
		beosIconLines(g, BEOS_DKGRAY, 5, 11, [9, 13, 17]);
		beosIconLines(g, BEOS_DKGRAY, 21, 26, [9, 13, 17]);
	},
	list: function(g)
	{
		beosIconPage(g);
		g.bar(BEOS_LTRED, 9, 9, 11, 11);
		g.bar(BEOS_SKY, 9, 15, 11, 17);
		g.bar(BEOS_GREEN, 9, 21, 11, 23);
		beosIconLines(g, BEOS_DKGRAY, 14, 21, [10, 16, 22]);
	},
	indexed: function(g)
	{
		g.shadow(6, 28, 31, 30);
		g.box(BEOS_WHITE, 5, 2, 26, 12);
		g.box(BEOS_WHITE, 3, 7, 28, 18);
		g.box(BEOS_LTCYAN, 3, 7, 14, 11);
		g.box(BEOS_AMBER, 1, 14, 30, 28);
		g.line(BEOS_YELLOW, 2, 15, 29, 15);
		g.box(BEOS_WHITE, 9, 18, 22, 23);
		if (g.big)
			g.line(BEOS_DKGRAY, 12, 20, 19, 20);
	},
	search: function(g)
	{
		beosIconPage(g);
		beosIconLines(g, BEOS_DKGRAY, 9, 16, [7]);
		beosIconLines(g, BEOS_DKGRAY, 9, 21, [23]);
		beosIconLens(g, 15, 15);
	},
	find: function(g)
	{
		g.shadow(12, 28, 30, 30);
		beosIconLens(g, 12, 12);
	},
	searchFolder: function(g)
	{
		beosIconFolder(g);
		beosIconLens(g, 17, 17);
	},
	newMail: function(g)
	{
		BEOS_ICONS.mail(g);
		g.poly(BEOS_YELLOW, [23,1, 25,5, 30,4, 27,8, 31,12, 26,12, 24,16, 21,12, 16,13, 19,8, 16,4, 21,5]);
	},
	toYou: function(g)
	{
		BEOS_ICONS.person(g);
		g.poly(BEOS_LTRED, [30,17, 24,17, 24,13, 16,20, 24,27, 24,23, 30,23]);
		g.line(BEOS_WHITE, 23, 16, 19, 20);
	},
	fromYou: function(g)
	{
		BEOS_ICONS.person(g);
		g.poly(BEOS_LTGREEN, [16,17, 22,17, 22,13, 30,20, 22,27, 22,23, 16,23]);
		g.line(BEOS_WHITE, 17, 18, 23, 18);
	},
	"package": function(g)
	{
		g.shadow(12, 26, 31, 29);
		g.poly(BEOS_AMBER, [2,9, 14,14, 14,29, 2,23]);
		g.poly(BEOS_BROWN, [14,14, 28,9, 28,23, 14,29]);
		g.poly(BEOS_YELLOW, [2,9, 16,4, 28,9, 14,14]);
		g.shade(BEOS_WHITE, [8,7, 10,6, 22,11, 20,12]);
		g.shade(BEOS_WHITE, [20,13, 22,12, 22,16, 20,17]);
	},
	jump: function(g)
	{
		beosIconFolder(g);
		g.poly(BEOS_LTGREEN, [10,17, 18,17, 18,12, 28,20, 18,28, 18,23, 10,23]);
		g.line(BEOS_WHITE, 11, 18, 19, 18);
	},
	info: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_BLUE, true, 15, 15, 13, 13);
		g.oval(BEOS_SKY, false, 14, 14, 10, 10);
		g.bar(BEOS_WHITE, 14, 7, 17, 10);
		g.bar(BEOS_WHITE, 12, 13, 17, 14);
		g.bar(BEOS_WHITE, 14, 14, 17, 22);
		g.bar(BEOS_WHITE, 12, 22, 19, 23);
	},
	note: function(g)
	{
		g.shadow(7, 27, 30, 30);
		g.poly(BEOS_YELLOW, [3,5, 27,5, 27,21, 20,28, 3,28]);
		g.poly(BEOS_AMBER, [20,28, 20,21, 27,21]);
		beosIconLines(g, BEOS_BROWN, 7, 22, [12, 16]);
		beosIconLines(g, BEOS_BROWN, 7, 16, [20]);
		g.oval(BEOS_LTRED, g.big, 15, 5, 3, 3);
	},
	picture: function(g)
	{
		g.shadow(6, 27, 31, 30);
		g.box(BEOS_BROWN, 1, 4, 29, 27);
		g.line(BEOS_AMBER, 2, 5, 28, 5);
		g.line(BEOS_AMBER, 2, 5, 2, 26);
		g.box(BEOS_SKY, 5, 8, 25, 23);
		g.oval(BEOS_YELLOW, false, 20, 12, 2, 2);
		g.shade(BEOS_GREEN, [6,22, 12,13, 17,22]);
		g.shade(BEOS_LTGREEN, [14,22, 19,17, 24,22]);
	},
	nodes: function(g)
	{
		g.line(BEOS_BLACK, 15, 8, 6, 23);
		g.line(BEOS_BLACK, 15, 8, 25, 23);
		g.line(BEOS_BLACK, 6, 23, 25, 23);
		g.ball(BEOS_RED, BEOS_LTRED, BEOS_WHITE, 15, 8, 6);
		g.ball(BEOS_BLUE, BEOS_SKY, BEOS_WHITE, 7, 23, 6);
		g.ball(BEOS_GREEN, BEOS_LTGREEN, BEOS_WHITE, 24, 23, 6);
	},
	face: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_AMBER, true, 15, 15, 13, 13);
		g.oval(BEOS_YELLOW, false, 14, 14, 10, 10);
		g.bar(BEOS_BLACK, 10, 10, 11, 13);
		g.bar(BEOS_BLACK, 18, 10, 19, 13);
		g.line(BEOS_BLACK, 8, 18, 12, 22);
		g.line(BEOS_BLACK, 12, 22, 18, 22);
		g.line(BEOS_BLACK, 18, 22, 22, 18);
	},
	next: function(g) { beosIconArrow(g, true, 15, BEOS_BLUE, BEOS_SKY, BEOS_WHITE); },
	prev: function(g) { beosIconArrow(g, false, 16, BEOS_BLUE, BEOS_SKY, BEOS_WHITE); },
	nextGroup: function(g) { beosIconArrow(g, true, 15, BEOS_GREEN, BEOS_LTGREEN, BEOS_WHITE); },
	prevGroup: function(g) { beosIconArrow(g, false, 16, BEOS_GREEN, BEOS_LTGREEN, BEOS_WHITE); },
	tree: function(g)
	{
		g.line(BEOS_BLACK, 7, 9, 7, 25);
		g.line(BEOS_BLACK, 7, 15, 15, 15);
		g.line(BEOS_BLACK, 7, 25, 15, 25);
		g.box(BEOS_YELLOW, 2, 2, 14, 10);
		g.line(BEOS_AMBER, 3, 9, 13, 9);
		g.box(BEOS_YELLOW, 15, 11, 28, 19);
		g.line(BEOS_AMBER, 16, 18, 27, 18);
		g.box(BEOS_YELLOW, 15, 22, 28, 30);
		g.line(BEOS_AMBER, 16, 29, 27, 29);
	},
	drives: function(g)
	{
		g.shadow(8, 28, 31, 30);
		for (var i = 0; i < 3; ++i)
		{
			var y = 21 - i * 9;
			g.poly(BEOS_DKGRAY, [26,y, 30,y-3, 30,y+4, 26,y+7]);
			g.box(BEOS_GRAY, 1, y, 26, y + 7);
			g.line(BEOS_WHITE, 2, y + 1, 25, y + 1);
			g.bar(BEOS_LTGREEN, 21, y + 3, 23, y + 4);
			g.line(BEOS_DKGRAY, 4, y + 4, 15, y + 4);
		}
		g.poly(BEOS_WHITE, [1,3, 5,0, 30,0, 26,3]);
	},
	target: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_RED, true, 15, 15, 13, 13);
		g.oval(BEOS_WHITE, false, 15, 15, 9, 9);
		g.oval(BEOS_LTRED, false, 15, 15, 6, 6);
		g.oval(BEOS_WHITE, false, 15, 15, 2, 2);
	},
	download: function(g)
	{
		g.shadow(7, 27, 31, 30);
		g.poly(BEOS_GRAY, [2,19, 9,19, 11,23, 20,23, 22,19, 28,19, 28,28, 2,28]);
		g.line(BEOS_WHITE, 3, 20, 8, 20);
		g.poly(BEOS_SKY, [11,1, 20,1, 20,10, 26,10, 15,21, 5,10, 11,10]);
		g.shade(BEOS_BLUE, [17,2, 19,2, 19,11, 23,11, 16,18, 16,12]);
		g.line(BEOS_WHITE, 12, 2, 12, 11);
	},
	upload: function(g)
	{
		g.shadow(7, 27, 31, 30);
		g.poly(BEOS_GRAY, [2,19, 9,19, 11,23, 20,23, 22,19, 28,19, 28,28, 2,28]);
		g.line(BEOS_WHITE, 3, 20, 8, 20);
		g.poly(BEOS_LTGREEN, [15,1, 26,12, 20,12, 20,21, 11,21, 11,12, 5,12]);
		g.shade(BEOS_GREEN, [16,4, 23,11, 19,11, 19,20, 16,20]);
		g.line(BEOS_WHITE, 15, 2, 7, 10);
	},
	view: function(g)
	{
		beosIconPage(g);
		beosIconLines(g, BEOS_DKGRAY, 9, 16, [6]);
		beosIconLines(g, BEOS_DKGRAY, 9, 21, [25]);
		g.poly(BEOS_WHITE, [2,16, 9,10, 20,10, 28,16, 20,22, 9,22]);
		g.oval(BEOS_BLUE, false, 15, 16, 5, 5);
		g.oval(BEOS_BLACK, false, 15, 16, 2, 2);
		g.bar(BEOS_WHITE, 13, 14, 13, 14);
	},
	newFile: function(g)
	{
		beosIconPage(g);
		beosIconLines(g, BEOS_DKGRAY, 9, 20, [18, 22]);
		g.poly(BEOS_YELLOW, [21,1, 23,6, 29,5, 26,10, 30,14, 24,14, 22,19, 19,14, 13,15, 16,10, 13,5, 19,6]);
	},
	stack: function(g)
	{
		g.shadow(8, 27, 31, 30);
		g.poly(BEOS_GRAY, [2,22, 16,16, 29,21, 15,28]);
		g.poly(BEOS_SKY, [2,17, 16,11, 29,16, 15,23]);
		g.poly(BEOS_LTGREEN, [2,12, 16,6, 29,11, 15,18]);
		g.poly(BEOS_WHITE, [2,7, 16,1, 29,6, 15,13]);
	},
	clockPage: function(g)
	{
		beosIconPage(g);
		beosIconLines(g, BEOS_DKGRAY, 9, 16, [7, 11]);
		g.oval(BEOS_AMBER, true, 21, 21, 9, 9);
		g.oval(BEOS_WHITE, false, 21, 21, 6, 6);
		g.line(BEOS_BLACK, 21, 21, 21, 16);
		g.line(BEOS_BLACK, 21, 21, 24, 21);
	},
	trash: function(g)
	{
		g.shadow(10, 27, 29, 30);
		g.poly(BEOS_GRAY, [5,9, 25,9, 23,29, 7,29]);
		g.shade(BEOS_WHITE, [8,11, 11,11, 11,27, 9,27]);
		g.shade(BEOS_DKGRAY, [20,11, 23,11, 21,27, 19,27]);
		g.line(BEOS_DKGRAY, 15, 12, 15, 27);
		g.box(BEOS_GRAY, 3, 5, 27, 9);
		g.line(BEOS_WHITE, 4, 6, 26, 6);
		g.box(BEOS_GRAY, 11, 2, 19, 5);
	},
	chat: function(g)
	{
		beosIconBubble(g, 11, 2, 19, 13, false, BEOS_YELLOW, BEOS_AMBER);
		beosIconBubble(g, 1, 10, 20, 14, true, BEOS_WHITE, BEOS_GRAY);
		g.oval(BEOS_BLUE, false, 6, 17, 1, 1);
		g.oval(BEOS_BLUE, false, 11, 17, 1, 1);
		g.oval(BEOS_BLUE, false, 16, 17, 1, 1);
	},
	lock: function(g)
	{
		g.shadow(9, 28, 29, 30);
		g.oval(BEOS_GRAY, true, 15, 11, 9, 9);
		g.oval(BEOS_DKGRAY, true, 15, 11, 5, 5);
		g.box(BEOS_AMBER, 4, 13, 26, 28);
		g.line(BEOS_YELLOW, 5, 14, 25, 14);
		g.line(BEOS_YELLOW, 5, 14, 5, 27);
		g.line(BEOS_BROWN, 6, 27, 25, 27);
		g.oval(BEOS_BLACK, false, 15, 19, 2, 2);
		g.bar(BEOS_BLACK, 15, 20, 16, 24);
	},
	hash: function(g)
	{
		beosIconBubble(g, 2, 2, 26, 21, true, BEOS_SKY, BEOS_BLUE);
		g.line(BEOS_WHITE, 3, 4, 3, 18);
		g.bar(BEOS_WHITE, 11, 6, 12, 19);
		g.bar(BEOS_WHITE, 18, 6, 19, 19);
		g.bar(BEOS_WHITE, 8, 9, 22, 10);
		g.bar(BEOS_WHITE, 8, 15, 22, 16);
	},
	im: function(g)
	{
		BEOS_ICONS.globe(g);
		beosIconBubble(g, 13, 14, 17, 10, false, BEOS_WHITE, BEOS_GRAY);
		beosIconLines(g, BEOS_BLUE, 16, 26, [18]);
		if (g.big)
			beosIconLines(g, BEOS_BLUE, 16, 23, [21]);
	},
	finger: function(g)
	{
		g.shadow(6, 25, 30, 28);
		g.poly(BEOS_BLUE, [1,9, 7,9, 7,25, 1,25]);
		g.poly(BEOS_YELLOW, [7,11, 12,7, 28,7, 30,9, 28,12, 18,12, 20,14, 20,17, 18,18, 19,21, 17,22, 16,25, 9,25, 7,23]);
		g.line(BEOS_AMBER, 13, 14, 19, 14);
		g.line(BEOS_AMBER, 13, 18, 18, 18);
		g.line(BEOS_AMBER, 12, 22, 16, 22);
		g.line(BEOS_WHITE, 13, 8, 27, 8);
	},
	badge: function(g)
	{
		g.shadow(6, 27, 31, 30);
		g.box(BEOS_WHITE, 2, 9, 28, 27);
		g.bar(BEOS_SKY, 3, 10, 27, 13);
		g.box(BEOS_GRAY, 12, 4, 18, 11);
		g.oval(BEOS_AMBER, g.big, 9, 18, 3, 3);
		g.bar(BEOS_BLUE, 6, 22, 12, 25);
		beosIconLines(g, BEOS_DKGRAY, 16, 25, [17, 20, 23]);
	},
	guru: function(g)
	{
		g.shadow(9, 28, 28, 30);
		g.poly(BEOS_BROWN, [9,23, 22,23, 26,29, 5,29]);
		g.line(BEOS_AMBER, 9, 25, 22, 25);
		g.oval(BEOS_SLATE, true, 15, 13, 12, 12);
		g.oval(BEOS_SKY, false, 14, 12, 9, 9);
		g.oval(BEOS_LTCYAN, false, 12, 10, 5, 5);
		g.shade(BEOS_WHITE, [9,9, 11,6, 13,6, 10,10]);
		g.line(BEOS_WHITE, 18, 14, 18, 18);
		g.line(BEOS_WHITE, 16, 16, 20, 16);
	},
	bell: function(g)
	{
		g.shadow(8, 27, 30, 30);
		g.oval(BEOS_BROWN, true, 15, 26, 4, 3);
		g.poly(BEOS_AMBER, [13,3, 18,3, 22,7, 24,18, 28,24, 3,24, 7,18, 9,7]);
		g.shade(BEOS_YELLOW, [12,6, 14,5, 13,17, 11,22, 7,22, 9,18]);
		g.shade(BEOS_BROWN, [19,7, 20,8, 22,19, 25,23, 21,23]);
		g.oval(BEOS_AMBER, true, 15, 3, 2, 2);
	},
	rocket: function(g)
	{
		g.poly(BEOS_AMBER, [10,19, 4,22, 2,30, 9,28, 13,22]);
		g.shade(BEOS_YELLOW, [9,21, 6,23, 5,27, 9,25, 11,22]);
		g.poly(BEOS_RED, [13,10, 6,12, 2,19, 9,18]);
		g.poly(BEOS_RED, [22,19, 20,26, 13,30, 14,23]);
		g.poly(BEOS_WHITE, [29,2, 21,4, 13,11, 8,18, 14,24, 21,19, 27,11]);
		g.shade(BEOS_GRAY, [28,5, 26,11, 20,18, 14,22, 12,20, 19,15]);
		g.oval(BEOS_SKY, true, 20, 11, 3, 3);
	},
	question: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_GREEN, true, 15, 15, 13, 13);
		g.oval(BEOS_LTGREEN, false, 14, 14, 10, 10);
		g.poly(BEOS_WHITE, [9,10, 12,6, 18,6, 21,9, 21,13, 17,16, 17,19, 13,19, 13,14, 17,12, 17,10, 13,10, 12,12]);
		g.box(BEOS_WHITE, 13, 21, 17, 25);
	},
	joystick: function(g)
	{
		g.shadow(8, 27, 31, 30);
		g.poly(BEOS_DKGRAY, [3,20, 8,16, 24,16, 28,20, 28,28, 3,28]);
		g.shade(BEOS_GRAY, [5,20, 9,17, 23,17, 26,20]);
		g.poly(BEOS_BLACK, [14,9, 17,9, 17,19, 14,19]);
		g.ball(BEOS_RED, BEOS_LTRED, BEOS_WHITE, 15, 7, 6);
		g.oval(BEOS_YELLOW, true, 23, 19, 2, 1);
		g.line(BEOS_LTRED, 5, 24, 26, 24);
	},
	power: function(g)
	{
		g.shadow(10, 27, 30, 30);
		g.oval(BEOS_RED, true, 15, 15, 13, 13);
		g.oval(BEOS_LTRED, false, 14, 14, 10, 10);
		g.oval(BEOS_WHITE, false, 15, 16, 7, 7);
		g.oval(BEOS_LTRED, false, 15, 16, 4, 4);
		g.bar(BEOS_LTRED, 12, 6, 18, 14);
		g.bar(BEOS_WHITE, 14, 6, 16, 15);
	},
	exit: function(g)
	{
		g.shadow(6, 27, 26, 30);
		g.box(BEOS_DKGRAY, 2, 2, 17, 28);
		g.poly(BEOS_AMBER, [2,2, 11,6, 11,31, 2,28]);
		g.line(BEOS_YELLOW, 3, 4, 3, 27);
		g.poly(BEOS_LTGREEN, [13,12, 21,12, 21,7, 31,16, 21,25, 21,20, 13,20]);
		g.line(BEOS_WHITE, 14, 13, 22, 13);
	},
	home: function(g)
	{
		g.shadow(8, 27, 30, 30);
		g.box(BEOS_WHITE, 6, 14, 25, 28);
		g.bar(BEOS_GRAY, 21, 15, 24, 27);
		g.box(BEOS_BROWN, 13, 18, 18, 28);
		g.box(BEOS_RED, 21, 4, 24, 11);
		g.poly(BEOS_LTRED, [15,2, 30,16, 26,18, 15,8, 5,18, 1,16]);
		g.line(BEOS_WHITE, 15, 4, 4, 15);
	},
	check: function(g)
	{
		g.poly(BEOS_LTGREEN, [3,16, 8,11, 13,17, 25,4, 30,9, 13,28]);
		g.line(BEOS_WHITE, 5, 16, 8, 13);
		g.line(BEOS_WHITE, 14, 18, 25, 6);
		g.line(BEOS_GREEN, 13, 26, 28, 10);
	},
	warning: function(g)
	{
		g.shadow(6, 27, 31, 30);
		g.poly(BEOS_AMBER, [15,2, 17,2, 30,27, 29,29, 2,29, 1,27]);
		g.poly(BEOS_YELLOW, [16,6, 26,26, 5,26]);
		g.bar(BEOS_BLACK, 15, 12, 17, 20);
		g.bar(BEOS_BLACK, 15, 23, 17, 25);
	},
	page: beosIconPage
};

// Icons that are drawn at an angle, with the right side farther back. The rest
// either have their own perspective or are round. The value is false if the
// icon is only drawn at an angle at full size, because it has details that
// become hard to make out when it is small.
var BEOS_TILTED_ICONS = {
	mail: true, newMail: true, picture: true, indexed: true, note: true,
	chart: false, calendar: false, badge: false,
	terminal: false, computer: false, 
	pencil: false, list: false, search: false, view: false, newFile: false,
	clockPage: false, page: false, phone: false
};

// Draws an icon.
//
// Parameters:
//  pPen: A BeOSPen
//  pName: The name of an icon in BEOS_ICONS. A blank page is drawn for an unknown name.
//  pX, pY: The upper-left corner
//  pSize: The width & height in pixels. 32 is full size.
function beosIcon(pPen, pName, pX, pY, pSize)
{
	var drawFn = (BEOS_ICONS.hasOwnProperty(pName) ? BEOS_ICONS[pName] : BEOS_ICONS.page);
	var grid = new BeOSIconGrid(pPen, pX, pY, pSize);
	grid.tilted = (BEOS_TILTED_ICONS.hasOwnProperty(pName) && (grid.big || BEOS_TILTED_ICONS[pName]));
	drawFn(grid);
}

// ---- Desktop, Deskbar, and window -------------------------------------------

// Fills the screen with the desktop color
function beosDesktop(pPen, pX0, pY0, pX1, pY1)
{
	pPen.bar(BEOS_BLUE, pX0, pY0, pX1, pY1);
	pPen.blend(BEOS_SLATE, 2, pX0, pY0, pX1, pY1);
}

// The Deskbar: a raised bar with a leaf, the time left, and the clock.
//
// Parameters:
//  pPen: A BeOSPen
//  pX0, pY0, pX1, pY1: The outer bounds
//  pTimeLeft: The time left text (can be blank)
//  pClock: The clock text
function beosDeskbar(pPen, pX0, pY0, pX1, pY1, pTimeLeft, pClock)
{
	pPen.gradient([BEOS_WHITE, BEOS_GRAY], pX0, pY0, pX1, pY1);
	pPen.bevel(BEOS_WHITE, BEOS_DKGRAY, pX0, pY0, pX1, pY1);
	// Leaf
	var midY = pY0 + Math.floor((pY1 - pY0) / 2);
	pPen.polygon(BEOS_BLUE, null, [pX0+5,midY+5, pX0+9,midY-2, pX0+17,midY-6, pX0+29,midY-6, pX0+24,midY+1, pX0+15,midY+5]);
	pPen.polygon(BEOS_SKY, null, [pX0+9,midY+1, pX0+12,midY-2, pX0+18,midY-5, pX0+26,midY-5, pX0+18,midY-1]);
	pPen.line(BEOS_WHITE, pX0+8, midY+3, pX0+23, midY-4);
	pPen.line(BEOS_BLUE, pX0+3, midY+7, pX0+7, midY+3);
	// Status tray
	var trayX0 = pX0 + 36;
	pPen.bar(BEOS_GRAY, trayX0, pY0 + 2, pX1 - 3, pY1 - 2);
	pPen.bevel(BEOS_DKGRAY, BEOS_WHITE, trayX0, pY0 + 2, pX1 - 3, pY1 - 2);
	var textY = pY0 + Math.floor((pY1 - pY0 + 1 - 8) / 2) + 1;
	if (pTimeLeft.length > 0)
	{
		beosIcon(pPen, "hourglass", trayX0 + 4, pY0 + 4, 13);
		pPen.text(BEOS_BLACK, trayX0 + 21, textY, pTimeLeft);
	}
	pPen.text(BEOS_BLACK, pX1 - 8 - pClock.length * 8, textY, pClock);
}

// A window with a BeOS-style tab. The tab is only as wide as the title.
//
// Parameters:
//  pPen: A BeOSPen
//  pX0, pY0, pX1, pY1: The outer bounds, including the tab
//  pTabHeight: The height of the title tab
//  pTitle: The title text
function beosWindow(pPen, pX0, pY0, pX1, pY1, pTabHeight, pTitle)
{
	var tabX1 = pX0 + 60 + pTitle.length * 8;
	var bodyY0 = pY0 + pTabHeight;

	// Shadow on the desktop
	pPen.blend(BEOS_BLACK, 2, pX1 + 1, bodyY0 + 4, pX1 + 3, pY1 + 3);
	pPen.blend(BEOS_BLACK, 2, pX0 + 4, pY1 + 1, pX1, pY1 + 3);
	pPen.blend(BEOS_BLACK, 2, tabX1 + 1, pY0 + 4, tabX1 + 3, bodyY0 - 1);

	// Tab
	pPen.gradient([BEOS_YELLOW, BEOS_AMBER], pX0 + 1, pY0 + 1, tabX1 - 1, bodyY0);
	pPen.line(BEOS_DKGRAY, pX0, pY0, tabX1, pY0);
	pPen.line(BEOS_DKGRAY, pX0, pY0, pX0, bodyY0);
	pPen.line(BEOS_DKGRAY, tabX1, pY0, tabX1, bodyY0);
	pPen.line(BEOS_WHITE, pX0 + 1, pY0 + 1, tabX1 - 1, pY0 + 1);
	pPen.line(BEOS_WHITE, pX0 + 1, pY0 + 1, pX0 + 1, bodyY0);
	pPen.line(BEOS_BROWN, tabX1 - 1, pY0 + 2, tabX1 - 1, bodyY0);

	// Close box, and the zoom box with its two overlapping squares
	var boxY = pY0 + Math.floor((pTabHeight - 11) / 2) + 1;
	beosTabBox(pPen, pX0 + 6, boxY, 11);
	beosTabBox(pPen, tabX1 - 17, boxY - 1, 7);
	beosTabBox(pPen, tabX1 - 14, boxY + 2, 9);

	// Title
	var textY = pY0 + Math.floor((pTabHeight - 8) / 2) + 1;
	pPen.text(BEOS_BLACK, pX0 + 26, textY, pTitle);

	// Body, with a raised outer edge and a recessed inner edge
	pPen.bar(BEOS_GRAY, pX0, bodyY0, pX1, pY1);
	pPen.frame(BEOS_DKGRAY, pX0, bodyY0, pX1, pY1);
	pPen.bevel(BEOS_WHITE, BEOS_DKGRAY, pX0 + 1, bodyY0 + 1, pX1 - 1, pY1 - 1);
	pPen.bevel(BEOS_DKGRAY, BEOS_WHITE, pX0 + 4, bodyY0 + 4, pX1 - 4, pY1 - 4);
}

// One of the small square boxes on a window tab
function beosTabBox(pPen, pX, pY, pSize)
{
	var x1 = pX + pSize - 1;
	var y1 = pY + pSize - 1;
	pPen.gradient([BEOS_WHITE, BEOS_YELLOW, BEOS_AMBER], pX, pY, x1, y1);
	pPen.frame(BEOS_BROWN, pX, pY, x1, y1);
	pPen.bevel(BEOS_WHITE, BEOS_AMBER, pX + 1, pY + 1, x1 - 1, y1 - 1);
}

// ---- Controls ---------------------------------------------------------------

// The face of a button, without its icon and text.
//
// Parameters:
//  pPen: A BeOSPen
//  pX0, pY0, pX1, pY1: The outer bounds
function beosButtonFace(pPen, pX0, pY0, pX1, pY1)
{
	// The upper part is plain, so that the label is easy to read
	var shadeY = pY0 + Math.floor((pY1 - pY0) * 0.68);
	pPen.bar(BEOS_WHITE, pX0 + 1, pY0 + 1, pX1 - 1, pY1 - 1);
	pPen.gradient([BEOS_WHITE, BEOS_GRAY], pX0 + 1, shadeY, pX1 - 1, pY1 - 1);
	beosButtonEdge(pPen, pX0, pY0, pX1, pY1, false);
}

// The edge of a button. This can be drawn over an existing button to show or
// hide the keyboard focus without redrawing the rest of it.
function beosButtonEdge(pPen, pX0, pY0, pX1, pY1, pFocused)
{
	if (pFocused)
	{
		pPen.frame(BEOS_BLUE, pX0, pY0, pX1, pY1);
		pPen.frame(BEOS_BLUE, pX0 + 1, pY0 + 1, pX1 - 1, pY1 - 1);
	}
	else
	{
		pPen.frame(BEOS_DKGRAY, pX0, pY0, pX1, pY1);
		pPen.bevel(BEOS_WHITE, BEOS_DKGRAY, pX0 + 1, pY0 + 1, pX1 - 1, pY1 - 1);
	}
	// Rounded corners
	pPen.bar(BEOS_GRAY, pX0, pY0, pX0, pY0);
	pPen.bar(BEOS_GRAY, pX1, pY0, pX1, pY0);
	pPen.bar(BEOS_GRAY, pX0, pY1, pX0, pY1);
	pPen.bar(BEOS_GRAY, pX1, pY1, pX1, pY1);
}

// Width of a keycap for the given text
function beosKeycapWidth(pText)
{
	return pText.length * 8 + 5;
}

// A small keyboard key, for showing a button's hotkey. It is 13 pixels high.
function beosKeycap(pPen, pX, pY, pText)
{
	var x1 = pX + beosKeycapWidth(pText) - 1;
	pPen.bar(BEOS_WHITE, pX, pY, x1, pY + 12);
	pPen.frame(BEOS_DKGRAY, pX, pY, x1, pY + 12);
	pPen.line(BEOS_GRAY, pX + 1, pY + 11, x1 - 1, pY + 11);
	pPen.text(BEOS_BLUE, pX + 3, pY + 3, pText);
}

// A recessed field with a white background
function beosField(pPen, pX0, pY0, pX1, pY1)
{
	pPen.bar(BEOS_WHITE, pX0, pY0, pX1, pY1);
	pPen.bevel(BEOS_DKGRAY, BEOS_WHITE, pX0, pY0, pX1, pY1);
	pPen.line(BEOS_GRAY, pX0 + 1, pY0 + 1, pX1 - 1, pY0 + 1);
}

// Tab strip and the panel below it.
//
// Parameters:
//  pPen: A BeOSPen
//  pX0, pY0, pX1, pY1: The outer bounds of the strip & panel
//  pTabHeight: The height of the tab strip
//  pTabs: The tabs: An array of objects with 'label', 'icon', and 'width'
//  pActive: The index of the active tab
function beosTabPanel(pPen, pX0, pY0, pX1, pY1, pTabHeight, pTabs, pActive)
{
	var panelY0 = pY0 + pTabHeight;
	// Strip behind the tabs
	pPen.gradient([BEOS_GRAY, BEOS_DKGRAY], pX0, pY0, pX1, panelY0 - 1);
	// Panel
	pPen.bar(BEOS_GRAY, pX0, panelY0, pX1, pY1);
	pPen.bevel(BEOS_WHITE, BEOS_DKGRAY, pX0, panelY0, pX1, pY1);

	var x = pX0;
	for (var i = 0; i < pTabs.length; ++i)
	{
		var isActive = (i === pActive);
		var x0 = x + 1;
		var x1 = x + pTabs[i].width - 2;
		var y0 = (isActive ? pY0 + 1 : pY0 + 4);
		var y1 = panelY0 - 1;
		if (isActive)
			pPen.gradient([BEOS_WHITE, BEOS_GRAY], x0 + 1, y0 + 1, x1 - 1, y1 + 1);
		else
			pPen.bar(BEOS_GRAY, x0 + 1, y0 + 1, x1 - 1, y1);
		if (!isActive)
			pPen.blend(BEOS_DKGRAY, 1, x0 + 1, y1 - 5, x1 - 1, y1);
		pPen.line(isActive ? BEOS_WHITE : BEOS_GRAY, x0 + 2, y0, x1 - 2, y0);
		pPen.line(BEOS_WHITE, x0, y0 + 2, x0, y1);
		pPen.line(BEOS_WHITE, x0, y0 + 2, x0 + 2, y0);
		pPen.line(BEOS_BLACK, x1, y0 + 2, x1, y1);
		pPen.line(BEOS_BLACK, x1 - 1, y0 + 1, x1, y0 + 2);
		// Icon & label
		var textW = pTabs[i].label.length * 8;
		var contentX = x0 + Math.floor((x1 - x0 + 1 - (textW + 22)) / 2);
		beosIcon(pPen, pTabs[i].icon, contentX, y0 + 2, 17);
		pPen.text(BEOS_BLACK, contentX + 22, y0 + 7, pTabs[i].label);
		x += pTabs[i].width;
	}
}

// A banner with a large icon, a title, and a line of text
function beosBanner(pPen, pX0, pY0, pX1, pY1, pIcon, pTitle, pText)
{
	var shadeY = pY0 + Math.floor((pY1 - pY0) * 0.8);
	pPen.bar(BEOS_WHITE, pX0, pY0, pX1, pY1);
	pPen.gradient([BEOS_WHITE, BEOS_GRAY], pX0, shadeY, pX1, pY1);
	pPen.bevel(BEOS_DKGRAY, BEOS_WHITE, pX0, pY0, pX1, pY1);
	var iconY = pY0 + Math.floor((pY1 - pY0 + 1 - 32) / 2);
	beosIcon(pPen, pIcon, pX0 + 8, iconY, 32);
	pPen.bigText(BEOS_GRAY, pX0 + 51, pY0 + 6, pTitle);
	pPen.bigText(BEOS_BLUE, pX0 + 50, pY0 + 5, pTitle);
	pPen.text(BEOS_BLACK, pX0 + 50, pY0 + 24, pText);
}

// An etched box around a group of controls, with a label in its top edge
function beosGroupBox(pPen, pX0, pY0, pX1, pY1, pLabel)
{
	pPen.frame(BEOS_WHITE, pX0 + 1, pY0 + 1, pX1, pY1);
	pPen.frame(BEOS_DKGRAY, pX0, pY0, pX1 - 1, pY1 - 1);
	pPen.bar(BEOS_GRAY, pX0 + 8, pY0, pX0 + 15 + pLabel.length * 8, pY0 + 1);
	pPen.text(BEOS_BLACK, pX0 + 12, pY0 - 3, pLabel);
}

// ---- Screen & keyboard ----------------------------------------------------------

var DESK_TOP = 24;     // The windows other than the main one are below the Deskbar
var DESK_BOTTOM = 344;
var TAB_H = 20;        // The height of a window's title tab
var GAP = 3;           // The space between buttons

// Mouse regions send one character each, starting with this one. The characters below
// these are for the rows of a RIPLightbarMenu, and the ones above are for scroll bars.
var MOUSE_BASE = 0xA0;
var MOUSE_MAX = 0x55;
var MOUSE_SCROLL = 0xF5;

// In a dialog with a text field, those characters can be typed (0xA0 is an accented A in
// CP437, for example). Its mouse regions send these instead: Ctrl-D, Ctrl-W, Ctrl-A, and
// Ctrl-G, which Synchronet doesn't use for editing, moving the cursor, or as hot keys.
var TEXT_CLICK_CODES = "\x04\x17\x01\x07";

// The window that is completely drawn on the screen now, or null if whichever
// window is in use has to be drawn again
var painted = null;
// Whether the desktop is shown (rather than the text screen)
var desktopUp = false;
// Where the text cursor was left by the last RIP commands
var cursorRow = -1;
var cursorColumn = -1;

function sendRIP(pRIP)
{
	var sysStatus = bbs.sys_status;
	bbs.sys_status |= SS_MOFF; // Don't let another node's message interrupt this
	// The text cursor is left at the upper left, so that the text screen can't scroll
	console.write("\r!" + pRIP + RIPGotoXYNumeric(0, 0) + RIPNoMore() + "\r\n");
	bbs.sys_status = sysStatus;
	cursorRow = console.current_row;
	cursorColumn = console.current_column;
}

// Whether something else was displayed since the last RIP commands
function screenDisturbed()
{
	return (console.current_row !== cursorRow || console.current_column !== cursorColumn);
}

// Goes from the desktop to a clear text screen with the usual colors. The screen is
// cleared first, so that the desktop isn't seen in the wrong colors.
function leaveDesktop()
{
	if (!desktopUp)
		return;
	desktopUp = false;
	painted = null;
	sendRIP(RIPKillMouseFields() + RIPEraseGraphicsWindow() + beosPaletteRestoreRIP());
	console.clear(LIGHTGRAY, false);
	console.line_counter = 0;
}
// In case the shell ends early (this does nothing if the text screen is shown)
js.on_exit("leaveDesktop()");

function logError(pError)
{
	log(LOG_ERR, "beos_shell.js: " + pError + (pError.fileName ? " (" + pError.fileName + " line " + pError.lineNumber + ")" : ""));
}

// Runs a function that uses the text screen.
//
// Parameters:
//  pFn: The function
//  pMsg: Optional text to display first
//  pPause: Whether to always wait for a key at the end. Otherwise, Synchronet
//          decides, depending on how much there is on the screen to read.
function runText(pFn, pMsg, pPause)
{
	leaveDesktop();
	bbs.command_str = "";
	console.aborted = false;
	if (pMsg)
		console.putmsg(pMsg, P_WORDWRAP);
	try
	{
		pFn();
	}
	catch (e)
	{
		logError(e);
		alert(String(e));
	}
	console.aborted = false;
	if (!bbs.online)
		return;
	if (pPause && (console.line_counter > 0 || console.current_column > 0))
	{
		console.newline();
		console.pause();
		console.line_counter = 0;
	}
	console.clear(LIGHTGRAY); // This waits for a key if there is unread text
	console.aborted = false;
}

// Runs a script from the mods or exec directory
function runScript(pName, pArgs)
{
	var script = system.mods_dir + pName;
	if (!file_exists(script))
		script = system.exec_dir + pName;
	js.exec.apply(js, [script, {}].concat(pArgs || []));
}

// Updates the node's status, and displays any messages from other nodes
function syncNode(pAction)
{
	bbs.node_action = pAction;
	if (system.node_list[bbs.node_num - 1].misc & (NODE_MSGW | NODE_NMSG))
		runText(function() { bbs.nodesync(); }, null, true);
	else
		bbs.nodesync();
}

// Gets a key. A two-character command, such as "/N", is returned as one string
// unless pNoSlash is true. Returns KEY_ESC for Ctrl-C. pGetKey is an optional function
// to get the (first) key with.
function readKey(pNoSlash, pGetKey)
{
	var key = (pGetKey ? pGetKey() : console.getkey(K_NOECHO | K_NOCRLF | K_NOSPIN));
	if (key === "/" && !pNoSlash)
	{
		key = console.getkey(K_NOECHO | K_NOCRLF | K_NOSPIN);
		if (typeof key === "string" && key > " " && key < "\x7f")
			key = "/" + key;
	}
	if (screenDisturbed())
		painted = null;
	if (console.aborted)
	{
		console.aborted = false;
		return KEY_ESC;
	}
	return (typeof key === "string" ? key : "");
}

// Removes attribute codes & control characters, and optionally limits the length
function plainText(pText, pMaxLen)
{
	var text = strip_ctrl(String(pText === undefined || pText === null ? "" : pText)).replace(/[\x00-\x1f\x7f]/g, " ");
	if (pMaxLen !== undefined && text.length > pMaxLen)
		text = text.substr(0, Math.max(0, pMaxLen));
	return text;
}

// Removes white space from the ends of some text. This is instead of trim() and \s, which
// also match 0xA0: That's an accented letter (a with an acute) in CP437.
function trimText(pText)
{
	return trimTextEnd(pText).replace(/^[ \t\r\n\f\v]+/, "");
}
function trimTextEnd(pText)
{
	return String(pText).replace(/[ \t\r\n\f\v]+$/, "");
}

function padText(pText, pWidth, pRight)
{
	return format(pRight ? "%*s" : "%-*s", pWidth, plainText(pText, pWidth));
}

function numText(pNum)
{
	return String(Math.floor(pNum || 0)).replace(/\B(?=(\d{3})+$)/g, ",");
}

function sizeText(pBytes)
{
	var units = ["B", "K", "M", "G", "T"];
	var size = pBytes || 0;
	var unit = 0;
	while (size >= 1024 && unit < units.length - 1)
	{
		size /= 1024;
		++unit;
	}
	return (unit === 0 || size >= 100 ? String(Math.round(size)) : size.toFixed(1)) + units[unit];
}

function dateText(pTime)
{
	return pTime > 0 ? system.datestr(pTime) : gettext("Never");
}

function minutesText(pMinutes)
{
	return Math.floor(pMinutes / 60) + ":" + format("%02d", Math.floor(pMinutes % 60));
}

function yesNo(pValue)
{
	return pValue ? gettext("Yes") : gettext("No");
}

function clockText()
{
	var now = new Date();
	var hour = now.getHours();
	return (hour % 12 === 0 ? 12 : hour % 12) + ":" + format("%02d", now.getMinutes()) + (hour < 12 ? " AM" : " PM");
}

function drawDeskbar(pPen)
{
	var text;
	if (user.security.exemptions & UEXEMPT_TIME_ONLINE)
		text = Math.floor((time() - bbs.logon_time) / 60) + " min used";
	else
		text = Math.floor(bbs.time_left / 60) + " min left";
	beosDeskbar(pPen, 410, 0, 639, 20, text, clockText());
}

// Options from modopts.ini
function moduleOptions(pName)
{
	return load({}, "modopts.js", pName) || {};
}

// Whether SCFG has the stock module for a section, and the user has access to it.
// If not, then bbs.email_sec(), etc. should be used rather than a window here.
//
// Parameters:
//  pKey: The name of the setting in the [module] section of main.ini
//  pStock: The name of the stock module
//  pBuiltIn: Whether Synchronet has built-in code that it uses when there is no module
//            that the user has access to
var gModuleCfg = null;
function usesStockModule(pKey, pStock, pBuiltIn)
{
	if (gModuleCfg == null)
	{
		gModuleCfg = {};
		var fname = (typeof file_cfgname === "function" ? file_cfgname(system.ctrl_dir, "main.ini") : system.ctrl_dir + "main.ini");
		var file = new File(fname);
		if (file.open("r"))
		{
			gModuleCfg = file.iniGetObject("module", /* lowercase: */false, /* blanks: */true) || {};
			file.close();
		}
	}
	// There can be more than one, each with its own access requirements
	var isSet = false;
	for (var i = 0; ; ++i)
	{
		var name = pKey + (i > 0 ? "." + i : "");
		if (gModuleCfg[name] === undefined)
			return !isSet || Boolean(pBuiltIn);
		if (gModuleCfg[name] === "")
			continue;
		isSet = true;
		var ars = gModuleCfg[name + ".ars"];
		if (ars !== undefined && !bbs.compare_ars(String(ars)))
			continue;
		// A module in another directory isn't the stock one, even if it has the same name
		var module = String(gModuleCfg[name]).split(" ")[0].toLowerCase().replace(/^[?*]/, "").replace(/\.js$/, "");
		return (module === pStock);
	}
}

// ---- Commands -------------------------------------------------------------------

// Makes a command, for a button.
//
// Parameters:
//  pLabel: The label. This can be a function that returns it.
//  pKey: The key(s) for the command, as shown on the button
//  pIcon: The name of an icon in BEOS_ICONS
//  pFn: The function to run. It is called with the window as its argument.
//  pOptions: Optional: An object with any of the following:
//    text: false if the function doesn't use the text screen (default: true)
//    msg: Text to display before running the function
//    pause: true to always wait for a key after running the function
//    ars: Access requirements. The command is left out if the user doesn't meet them.
//    on: false to leave the command out
//    checked: For a check box: A function that returns whether it is checked
//    value: A function that returns the current value of a setting, to be shown
//    hint: A description, which menuWindow() shows while the button is focused
//    result: Closes the window, which returns this value. There is no pFn.
function cmd(pLabel, pKey, pIcon, pFn, pOptions)
{
	var command = { label: pLabel, key: pKey, icon: pIcon, fn: pFn, text: true };
	for (var name in pOptions)
		command[name] = pOptions[name];
	return command;
}

// Makes a command that opens a window, or that doesn't display anything
function winCmd(pLabel, pKey, pIcon, pFn, pOptions)
{
	var command = cmd(pLabel, pKey, pIcon, pFn, pOptions);
	command.text = false;
	return command;
}

function checkCmd(pLabel, pKey, pChecked, pToggle, pOptions)
{
	var command = winCmd(pLabel, pKey, null, pToggle, pOptions);
	command.checked = pChecked;
	return command;
}

// A check box for a bit in one of the user's settings.
//
// Parameters:
//  pLabel, pKey: See cmd()
//  pProp: The name of the property of the user object (e.g. "settings")
//  pFlag: The bit
//  pInverted: Whether the box is checked when the bit is not set
//  pOptions: See cmd()
function flagCmd(pLabel, pKey, pProp, pFlag, pInverted, pOptions)
{
	return checkCmd(pLabel, pKey,
		function() { return Boolean(user[pProp] & pFlag) !== Boolean(pInverted); },
		function() { user[pProp] ^= pFlag; }, pOptions);
}

function closeCmd(pLabel)
{
	return cmd(pLabel || gettext("Close"), "Q", "exit", null, { result: null });
}

// Returns the commands that the user has access to
function available(pCommands)
{
	return pCommands.filter(function(c) {
		return c && c.on !== false && (c.ars === undefined || bbs.compare_ars(c.ars));
	});
}

function labelOf(pCommand)
{
	return plainText(typeof pCommand.label === "function" ? pCommand.label() : pCommand.label);
}

// ---- Windows --------------------------------------------------------------------

// A window with buttons. Its 'onPaint' function draws anything else in it, and its
// 'onKey' function can handle keys before the buttons do (by returning true).
function Win(pTitle, pX0, pY0, pX1, pY1)
{
	this.title = plainText(pTitle, 50);
	this.x0 = pX0;
	this.y0 = pY0;
	this.x1 = pX1;
	this.y1 = pY1;
	this.buttons = [];
	this.focus = 0;           // The index of the focused button, or -1 for none
	this.regions = [];        // The mouse regions: Objects with 'code', 'rip', and 'fn'
	this.clickCodes = null;   // Optional string of the characters that the regions send,
	                          // if they shouldn't be the ones that start at MOUSE_BASE
	this.done = false;
	this.result = null;
	this.action = null;       // The node action, or null to leave it as it is
	this.isDialog = false;    // Whether it is drawn over the current window
	this.canClose = true;
	this.onPaint = null;
	this.onFocus = null;      // An optional function to draw what depends on the focus
	this.onKey = null;
	this.getKey = null;       // An optional function to get a key with
	this.moreRegions = null;  // An optional function that returns RIP commands for other
	                          // mouse regions, which onKey or getKey takes care of
}

Win.prototype.addButton = function(pCommand, pX, pY, pWidth, pHeight)
{
	this.buttons.push({ x: pX, y: pY, w: pWidth, h: pHeight, cmd: pCommand });
};

// Adds a row of buttons along the bottom of the window, which ends at the right side.
// If they don't all fit, the widest ones are made narrower, which shortens their labels.
Win.prototype.addButtonRow = function(pCommands)
{
	var CHAR_W = 8;
	var widths = pCommands.map(commandWidth);
	var excess = rowWidth(pCommands) - (this.x1 - this.x0 - 16);
	while (excess > 0)
	{
		var widest = widths.indexOf(Math.max.apply(null, widths));
		if (widths[widest] <= 8 * CHAR_W) // There is hardly any label left
			break;
		widths[widest] -= CHAR_W;
		excess -= CHAR_W;
	}
	var x = this.x1 - 8;
	for (var i = 0; i < widths.length; ++i)
		x -= widths[i] + GAP;
	for (var i = 0; i < pCommands.length; ++i)
	{
		x += GAP;
		this.addButton(pCommands[i], x, this.y1 - 34, widths[i], 26);
		x += widths[i];
	}
};

// The width that a command's button needs in a row of buttons
function commandWidth(pCommand)
{
	return 33 + labelOf(pCommand).length * 8 + (pCommand.key ? beosKeycapWidth(pCommand.key) + 4 : 0);
}
function rowWidth(pCommands)
{
	var width = -GAP;
	for (var i = 0; i < pCommands.length; ++i)
		width += commandWidth(pCommands[i]) + GAP;
	return width;
}

// Adds an area that calls a function when it is clicked
Win.prototype.addRegion = function(pX0, pY0, pX1, pY1, pFn)
{
	var index = this.regions.length;
	if (index >= (this.clickCodes ? this.clickCodes.length : MOUSE_MAX))
		return;
	var code = (this.clickCodes ? this.clickCodes.charAt(index) : String.fromCharCode(MOUSE_BASE + index));
	// In RIPscrip, a control character is sent as a caret and a letter
	var text = (code < " " ? "^" + String.fromCharCode(code.charCodeAt(0) + 0x40) : code);
	this.regions.push({ code: code, rip: RIPMouseNumeric(0, pX0, pY0, pX1, pY1, true, false, 0, text), fn: pFn });
};

// Returns RIP commands that replace all mouse regions with the window's
Win.prototype.mouseRIP = function()
{
	return RIPKillMouseFields() + (this.moreRegions ? this.moreRegions() : "") +
	       this.regions.map(function(pRegion) { return pRegion.rip; }).join("");
};

// Starts drawing the window: Sets up the terminal, and draws the desktop
Win.prototype.beginPaint = function()
{
	var pen = new BeOSPen();
	this.regions = [];
	if (!desktopUp)
	{
		// SyncTERM can hold back a text screen clear and then draw it over graphics
		// that arrive right after it. Reading a pixel makes it finish that first.
		pen.raw(RIPGetImageNumeric(0, 0, 0, 0, 0) + RIPWriteMode(0) + beosPaletteLoadRIP());
	}
	if (!this.isDialog || !desktopUp)
	{
		beosDesktop(pen, 0, 0, 639, 349);
		drawDeskbar(pen);
	}
	return pen;
};

Win.prototype.endPaint = function(pPen)
{
	var win = this;
	this.buttons.forEach(function(pButton, pIndex) {
		win.addRegion(pButton.x, pButton.y, pButton.x + pButton.w - 1, pButton.y + pButton.h - 1, function() {
			win.setFocus(pIndex);
			win.activate(pButton);
		});
	});
	pPen.raw(this.mouseRIP());
	sendRIP(pPen.rip);
	desktopUp = true;
	painted = this;
};

Win.prototype.paint = function()
{
	var win = this;
	var pen = this.beginPaint();
	beosWindow(pen, this.x0, this.y0, this.x1, this.y1, TAB_H, this.title);
	if (this.canClose)
		this.addRegion(this.x0 + 3, this.y0 + 2, this.x0 + 20, this.y0 + TAB_H - 1, function() { win.close(null); });
	drawButtons(pen, this.buttons, this.focus);
	if (this.onPaint)
		this.onPaint(pen);
	this.endPaint(pen);
};

Win.prototype.close = function(pResult)
{
	this.result = pResult;
	this.done = true;
};

Win.prototype.setFocus = function(pIndex)
{
	if (pIndex === this.focus)
		return;
	var oldFocus = this.focus;
	this.focus = pIndex;
	if (painted !== this)
		return;
	var pen = new BeOSPen();
	if (this.buttons[oldFocus])
		drawButtonFocus(pen, this.buttons[oldFocus], false);
	if (this.buttons[pIndex])
		drawButtonFocus(pen, this.buttons[pIndex], true);
	if (this.onFocus)
		this.onFocus(pen);
	sendRIP(pen.rip);
};

// Moves the focus to the nearest button in a direction
Win.prototype.moveFocus = function(pDirX, pDirY)
{
	var from = this.buttons[this.focus];
	if (!from)
	{
		this.setFocus(pDirX + pDirY > 0 ? 0 : this.buttons.length - 1);
		return;
	}
	var best = -1;
	var bestDist = Infinity;
	for (var i = 0; i < this.buttons.length; ++i)
	{
		var to = this.buttons[i];
		var distX = (to.x + to.w / 2) - (from.x + from.w / 2);
		var distY = (to.y + to.h / 2) - (from.y + from.h / 2);
		// How far it is in the direction, and how far off to the side
		var ahead = distX * pDirX + distY * pDirY;
		var aside = Math.abs(pDirX !== 0 ? distY : distX);
		if (ahead <= (pDirX !== 0 ? from.w / 3 : from.h / 3))
			continue;
		var dist = ahead + aside * 3;
		if (dist < bestDist)
		{
			bestDist = dist;
			best = i;
		}
	}
	if (best >= 0)
		this.setFocus(best);
};

Win.prototype.activate = function(pButton)
{
	var command = pButton.cmd;
	if (command.result !== undefined)
	{
		this.close(command.result);
		return;
	}
	var win = this;
	if (command.text)
		runText(function() { command.fn(win); }, command.msg, command.pause);
	else
	{
		try
		{
			command.fn(win);
		}
		catch (e)
		{
			logError(e);
			showMessage(String(e), "warning");
		}
	}
	// A check box or setting is drawn again to show its new value
	if ((command.checked || command.value) && painted === this)
	{
		var pen = new BeOSPen();
		drawButtons(pen, [pButton], this.buttons[this.focus] === pButton ? 0 : -1);
		sendRIP(pen.rip);
	}
};

// Returns the index of the button for a key, or -1 if there isn't one
Win.prototype.findKey = function(pKey)
{
	for (var i = 0; i < this.buttons.length; ++i)
	{
		if (this.buttons[i].cmd.key && this.buttons[i].cmd.key.toUpperCase() === pKey.toUpperCase())
			return i;
	}
	return -1;
};

Win.prototype.handleKey = function(pKey)
{
	if (pKey.length === 0)
		return;
	for (var i = 0; i < this.regions.length; ++i)
	{
		if (this.regions[i].code === pKey)
		{
			this.regions[i].fn();
			return;
		}
	}
	if (this.onKey && this.onKey(pKey))
		return;
	switch (pKey)
	{
		case KEY_LEFT:
			this.moveFocus(-1, 0);
			return;
		case KEY_RIGHT:
			this.moveFocus(1, 0);
			return;
		case KEY_UP:
			this.moveFocus(0, -1);
			return;
		case KEY_DOWN:
			this.moveFocus(0, 1);
			return;
		case "\t":
			this.setFocus((this.focus + 1) % this.buttons.length);
			return;
		case "\r":
			if (this.buttons[this.focus])
				this.activate(this.buttons[this.focus]);
			return;
		case KEY_ESC:
			if (this.canClose)
				this.close(null);
			else
				painted = null;
			return;
	}
	var index = this.findKey(pKey);
	if (index < 0)
	{
		painted = null; // Any unused key draws the screen again
		return;
	}
	this.setFocus(index);
	this.activate(this.buttons[index]);
};

// Shows the window until it is closed, and returns its result
Win.prototype.run = function()
{
	this.done = false;
	this.result = null;
	while (bbs.online && !js.terminated && !this.done)
	{
		if (this.action !== null)
			syncNode(this.action);
		if (painted !== this)
			this.paint();
		this.handleKey(readKey(this.noSlash, this.getKey));
	}
	painted = null;
	return this.result;
};

// ---- Buttons ----

// Draws a set of buttons. (Copying the faces with RIP image commands would be less to
// send, but SyncTERM doesn't scale those when its screen has more than 350 rows.)
function drawButtons(pPen, pButtons, pFocus)
{
	pButtons.forEach(function(b, i) {
		beosButtonFace(pPen, b.x, b.y, b.x + b.w - 1, b.y + b.h - 1);
		drawButtonContent(pPen, b);
		if (i === pFocus)
			drawButtonFocus(pPen, b, true);
	});
}

function drawButtonFocus(pPen, pButton, pFocused)
{
	beosButtonEdge(pPen, pButton.x, pButton.y, pButton.x + pButton.w - 1, pButton.y + pButton.h - 1, pFocused);
}

// Draws a button's icon or check box, label, value, and keycap
function drawButtonContent(pPen, pButton)
{
	var command = pButton.cmd;
	var iconSize = (pButton.h >= 36 ? 32 : pButton.h >= 25 ? 20 : 17);
	var margin = (iconSize === 32 ? 7 : 3);
	var iconX = pButton.x + margin;
	var iconY = pButton.y + Math.floor((pButton.h - iconSize) / 2);
	var textY = pButton.y + Math.floor((pButton.h - 8) / 2) + 1;
	if (command.checked)
		drawCheckBox(pPen, iconX + Math.floor((iconSize - 13) / 2), pButton.y + Math.floor((pButton.h - 13) / 2), command.checked());
	else if (command.icon)
		beosIcon(pPen, command.icon, iconX, iconY, iconSize);

	var right = pButton.x + pButton.w - margin - 1;
	if (command.key)
	{
		right -= beosKeycapWidth(command.key);
		beosKeycap(pPen, right, pButton.y + Math.floor((pButton.h - 13) / 2), command.key);
	}
	var textX = iconX + iconSize + (iconSize === 32 ? 8 : 4);
	var label = labelOf(command).substr(0, Math.max(0, Math.floor((right - 1 - textX) / 8)));
	pPen.text(BEOS_BLACK, textX, textY, label);
	if (command.value)
	{
		var room = Math.floor((right - 12 - textX) / 8) - label.length;
		var value = plainText(command.value());
		if (value.length > room)
			value = value.substr(0, Math.max(0, room - 1)) + "~";
		pPen.text(BEOS_BLUE, right - 5 - value.length * 8, textY, value);
	}
}

function drawCheckBox(pPen, pX, pY, pChecked)
{
	pPen.bar(BEOS_WHITE, pX, pY, pX + 12, pY + 12);
	pPen.frame(BEOS_DKGRAY, pX, pY, pX + 12, pY + 12);
	pPen.line(BEOS_GRAY, pX + 1, pY + 1, pX + 11, pY + 1);
	if (!pChecked)
		return;
	for (var i = 0; i < 2; ++i)
	{
		pPen.line(BEOS_BLUE, pX + 2 + i, pY + 3, pX + 9 + i, pY + 10);
		pPen.line(BEOS_BLUE, pX + 2 + i, pY + 10, pX + 9 + i, pY + 3);
	}
}

// ---- Dialogs ----

// A message box in the style of a BeOS alert, with an icon on a dark stripe.
//
// Parameters:
//  pText: The text
//  pIcon: The name of the icon
//  pCommands: The buttons (from cmd() with a result), with the default one last. If
//             this is left out, there is an OK button.
//  pInput: Optional, for a text field: An object with 'text' (which is updated),
//          'maxLen', and 'keep' (true if typing should add to the initial text
//          rather than replacing it)
//
// Return value: The result of the chosen button, or null if the user canceled it
function dialog(pText, pIcon, pCommands, pInput)
{
	var lines = trimTextEnd(word_wrap(String(pText).replace(/\x01./g, "").replace(/\r/g, ""), 46, 200, false)).split("\n");
	if (lines.length > 14)
		lines.length = 14;
	var commands = pCommands || [cmd(gettext("OK"), "O", "check", null, { result: true })];
	var width = Math.max(300, Math.min(460, rowWidth(commands) + 70));
	for (var i = 0; i < lines.length; ++i)
		width = Math.max(width, lines[i].length * 8 + 84);
	if (pInput)
		width = 460;
	var textH = lines.length * 11;
	var height = Math.max(48, 14 + textH + (pInput ? 24 : 0)) + 42;
	var x0 = Math.floor((640 - width) / 2);
	var y0 = Math.floor((350 - height) / 2);
	var win = new Win("", x0, y0, x0 + width - 1, y0 + height - 1);
	win.isDialog = true;
	win.addButtonRow(commands);
	win.focus = commands.length - 1;
	win.paint = function()
	{
		var pen = this.beginPaint();
		pen.blend(BEOS_BLACK, 2, this.x1 + 1, this.y0 + 4, this.x1 + 4, this.y1 + 4);
		pen.blend(BEOS_BLACK, 2, this.x0 + 4, this.y1 + 1, this.x1, this.y1 + 4);
		pen.bar(BEOS_GRAY, this.x0, this.y0, this.x1, this.y1);
		pen.frame(BEOS_DKGRAY, this.x0, this.y0, this.x1, this.y1);
		pen.bevel(BEOS_WHITE, BEOS_DKGRAY, this.x0 + 1, this.y0 + 1, this.x1 - 1, this.y1 - 1);
		pen.bar(BEOS_DKGRAY, this.x0 + 2, this.y0 + 2, this.x0 + 31, this.y1 - 2);
		beosIcon(pen, pIcon, this.x0 + 16, this.y0 + 9, 32);
		for (var i = 0; i < lines.length; ++i)
			pen.text(BEOS_BLACK, this.x0 + 62, this.y0 + 14 + i * 11, plainText(lines[i]));
		if (pInput)
			drawInput(pen);
		drawButtons(pen, this.buttons, this.focus);
		this.endPaint(pen);
	};

	var replace = Boolean(pInput && !pInput.keep && pInput.text);
	function drawInput(pPen)
	{
		var fieldX0 = win.x0 + 60;
		var fieldY0 = win.y0 + 14 + textH;
		var fieldX1 = win.x1 - 12;
		var numChars = Math.floor((fieldX1 - fieldX0 - 10) / 8) - 1;
		var shown = pInput.text.substr(Math.max(0, pInput.text.length - numChars));
		beosField(pPen, fieldX0, fieldY0, fieldX1, fieldY0 + 17);
		var endX = fieldX0 + 5 + shown.length * 8;
		if (replace)
			pPen.bar(BEOS_SKY, fieldX0 + 4, fieldY0 + 3, endX, fieldY0 + 14);
		pPen.text(BEOS_BLACK, fieldX0 + 5, fieldY0 + 6, plainText(shown));
		pPen.bar(BEOS_BLACK, endX + 1, fieldY0 + 3, endX + 2, fieldY0 + 14);
	}
	if (pInput)
	{
		win.noSlash = true;
		win.clickCodes = TEXT_CLICK_CODES;
		win.onKey = function(pKey)
		{
			if (pKey === "\r")
			{
				this.close(this.buttons[this.focus].cmd.result);
				return true;
			}
			if (pKey === "\b" || pKey === KEY_DEL)
				pInput.text = pInput.text.substr(0, pInput.text.length - 1);
			else if (pKey === "\x18" || pKey === "\x19") // Ctrl-X & Ctrl-Y clear it
				pInput.text = "";
			else if (pKey >= " " && pKey !== "\xff")
			{
				if (replace)
					pInput.text = "";
				if (pInput.text.length < pInput.maxLen)
					pInput.text += pKey;
			}
			else
				return false;
			replace = false;
			if (painted === this)
			{
				var pen = new BeOSPen();
				drawInput(pen);
				sendRIP(pen.rip);
			}
			return true;
		};
	}
	return win.run();
}

function showMessage(pText, pIcon)
{
	dialog(pText, pIcon || "info");
}

// Shows a string from text.dat
function showTextString(pId, pIcon)
{
	showMessage(trimText(plainText(bbs.text(pId))), pIcon || "warning");
}

// Asks a yes/no question. Returns true for yes.
function askYesNo(pText, pIcon, pDefaultNo)
{
	var yes = cmd(gettext("Yes"), "Y", "check", null, { result: true });
	var no = cmd(gettext("No"), "N", "exit", null, { result: false });
	return dialog(pText, pIcon || "question", pDefaultNo ? [yes, no] : [no, yes]) === true;
}

// Asks for some text. Returns null if the user canceled it or didn't enter anything.
function askText(pText, pIcon, pInitial, pMaxLen, pKeep)
{
	var input = { text: pInitial || "", maxLen: pMaxLen || 60, keep: pKeep };
	var commands = [
		cmd(gettext("Cancel"), null, "exit", null, { result: null }),
		cmd(gettext("OK"), null, "check", null, { result: true })
	];
	if (dialog(pText, pIcon, commands, input) !== true)
		return null;
	return trimText(input.text) || null;
}

// ---- Menu window ----

// A window with buttons in one or more columns of group boxes.
//
// Parameters:
//  pMenu: An object with the following:
//    title, icon: The title and icon
//    banner: Optional function that returns a line of text for the banner
//    columns: An array of columns. Each is an array of groups, which have a 'label'
//             and an array of 'commands' or 'info'. For info, each element is
//             [icon, label, function that returns a number].
//    width: Optional width of the window
//    action: The node action
//    focusKey: Optional key of the command that is focused at first
// If the commands have a 'hint', then the focused one's is shown at the bottom.
function menuWindow(pMenu)
{
	var columns = pMenu.columns.map(function(pGroups) {
		return pGroups.map(function(pGroup) {
			return { label: pGroup.label, info: pGroup.info, commands: available(pGroup.commands || []) };
		}).filter(function(pGroup) { return pGroup.info || pGroup.commands.length > 0; });
	}).filter(function(pGroups) { return pGroups.length > 0; });

	// Use the largest buttons that fit
	var INFO_H = 23;
	var banner = pMenu.banner;
	var bannerH = (banner ? 46 : 0);
	var sizes = [36, 26, 22];
	var buttonH, height;
	function groupHeight(pGroup)
	{
		return 15 + (pGroup.info ? pGroup.info.length * INFO_H : pGroup.commands.length * (buttonH + GAP));
	}
	for (var i = 0; i < sizes.length; ++i)
	{
		buttonH = sizes[i];
		var tallest = 0;
		columns.forEach(function(pGroups) {
			var columnH = -9;
			pGroups.forEach(function(pGroup) { columnH += groupHeight(pGroup) + 9; });
			tallest = Math.max(tallest, columnH);
		});
		height = TAB_H + 8 + bannerH + 5 + tallest + 5 + 26 + 9;
		if (height <= DESK_BOTTOM - DESK_TOP)
			break;
	}
	if (height > DESK_BOTTOM - DESK_TOP && banner)
	{
		banner = null;
		height -= bannerH;
		bannerH = 0;
	}

	var width = pMenu.width || 520;
	var x0 = Math.floor((640 - width) / 2);
	var y0 = DESK_TOP + Math.max(0, Math.floor((DESK_BOTTOM - DESK_TOP - height) / 2));
	var win = new Win(pMenu.title, x0, y0, x0 + width - 1, y0 + height - 1);
	win.action = pMenu.action;
	var columnW = Math.floor((width - 18 - (columns.length - 1) * 6) / columns.length);
	var boxes = [];
	columns.forEach(function(pGroups, pColumn) {
		var x = win.x0 + 9 + pColumn * (columnW + 6);
		var y = win.y0 + TAB_H + 8 + bannerH + 5;
		pGroups.forEach(function(pGroup) {
			boxes.push({ x0: x, y0: y, x1: x + columnW - 1, y1: y + groupHeight(pGroup) - 1, group: pGroup });
			pGroup.commands.forEach(function(pCommand, pIndex) {
				win.addButton(pCommand, x + 6, y + 9 + pIndex * (buttonH + GAP), columnW - 12, buttonH);
			});
			y += groupHeight(pGroup) + 9;
		});
	});
	win.addButtonRow([closeCmd()]);
	if (pMenu.focusKey)
		win.focus = Math.max(0, win.findKey(pMenu.focusKey));

	win.onFocus = function(pPen)
	{
		var command = (this.buttons[this.focus] || this.buttons[0]).cmd;
		if (!command.hint)
			return;
		var right = this.buttons[this.buttons.length - 1].x - 8;
		pPen.bar(BEOS_GRAY, this.x0 + 10, this.y1 - 28, right, this.y1 - 14);
		pPen.text(BEOS_DKGRAY, this.x0 + 12, this.y1 - 24, plainText(command.hint, Math.floor((right - this.x0 - 12) / 8)));
	};
	win.onPaint = function(pPen)
	{
		if (banner)
			beosBanner(pPen, win.x0 + 9, win.y0 + TAB_H + 8, win.x1 - 9, win.y0 + TAB_H + 47, pMenu.icon,
			           plainText(pMenu.heading || pMenu.title, Math.floor((width - 80) / 16)),
			           plainText(banner(), Math.floor((width - 80) / 8)));
		boxes.forEach(function(pBox) {
			beosGroupBox(pPen, pBox.x0, pBox.y0, pBox.x1, pBox.y1, pBox.group.label);
			(pBox.group.info || []).forEach(function(pInfo, pIndex) {
				var y = pBox.y0 + 9 + pIndex * INFO_H;
				var text = numText(pInfo[2]());
				beosIcon(pPen, pInfo[0], pBox.x0 + 10, y, 20);
				pPen.text(BEOS_BLACK, pBox.x0 + 38, y + 7, pInfo[1]);
				beosField(pPen, pBox.x1 - 67, y + 2, pBox.x1 - 8, y + 17);
				pPen.text(text === "0" ? BEOS_DKGRAY : BEOS_BLUE, pBox.x1 - 13 - text.length * 8, y + 7, text);
			});
		});
		if (win.buttons[win.focus] && win.buttons[win.focus].cmd.hint)
			win.onFocus(pPen);
		else
			pPen.text(BEOS_DKGRAY, win.x0 + 12, win.y1 - 24, gettext("Arrows: Move  Enter: Open"));
	};
	// Q is always there, since Quit is a command in all of the stock menus
	return win.run();
}

// ---- Scrolling ----

// The width of a scroll bar, and of the space that a RIPLightbarMenu uses for one
var SCROLLBAR_W = RIP_LBMENU_SCROLLBAR_WIDTH;
var SCROLLBAR_ROOM = RIP_LBMENU_SCROLLBAR_WIDTH + RIP_LBMENU_SCROLLBAR_GAP;

// Gives a RIPScrollbar the colors of a BeOS scroll bar, and lines for a grip
function styleScrollbar(pScrollbar)
{
	pScrollbar.colors.track = BEOS_DKGRAY;
	pScrollbar.colors.thumb = BEOS_GRAY;
	pScrollbar.colors.arrowBg = BEOS_GRAY;
	pScrollbar.colors.arrowFg = BEOS_BLACK;
	pScrollbar.colors.bevelBright = BEOS_WHITE;
	pScrollbar.colors.bevelDark = BEOS_DKGRAY;

	var buildFull = pScrollbar.buildFullRIP;
	pScrollbar.buildFullRIP = function()
	{
		// All of it is filled first, so that there are no gaps between the parts
		// on a stretched screen
		return RIPFillStyleNumeric(1, BEOS_DKGRAY) +
		       RIPBarNumeric(this.pos.x, this.pos.y, this.pos.x + this.size.width - 1, this.pos.y + this.size.height - 1) +
		       buildFull.call(this);
	};
	var buildThumb = pScrollbar.buildThumbRIP;
	pScrollbar.buildThumbRIP = function()
	{
		var rip = buildThumb.call(this);
		var thumb = this.getThumbGeometry();
		if (thumb.h < 12)
			return rip;
		rip += RIPFillStyleNumeric(1, BEOS_DKGRAY);
		for (var i = -1; i <= 1; ++i)
		{
			var y = thumb.y + Math.floor(thumb.h / 2) + i * 2;
			rip += RIPBarNumeric(this.pos.x + 4, y, this.pos.x + this.size.width - 5, y);
		}
		return rip;
	};
}

// Gets the vertical position that the terminal sends after a scroll bar's thumb is
// dragged, and returns the index of the item to have at the top (or -1)
function readThumbDrag(pScrollbar)
{
	var digits = "";
	while (digits.length < 4)
	{
		var digit = console.inkey(K_NONE, 500);
		if (!digit)
			break;
		digits += digit;
	}
	var y = parseInt(digits, 10);
	var room = pScrollbar._layout.trackHeight - pScrollbar.getThumbGeometry().h;
	if (isNaN(y) || room <= 0)
		return -1;
	var maxTop = pScrollbar.totalItems - pScrollbar.visibleCount;
	var top = Math.round((y - pScrollbar._layout.trackTop) * maxTop / room);
	return Math.max(0, Math.min(top, maxTop));
}

// ---- List window ----

// A window with a list of items (which is a RIPLightbarMenu), and a row of buttons.
//
// Parameters:
//  pList: An object with the following:
//    title, icon: The title, and the icon for each item
//    columns: An array of objects with 'title', 'width' (in characters), and
//             'right' (whether to align it to the right)
//    count: A function that returns the number of items
//    row: A function that returns an item (given its index) as an object with
//         'cells' (an array of text), and optionally 'bold' & 'dim'
//    sel: The index of the item to select at first
//    commands: The commands for the buttons. The window has a 'sel' property. A Close
//              button is added.
//    open: A function that is called (with the index and window) for the Enter key or
//          a click on the selected item. If this is left out, that closes the window
//          and the index is returned.
//    empty: The text to show when there are no items
//    status: Optional function that returns text for the lower left
//    action: The node action
//
// Return value: The index of the chosen item, or null
function listWindow(pList)
{
	var ROW_H = 13;
	var commands = available(pList.commands || []);
	if (!pList.open)
		commands.unshift(winCmd(gettext("Select"), null, "check", function(w) { w.open(); }));
	commands.push(closeCmd(pList.open ? undefined : gettext("Cancel")));

	var numChars = -1;
	pList.columns.forEach(function(pColumn) { numChars += pColumn.width + 1; });
	var width = Math.min(632, Math.max(numChars * 8 + 26 + SCROLLBAR_ROOM + 18, rowWidth(commands) + 18, 300));
	var x0 = Math.floor((640 - width) / 2);
	var win = new Win(pList.title, x0, DESK_TOP, x0 + width - 1, DESK_BOTTOM);
	win.action = (pList.action === undefined ? null : pList.action);
	win.addButtonRow(commands);
	win.focus = -1; // The Enter key is for the list until a button is focused
	var area = { x0: win.x0 + 9, y0: win.y0 + TAB_H + 8, x1: win.x1 - 9 };
	var rowsY = area.y0 + 17;
	var numRows = Math.floor((win.y1 - 39 - rowsY - 1) / ROW_H);
	area.y1 = rowsY + numRows * ROW_H;
	var textX = area.x0 + 22;

	// The icons are to the left of the menu, since they are the same for all items
	var menu = new RIPLightbarMenu(textX - 3, rowsY, area.x1 - textX + 3, numRows * ROW_H, false);
	menu.itemHeight = ROW_H;
	menu.textXOffset = 3;
	menu.textYOffset = 3;
	menu.noHorizontalScrollbar = true;
	menu.colors.itemBg = BEOS_WHITE;
	menu.colors.contentBg = BEOS_WHITE;
	menu.colors.selectedBg = BEOS_BLUE;
	menu.colors.selectedFg = BEOS_WHITE;
	menu.selectedItemIdx = pList.sel || 0;
	Object.defineProperty(win, "sel", {
		get: function() { return menu.selectedItemIdx; },
		set: function(pIndex) { menu.selectedItemIdx = pIndex; }
	});

	menu.NumItems = pList.count;
	menu.GetItem = function(pIndex)
	{
		if (pIndex < 0 || pIndex >= pList.count())
			return null;
		var item = this.MakeItemWithRetval(pIndex);
		// The menu asks for all items at times. Getting the text can be slow (it might
		// have to be read from a message or file base), so only visible items have it.
		if (pIndex >= this.topItemIdx && pIndex < this.topItemIdx + numRows)
		{
			var row = pList.row(pIndex);
			pList.columns.forEach(function(pColumn, pNum) {
				item.text += (pNum > 0 ? " " : "") + padText(row.cells[pNum], pColumn.width, pColumn.right);
			});
			item.text = escapeRIP(item.text.replace(/ +$/, ""));
			item.bold = row.bold;
			item.dim = row.dim;
		}
		return item;
	};
	menu._computeLayout = function()
	{
		RIPLightbarMenu_computeLayout.call(this);
		// The text always fits. The menu shouldn't shorten it, because it would count
		// the backslashes of escaped characters, which aren't shown.
		this._layout.charsPerItem = Infinity;
		if (this._vScrollbar !== null)
			styleScrollbar(this._vScrollbar);
	};
	menu._buildItemRIP = function(pIndex, pSelected)
	{
		var item = this.GetItem(pIndex);
		if (item === null)
			return "";
		this.colors.itemFg = (item.dim ? BEOS_DKGRAY : BEOS_BLACK);
		var rip = RIPLightbarMenu_buildItemRIP.call(this, pIndex, pSelected);
		if (item.bold)
			rip += RIPTextXYNumeric(this._layout.textX + 1, this._layout.menuTopY + (pIndex - this.topItemIdx) * ROW_H + this.textYOffset, item.text);
		return rip;
	};
	// The menu removes all mouse regions when it scrolls, so the window's have to be
	// added again
	menu._buildMouseRegionsRIP = function()
	{
		return (paintPen ? "" : win.mouseRIP());
	};
	win.moreRegions = function()
	{
		return (pList.count() > 0 ? RIPLightbarMenu_buildMouseRegionsRIP.call(menu) : "");
	};

	var paintPen = null;     // Collects the menu's drawing while the window is drawn
	var isShown = false;     // Whether to ignore the menu's drawing, when it is on the screen
	menu._sendRIP = function(pRIP)
	{
		if (paintPen)
			paintPen.foreign(pRIP);
		else if (!isShown)
			sendRIP(pRIP);
	};

	// Makes sure that the selection is valid & visible
	function adjust()
	{
		var count = pList.count();
		var sel = Math.max(0, Math.min(menu.selectedItemIdx, count - 1));
		var top = Math.min(menu.topItemIdx, sel);
		if (sel >= top + numRows)
			top = sel - numRows + 1;
		menu.selectedItemIdx = sel;
		menu.topItemIdx = Math.max(0, Math.min(top, count - numRows));
	}

	win.select = function(pIndex)
	{
		var oldSel = menu.selectedItemIdx;
		var oldTop = menu.topItemIdx;
		menu.selectedItemIdx = pIndex;
		adjust();
		this.setFocus(-1);
		if (painted !== this || pList.count() === 0)
			return;
		if (menu.topItemIdx !== oldTop)
			menu._drawFullMenu();
		else if (menu.selectedItemIdx !== oldSel)
			sendRIP(menu._buildItemRIP(oldSel, false) + menu._buildItemRIP(menu.selectedItemIdx, true));
	};

	// Draws the list again after the items have changed
	win.refresh = function()
	{
		painted = null;
	};

	win.open = function()
	{
		if (pList.count() === 0)
			return;
		if (pList.open)
			pList.open(this.sel, this);
		else
			this.close(this.sel);
	};

	win.onPaint = function(pPen)
	{
		adjust();
		beosField(pPen, area.x0, area.y0, area.x1, area.y1);
		// Column titles
		pPen.gradient([BEOS_WHITE, BEOS_GRAY], area.x0 + 1, area.y0 + 1, area.x1 - 1, rowsY - 1);
		pPen.line(BEOS_DKGRAY, area.x0 + 1, rowsY - 1, area.x1 - 1, rowsY - 1);
		var x = textX;
		pList.columns.forEach(function(pColumn, pNum) {
			if (pNum > 0)
				pPen.line(BEOS_DKGRAY, x - 5, area.y0 + 2, x - 5, rowsY - 2);
			pPen.text(BEOS_BLACK, x, area.y0 + 5, padText(pColumn.title, pColumn.width, pColumn.right).replace(/ +$/, ""));
			x += (pColumn.width + 1) * 8;
		});
		var count = pList.count();
		if (count === 0)
			pPen.text(BEOS_DKGRAY, textX, rowsY + 6, plainText(pList.empty || gettext("Nothing to list"), Math.floor((area.x1 - 1 - textX) / 8)));
		else
		{
			for (var i = 0; i < Math.min(count, numRows); ++i)
				beosIcon(pPen, pList.icon, area.x0 + 4, rowsY + i * ROW_H, 13);
			menu._computeLayout();
			paintPen = pPen;
			try
			{
				menu._sendRIP(menu._buildMenuBorderRIP());
				menu._drawFullMenu();
			}
			finally
			{
				paintPen = null;
			}
		}
		if (pList.status)
		{
			var room = Math.floor((win.buttons[0].x - area.x0 - 10) / 8);
			var statusText = plainText(pList.status());
			if (statusText.length <= room)
				pPen.text(BEOS_DKGRAY, area.x0 + 3, win.y1 - 24, statusText);
		}
	};

	// The menu takes care of these keys and its mouse regions. It returns for any
	// other key, which is then for the window.
	var MENU_KEYS = [KEY_UP, KEY_DOWN, KEY_PAGEUP, KEY_PAGEDN, KEY_HOME, KEY_END];
	menu.QuitKeysIncludes = function(pKey)
	{
		if (pKey === "\r")
			return (win.focus >= 0); // It's for the focused button
		var code = pKey.charCodeAt(0);
		return !(MENU_KEYS.indexOf(pKey) >= 0 || code >= MOUSE_SCROLL ||
		         (code >= RIP_LBMENU_MOUSE_ITEM_BASE && code < MOUSE_BASE));
	};
	// A click selects an item. Clicking on the selected item (as a double-click does)
	// opens it.
	menu.ValidateSelectItem = function(pIndex)
	{
		if (pIndex === this.selectedItemIdx)
			return true;
		this.selectedItemIdx = pIndex;
		return false;
	};
	menu.callOnItemNavOnStartup = true; // This is after the menu is drawn
	menu.OnItemNav = function(pOldIndex, pNewIndex)
	{
		if (pOldIndex < 0)
		{
			isShown = false;
			return;
		}
		typed = 0;
		if (screenDisturbed())
			painted = null;
		if (win.action !== null)
			syncNode(win.action);
		win.setFocus(-1);
		if (painted !== win)
			win.paint();
	};
	win.getKey = function()
	{
		if (pList.count() === 0)
			return console.getkey(K_NOECHO | K_NOCRLF | K_NOSPIN);
		isShown = true;
		var index = menu.GetVal();
		isShown = false;
		if (index === null)
			return menu.lastUserInput;
		win.setFocus(-1);
		return "\r";
	};

	var typed = 0; // The item number that has been typed so far
	win.onKey = function(pKey)
	{
		var isDigit = (pKey.length === 1 && pKey >= "0" && pKey <= "9");
		if (isDigit)
		{
			var num = typed * 10 + Number(pKey);
			if (num > pList.count())
				num = Number(pKey);
			typed = num;
			if (num > 0)
				this.select(num - 1);
			return true;
		}
		typed = 0;
		switch (pKey)
		{
			case " ":
				this.select(this.sel + numRows);
				return true;
			case KEY_LEFT:
				this.setFocus(this.focus <= 0 ? this.buttons.length - 1 : this.focus - 1);
				return true;
			case KEY_RIGHT:
				this.setFocus((this.focus + 1) % this.buttons.length);
				return true;
			case "\r":
				if (this.focus >= 0)
					return false;
				this.open();
				return true;
		}
		return false;
	};
	return win.run();
}

// Lets the user choose from an array of names. Returns the index, or null.
function pickWindow(pTitle, pIcon, pNames, pSel)
{
	return listWindow({
		title: pTitle,
		icon: pIcon,
		columns: [{ title: "#", width: 3, right: true }, { title: gettext("Name"), width: 48 }],
		count: function() { return pNames.length; },
		row: function(i) { return { cells: [i + 1, pNames[i]], bold: (i === pSel) }; },
		sel: Math.max(0, pSel || 0)
	});
}

// ---- Text window ----

// A window that shows text, which can be scrolled.
//
// Parameters:
//  pView: An object with the following:
//    title: The title
//    lines: An array of lines. A line can also be [label, value].
//    header: Optional array of [icon, label, value] to show above the text
//    width: The width of the text in characters (74 at most)
//    labelWidth: The width of the labels, for lines with a label & value
//    commands: Optional commands for the buttons. A Close button is added.
//    action: The node action
//
// Return value: The result of the command that closed it, or null
var TEXT_W = 74;
function textWindow(pView)
{
	var LINE_H = 10;
	var HEADER_H = 13;
	var numChars = pView.width || TEXT_W;
	var labelWidth = pView.labelWidth || 24;
	var lines = pView.lines;
	var header = pView.header || [];
	var commands = available(pView.commands || []);
	commands.push(closeCmd());

	var headerH = (header.length > 0 ? header.length * HEADER_H + 10 : 0);
	var width = Math.min(632, Math.max(numChars * 8 + 12 + SCROLLBAR_ROOM + 18, rowWidth(commands) + 18));
	var maxLines = Math.floor((DESK_BOTTOM - DESK_TOP - TAB_H - 8 - headerH - 10 - 39) / LINE_H);
	// A window that isn't for reading text is only as tall as it needs to be
	var numLines = (pView.width ? Math.max(4, Math.min(maxLines, lines.length)) : maxLines);
	var height = TAB_H + 8 + headerH + numLines * LINE_H + 10 + 39;
	var x0 = Math.floor((640 - width) / 2);
	var y0 = DESK_TOP + Math.floor((DESK_BOTTOM - DESK_TOP - height) / 2);
	var win = new Win(pView.title, x0, y0, x0 + width - 1, y0 + height - 1);
	win.action = (pView.action === undefined ? null : pView.action);
	win.addButtonRow(commands);
	win.focus = commands.length - 1;
	var top = 0;
	var area = { x0: win.x0 + 9, y0: win.y0 + TAB_H + 8 + headerH, x1: win.x1 - 9 };
	area.y1 = area.y0 + numLines * LINE_H + 7;
	var scrollbar = null;
	if (lines.length > numLines)
	{
		scrollbar = new RIPScrollbar(area.x1 - SCROLLBAR_W, area.y0 + 1, SCROLLBAR_W, area.y1 - area.y0 - 1);
		scrollbar.computeLayout();
		styleScrollbar(scrollbar);
		// Its regions depend on where the thumb is
		win.moreRegions = function() { return scrollbar.buildMouseRegionsRIP(); };
	}

	function drawLines(pPen)
	{
		beosField(pPen, area.x0, area.y0, area.x1, area.y1);
		for (var i = 0; i < numLines && top + i < lines.length; ++i)
		{
			var line = lines[top + i];
			var y = area.y0 + 5 + i * LINE_H;
			if (Array.isArray(line))
			{
				pPen.text(BEOS_BLUE, area.x0 + 7, y, plainText(line[0], labelWidth));
				pPen.text(BEOS_BLACK, area.x0 + 7 + labelWidth * 8, y, plainText(line[1], numChars - labelWidth));
			}
			else // Quoted text is blue
				pPen.text(/^ ?\w{0,3}> /.test(line) ? BEOS_BLUE : BEOS_BLACK, area.x0 + 7, y, plainText(line, numChars));
		}
		if (scrollbar)
		{
			scrollbar.setScrollState(lines.length, numLines, top);
			pPen.foreign(scrollbar.buildFullRIP());
		}
	}

	function scroll(pAmount)
	{
		var oldTop = top;
		if (pAmount === "up")
			pAmount = -(numLines - 1);
		else if (pAmount === "down")
			pAmount = numLines - 1;
		top = Math.max(0, Math.min(top + pAmount, lines.length - numLines));
		if (top === oldTop || painted !== win)
			return;
		var pen = new BeOSPen();
		drawLines(pen);
		pen.raw(win.mouseRIP());
		sendRIP(pen.rip);
	}

	win.onPaint = function(pPen)
	{
		header.forEach(function(pItem, pIndex) {
			var y = win.y0 + TAB_H + 10 + pIndex * HEADER_H;
			if (pItem[0])
				beosIcon(pPen, pItem[0], area.x0 + 2, y, 32);
			pPen.text(BEOS_DKGRAY, area.x0 + 44, y + 3, padText(pItem[1], 9, true));
			pPen.text(BEOS_BLACK, area.x0 + 124, y + 3, plainText(pItem[2], Math.floor((win.x1 - 12 - area.x0 - 124) / 8)), pIndex === 0);
		});
		drawLines(pPen);
	};
	win.onKey = function(pKey)
	{
		if (scrollbar && pKey.charCodeAt(0) >= MOUSE_SCROLL)
		{
			switch (pKey.charCodeAt(0))
			{
				case scrollbar.mouseChars.scrollUp:
					scroll(-1);
					break;
				case scrollbar.mouseChars.scrollDn:
					scroll(1);
					break;
				case scrollbar.mouseChars.trackPgUp:
					scroll("up");
					break;
				case scrollbar.mouseChars.trackPgDn:
					scroll("down");
					break;
				case scrollbar.mouseChars.thumbDrag:
					var newTop = readThumbDrag(scrollbar);
					if (newTop >= 0)
						scroll(newTop - top);
					break;
			}
			return true;
		}
		switch (pKey)
		{
			case KEY_UP:
				scroll(-1);
				return true;
			case KEY_DOWN:
				scroll(1);
				return true;
			case KEY_PAGEUP:
				scroll("up");
				return true;
			case KEY_PAGEDN:
			case " ":
				scroll("down");
				return true;
			case KEY_HOME:
				scroll(-lines.length);
				return true;
			case KEY_END:
				scroll(lines.length);
				return true;
		}
		return false;
	};
	return win.run();
}

// ---- E-mail ---------------------------------------------------------------------

function openEmail()
{
	if (!usesStockModule("emailsec", "email_sec"))
	{
		runText(function() { bbs.email_sec(); });
		return;
	}
	var options = moduleOptions("email_sec");
	menuWindow({
		title: gettext("E-mail"),
		icon: "mail",
		heading: format(gettext("Mail for %s"), user.alias),
		action: NODE_RMAL,
		banner: function() {
			var unread = user.stats.unread_mail_waiting;
			if (unread < 1)
				return gettext("You have no unread e-mail");
			return format(unread === 1 ? gettext("You have %u unread message") : gettext("You have %u unread messages"), unread);
		},
		columns: [
			[{ label: gettext("Read"), commands: [
				winCmd(gettext("Your e-mail"), "R", "inbox", function() { readMail(MAIL_YOUR, false); }, { on: options.read }),
				winCmd(gettext("Unread e-mail"), "U", "newMail", function() { readMail(MAIL_YOUR, true); }, { on: options.read_unread }),
				winCmd(gettext("Sent e-mail"), "K", "fromYou", function() { readMail(MAIL_SENT, false); }, { on: options.read_sent }),
				cmd(gettext("List & preview"), "L", "list", function() { bbs.exec("?msglist.js mail -preview"); }, { on: options.list })
			] }],
			[{ label: gettext("Send"), commands: [
				winCmd(gettext("Send e-mail"), "S", "pencil", function() { sendMail(WM_NONE); }, { on: options.send }),
				winCmd(gettext("Send NetMail"), "N", "globe", sendNetmail, { on: options.send_netmail }),
				winCmd(gettext("Send a file"), "A", "upload", function() { sendMail(WM_FILE); }, { on: options.send_attachment }),
				cmd(gettext("Feedback"), "F", "quote", function() { shell.send_feedback(); }, { on: options.feedback })
			] },
			{ label: gettext("Mailbox"), info: [
				["newMail", gettext("Unread"), function() { return user.stats.unread_mail_waiting; }],
				["inbox", gettext("Total"), function() { return user.stats.mail_waiting; }]
			] }]
		]
	});
}

function sendMail(pMode)
{
	var name = askText(gettext("Send e-mail to (user name or number, or an e-mail address)") + ":", "pencil", "", 128);
	if (name !== null)
		runText(function() { shell.send_email(name, pMode); });
}

function sendNetmail()
{
	var addr = askText(gettext("NetMail address (use commas between addresses if there are more than one)") + ":", "globe", "", 256);
	if (addr !== null)
		runText(function() { shell.send_netmail(addr); });
}

// Returns one of a message header's text fields, for a CP437 terminal
function headerText(pHeader, pField)
{
	var text = pHeader[pField] || "";
	if (pHeader.auxattr & MSG_HFIELDS_UTF8)
		text = utf8_cp437(text);
	return plainText(mimehdr.to_cp437(text) || text);
}

// Returns the name of a message's sender. As with the other readers, only a sysop can see
// who sent an anonymous message.
function senderText(pHeader, pWhich)
{
	if (isSenderHidden(pHeader, pWhich))
		return trimText(plainText(bbs.text(bbs.text.Anonymous)));
	return headerText(pHeader, "from");
}
function isSenderHidden(pHeader, pWhich)
{
	return pWhich !== MAIL_SENT && Boolean(pHeader.attr & MSG_ANONYMOUS) && !user.is_sysop;
}

// Whether the text of a message is HTML. This is known after its text has been read.
function isHTMLMessage(pHeader)
{
	return String(pHeader.text_subtype).toLowerCase() === "html" || /^text\/html/i.test(pHeader.content_type || "");
}

// Tells the sender of a message that the user has read it, as the built-in mail reader does
function tellSender(pHeader)
{
	if (system.node_list[bbs.node_num - 1].status !== NODE_INUSE) // Such as a quiet sysop
		return;
	if (pHeader.from_net_type)
		return;
	var sender = (pHeader.from_ext ? parseInt(pHeader.from_ext, 10) : system.matchuser(pHeader.from)) || 0;
	if (sender < 1 || sender === user.number)
		return;
	for (var i = 0; i < system.nodes; ++i)
	{
		var node = system.node_list[i];
		if (node.useron === sender && (node.status === NODE_INUSE || node.status === NODE_QUIET))
		{
			system.put_node_message(i + 1, format(bbs.text(bbs.text.UserReadYourMailNodeMsg), bbs.node_num, user.alias));
			return;
		}
	}
	system.put_telegram(sender, format(bbs.text(bbs.text.UserReadYourMail), user.alias, system.timestr()));
}

// Changes a message's attributes. pChange is given the current ones and returns the new ones.
function changeMailAttr(pBase, pNumber, pChange)
{
	// The header is read again, in case it was changed by something else
	var header = pBase.get_msg_header(/* by_offset: */false, pNumber, /* expand_fields: */false);
	if (header === null)
		return false;
	header.attr = pChange(header.attr);
	return pBase.put_msg_header(/* by_offset: */false, pNumber, header);
}

// Runs the BBS's own message reader. See openMailbox() for the parameters.
function readMailAsText(pWhich, pUnreadOnly)
{
	var mode = bbs.read_mail(pWhich, user.number, (user.mail_settings & LM_REVERSE) | (pUnreadOnly ? LM_UNREAD : 0));
	user.mail_settings = (user.mail_settings & ~LM_REVERSE) | (mode & LM_REVERSE);
}

// Shows the user's messages in a window, or with the message reader that SCFG has in
// place of the stock one. See openMailbox() for the parameters.
function readMail(pWhich, pUnreadOnly)
{
	if (usesStockModule("readmail", "msglist", /* built-in: */true))
		openMailbox(pWhich, pUnreadOnly);
	else
		runText(function() { readMailAsText(pWhich, pUnreadOnly); });
}

// Shows the messages sent to or by the user in a window.
//
// Parameters:
//  pWhich: MAIL_YOUR or MAIL_SENT
//  pUnreadOnly: Whether to only show unread messages
function openMailbox(pWhich, pUnreadOnly)
{
	if (pWhich === MAIL_SENT && (user.security.restrictions & UREST_READ_SENT_MAIL))
	{
		showTextString(bbs.text.R_ReadSentMail);
		return;
	}
	var base = new MsgBase("mail");
	if (!base.open())
	{
		showMessage(gettext("The mailbox could not be opened.") + "\n" + base.last_error, "warning");
		return;
	}
	var mail = []; // Newest first

	function loadList()
	{
		mail = [];
		(base.get_index() || []).forEach(function(pIndex) {
			if (pIndex.attr & (MSG_DELETE | MSG_VOTE))
				return;
			if ((pWhich === MAIL_SENT ? pIndex.from : pIndex.to) !== (user.number & 0xffff)) // The index has 16 bits for it
				return;
			if (pUnreadOnly && (pIndex.attr & MSG_READ))
				return;
			mail.unshift({ number: pIndex.number, attr: pIndex.attr, header: null });
		});
	}
	// Headers are only read for the messages that are shown
	function getHeader(pIndex)
	{
		var item = mail[pIndex];
		if (item.header === null)
			item.header = base.get_msg_header(/* by_offset: */false, item.number, /* expand_fields: */false) || {};
		return item.header;
	}
	// This marks the message as deleted. Synchronet removes it from the mail base the next
	// time that it does maintenance on it. (A script can't do that, so SCFG's option to
	// physically remove deleted e-mail immediately has no effect here.)
	function deleteMessage(pIndex)
	{
		if (mail[pIndex].attr & MSG_PERMANENT)
		{
			showMessage(gettext("This message can't be deleted."), "warning");
			return false;
		}
		if (!askYesNo(format(gettext("Delete \"%s\"?"), headerText(getHeader(pIndex), "subject")), "trash", true))
			return false;
		if (!changeMailAttr(base, mail[pIndex].number, function(pAttr) { return pAttr | MSG_DELETE; }))
		{
			showMessage(gettext("The message could not be deleted.") + "\n" + base.last_error, "warning");
			return false;
		}
		mail.splice(pIndex, 1);
		return true;
	}

	try
	{
		loadList();
		listWindow({
			title: pWhich === MAIL_SENT ? gettext("Sent E-mail") : pUnreadOnly ? gettext("Unread E-mail") : gettext("Your E-mail"),
			icon: "mail",
			action: pWhich === MAIL_SENT ? NODE_RSML : NODE_RMAL,
			columns: [
				{ title: "", width: 1 },
				{ title: pWhich === MAIL_SENT ? gettext("To") : gettext("From"), width: 23 },
				{ title: gettext("Subject"), width: 32 },
				{ title: gettext("Date"), width: 10 }
			],
			count: function() { return mail.length; },
			row: function(i) {
				var header = getHeader(i);
				var attr = mail[i].attr;
				return {
					cells: [
						(attr & MSG_REPLIED) ? "R" : (attr & MSG_READ) ? "" : "*",
						pWhich === MAIL_SENT ? headerText(header, "to") : senderText(header, pWhich),
						headerText(header, "subject"),
						dateText(header.when_written_time)
					],
					bold: !(attr & MSG_READ)
				};
			},
			empty: pUnreadOnly ? gettext("You have no unread e-mail") : gettext("There is no e-mail here"),
			status: function() { return format(gettext("%u messages"), mail.length); },
			open: function(pIndex, pWin) {
				// The message window returns which message to show next
				while (pIndex !== null && pIndex >= 0 && pIndex < mail.length && bbs.online)
				{
					pWin.sel = pIndex;
					pIndex = viewMail(base, mail, pIndex, pWhich, getHeader, deleteMessage);
				}
			},
			commands: [
				winCmd(gettext("Open"), "O", "book", function(w) { w.open(); }),
				winCmd(gettext("Delete"), "D", "trash", function(w) {
					if (mail.length > 0)
						deleteMessage(w.sel);
				}),
				cmd(gettext("Terminal"), "T", "terminal", function() {
					readMailAsText(pWhich, pUnreadOnly);
					loadList();
				})
			]
		});
	}
	finally
	{
		base.close();
	}
}

// Shows one message. Returns the index of the message to show next, or null.
function viewMail(pBase, pMail, pIndex, pWhich, pGetHeader, pDelete)
{
	var item = pMail[pIndex];
	var header = pGetHeader(pIndex);
	if (header.number === undefined)
	{
		showMessage(gettext("This message is no longer available."), "warning");
		return null;
	}
	var text = pBase.get_msg_body(header, /* strip_ctrl_a: */true, /* dot_stuffing: */false, /* tails: */true, /* plain_text: */true) || "";
	if (header.is_utf8)
		text = utf8_cp437(text);
	if (isHTMLMessage(header))
		text = html2asc(text).replace(/(\r\n){3,}/g, "\r\n\r\n");
	var hasANSI = /\x1b\[/.test(text);
	text = text.replace(/\x1b\[[0-9;?=<>]*[ -\/]*[@-~]/g, "").replace(/\xff/g, " ").replace(/\t/g, "    ");
	var lines = word_wrap(text, TEXT_W, (header.columns || 80) - 1).replace(/\r/g, "").split("\n");
	while (lines.length > 0 && trimText(lines[0]) === "")
		lines.shift();
	while (lines.length > 0 && trimText(lines[lines.length - 1]) === "")
		lines.pop();
	if (hasANSI)
		lines.unshift(gettext("[This message has ANSI graphics. Use Text to see them.]"), "");
	var hasFile = Boolean(header.auxattr & (MSG_FILEATTACH | MSG_MIMEATTACH));
	if (hasFile)
		lines.unshift(gettext("[This message has an attached file. Use File to download it.]"), "");

	// As with the other readers, a message is marked as read when it is shown
	if (pWhich === MAIL_YOUR && !(item.attr & MSG_READ))
	{
		var markRead = function(pAttr) { return pAttr | MSG_READ | ((pAttr & MSG_KILLREAD) ? MSG_DELETE : 0); };
		if (changeMailAttr(pBase, item.number, markRead))
		{
			item.attr |= MSG_READ;
			tellSender(header);
		}
	}

	var fromAddr = header.from_net_addr && !isSenderHidden(header, pWhich) ? " <" + header.from_net_addr + ">" : "";
	var canReply = (pWhich === MAIL_YOUR && (user.is_sysop || !(header.attr & (MSG_NOREPLY | MSG_ANONYMOUS))));
	var result = textWindow({
		title: format(gettext("Message %u of %u"), pIndex + 1, pMail.length),
		header: [
			["mail", gettext("Subject") + ":", headerText(header, "subject")],
			[null, gettext("From") + ":", senderText(header, pWhich) + fromAddr],
			[null, gettext("To") + ":", headerText(header, "to")],
			[null, gettext("Date") + ":", system.timestr(header.when_written_time)]
		],
		lines: lines,
		commands: [
			cmd(gettext("Prev"), "P", "prev", null, { result: "prev", on: pIndex > 0 }),
			cmd(gettext("Next"), "N", "next", null, { result: "next", on: pIndex < pMail.length - 1 }),
			cmd(gettext("Reply"), "R", "pencil", null, { result: "reply", on: canReply }),
			winCmd(gettext("File"), "F", "download", function() {
				runText(function() { bbs.download_msg_attachments(header, /* del: */pWhich === MAIL_YOUR); }, null, true);
			}, { on: hasFile && typeof bbs.download_msg_attachments === "function" }),
			cmd(gettext("Del"), "D", "trash", null, { result: "delete" }),
			cmd(gettext("Text"), "T", "terminal", function() {
				var body = pBase.get_msg_body(header, false, false, true, true) || "";
				var isUTF8 = header.is_utf8;
				if (isHTMLMessage(header))
				{
					// The entities in HTML are converted to CP437
					body = html2asc(isUTF8 ? utf8_cp437(body) : body).replace(/\xff/g, " ");
					isUTF8 = false;
				}
				console.putmsg(body, P_NOATCODES | P_WORDWRAP | (isUTF8 ? P_UTF8 : 0) | (typeof P_NOAPC === "undefined" ? 0 : P_NOAPC));
			}, { pause: true })
		]
	});
	switch (result)
	{
		case "prev":
			return pIndex - 1;
		case "next":
			return pIndex + 1;
		case "delete":
			// After a message is deleted, the next one has the same index
			pDelete(pIndex);
			return pIndex;
		case "reply":
			replyToMail(pBase, item, header);
			return pIndex;
	}
	return null;
}

// This chooses the recipient in the same way as msglist.js & the built-in mail reader
function replyToMail(pBase, pItem, pHeader)
{
	var addr;
	var userNum = 0;
	if (!pHeader.replyto_net_type && !pHeader.from_net_type)
	{
		if (pHeader.replyto_ext)
			userNum = parseInt(pHeader.replyto_ext, 10);
		else if (pHeader.replyto && pHeader.replyto.toLowerCase() !== String(pHeader.from).toLowerCase())
			userNum = system.matchuser(pHeader.replyto, /* sysop_alias: */false);
		if (!(userNum >= 1 && userNum <= system.lastuser) || (new User(userNum).settings & (USER_DELETED | USER_INACTIVE)))
			userNum = 0;
	}
	if (pHeader.replyto_net_type)
		addr = pHeader.replyto_net_addr;
	else if (pHeader.from_net_type)
	{
		addr = String(pHeader.from_net_addr);
		if (addr.indexOf("@") < 0)
			addr = pHeader.from + "@" + addr;
	}
	// An address that isn't sent as NetMail (such as one of this BBS's own) is local
	if (addr !== undefined && pHeader.from_ext && !system.check_netmail_addr(addr))
		addr = undefined;
	if (addr === undefined && !userNum)
		userNum = parseInt(pHeader.from_ext, 10) || 0;
	if (addr === undefined && !userNum)
	{
		showMessage(gettext("The sender of this message can't be replied to."), "warning");
		return;
	}
	if (addr !== undefined)
	{
		addr = askText(gettext("Reply to") + ":", "pencil", addr, 128, true);
		if (addr === null)
			return;
	}
	runText(function() {
		var sent = (addr !== undefined ? bbs.netmail(addr.split(","), pHeader) : bbs.email(userNum, pHeader));
		if (sent && changeMailAttr(pBase, pItem.number, function(pAttr) { return pAttr | MSG_REPLIED; }))
			pItem.attr |= MSG_REPLIED;
	});
}

// ---- Chat -----------------------------------------------------------------------

function openChat()
{
	if (!usesStockModule("chatsec", "chat_sec"))
	{
		runText(function() { bbs.chat_sec(); });
		return;
	}
	if (user.security.restrictions & UREST_CHAT)
	{
		showTextString(bbs.text.R_Chat);
		return;
	}
	var options = load({}, "modopts.js", "chat") || moduleOptions("chat_sec");
	function allowed(pName)
	{
		var requirements = options[pName + "_requirements"];
		return (options[pName] === undefined || options[pName]) && (requirements === undefined || user.compare_ars(requirements));
	}
	// These are flags for the user and also for the node
	function nodeFlagCmd(pLabel, pKey, pChatFlag, pNodeFlag, pOn)
	{
		return checkCmd(pLabel, pKey, function() { return !(user.chat_settings & pChatFlag); }, function() {
			user.chat_settings ^= pChatFlag;
			system.node_list[bbs.node_num - 1].misc ^= pNodeFlag;
		}, { on: pOn });
	}
	menuWindow({
		title: gettext("Chat"),
		icon: "chat",
		action: NODE_CHAT,
		banner: function() {
			return system.operator_available ? gettext("The sysop is available to chat") : gettext("The sysop is not available to chat right now");
		},
		columns: [
			[{ label: gettext("On this BBS"), commands: [
				cmd(gettext("Multinode chat"), "J", "chat", function() { bbs.multinode_chat(); }, { on: options.multinode }),
				cmd(gettext("Private chat"), "P", "lock", function() { bbs.private_chat(); }, { on: options["private"] }),
				cmd(gettext("Page the sysop"), "C", "bell", function() { shell.page_sysop(); }, { on: options.page_sysop }),
				cmd(gettext("Talk to the guru"), "T", "guru", function() { bbs.page_guru(); }, { on: options.guru })
			] }],
			[{ label: gettext("Other systems"), commands: [
				winCmd(gettext("IRC"), "R", "hash", function() { openIRC(options); }, { on: allowed("irc") }),
				cmd(gettext("Inter-BBS messages"), "I", "im", function() { bbs.exec("?sbbsimsg.js"); }, { on: allowed("imsg") }),
				cmd(gettext("Finger a user"), "F", "finger", function() { bbs.exec("?finger.js"); }, { on: allowed("finger"), pause: true })
			] },
			{ label: gettext("Settings"), commands: [
				nodeFlagCmd(gettext("Available to chat"), "D", CHAT_NOPAGE, NODE_POFF, options.availability),
				nodeFlagCmd(gettext("Activity alerts"), "A", CHAT_NOACT, NODE_AOFF, options.activity_alerts),
				flagCmd(gettext("Split-screen chat"), "S", "chat_settings", CHAT_SPLITP, false, { on: options.split_screen })
			] }]
		]
	});
}

function openIRC(pOptions)
{
	function splitList(pText)
	{
		return String(pText).split(",").map(trimText);
	}
	var servers = splitList(pOptions.irc_server === undefined ? "irc.synchro.net 6667" : pOptions.irc_server);
	var server = servers[0];
	if (servers.length > 1)
	{
		var index = pickWindow(gettext("IRC Server"), "globe", servers);
		if (index === null)
			return;
		server = servers[index];
	}
	var level = (pOptions.irc_seclevel === undefined ? 90 : pOptions.irc_seclevel);
	if (user.security.level >= level || (user.security.exemptions & UEXEMPT_CHAT_PAGE))
	{
		server = askText(gettext("IRC server") + ":", "hash", server, 40);
		if (server === null || server.length < 4)
			return;
	}
	// There can be a list of channels for each server
	var channels = splitList(pOptions[server] !== undefined ? pOptions[server]
	                         : pOptions.irc_channel === undefined ? "#Synchronet" : pOptions.irc_channel);
	var channel;
	if (channels.length > 1)
	{
		var index = pickWindow(gettext("IRC Channel"), "hash", channels);
		channel = (index === null ? null : channels[index]);
	}
	else
		channel = askText(gettext("IRC channel") + ":", "hash", channels[0], 40);
	if (channel === null)
		return;
	if (server.indexOf(" ") < 0)
		server += " 6667";
	runText(function() { bbs.exec("?irc -a " + server + " " + channel); });
}

// ---- QWK packets ----------------------------------------------------------------

function openQWK()
{
	if (!usesStockModule("qwksec", "qwk_sec"))
	{
		runText(function() { bbs.qwk_sec(); });
		return;
	}
	function clearTemp()
	{
		directory(system.temp_dir + "*").forEach(function(pFile) { file_remove(pFile); });
	}
	menuWindow({
		title: gettext("QWK Packets"),
		icon: "package",
		action: NODE_TQWK,
		banner: function() { return gettext("Read and reply to messages offline"); },
		columns: [
			[{ label: gettext("Transfer"), commands: [
				cmd(gettext("Download packet"), "D", "download", function() { bbs.qwk_download(); }),
				cmd(gettext("Upload replies"), "U", "upload", function() { bbs.qwk_upload(); })
			] }],
			[{ label: gettext("Setup"), commands: [
				cmd(gettext("Select areas"), "S", "list", function() { bbs.cfg_msg_scan(SCAN_CFG_NEW); clearTemp(); }),
				cmd(gettext("Message pointers"), "P", "target", function() { bbs.cfg_msg_ptrs(); clearTemp(); }),
				winCmd(gettext("Packet settings"), "C", "gear", function() { openQWKSettings(); clearTemp(); })
			] }]
		]
	});
}

function openQWKSettings()
{
	function flag(pLabel, pKey, pFlag, pInverted)
	{
		return flagCmd(pLabel, pKey, "qwk_settings", pFlag, pInverted);
	}
	// Steps through none, the first flag, and the second flag
	function step(pFirst, pSecond)
	{
		var qwk = user.qwk_settings;
		var next = (qwk & pFirst) ? pSecond : (qwk & pSecond) ? 0 : pFirst;
		user.qwk_settings = (qwk & ~(pFirst | pSecond)) | next;
	}
	menuWindow({
		title: gettext("QWK Packet Settings"),
		icon: "gear",
		width: 600,
		action: NODE_TQWK,
		columns: [
			[{ label: gettext("Contents"), commands: [
				winCmd(gettext("E-mail"), "E", "mail", function() { step(QWK_EMAIL, QWK_ALLMAIL); }, {
					value: function() {
						return (user.qwk_settings & QWK_EMAIL) ? gettext("Unread only") : yesNo(user.qwk_settings & QWK_ALLMAIL);
					}
				}),
				flag(gettext("E-mail attachments"), "I", QWK_ATTACH),
				flag(gettext("Delete packed e-mail"), "D", QWK_DELMAIL),
				flag(gettext("Messages from you"), "Y", QWK_BYSELF),
				flag(gettext("New files list"), "F", QWK_FILES),
				flag(gettext("Index files"), "N", QWK_NOINDEX, true),
				flag(gettext("Control files"), "C", QWK_NOCTRL, true),
				flag(gettext("HEADERS.DAT file"), "H", QWK_HEADERS),
				flag(gettext("VOTING.DAT file"), "V", QWK_VOTING)
			] }],
			[{ label: gettext("Format"), commands: [
				winCmd(gettext("Archive type"), "T", "package", chooseArchiveType, { value: function() { return user.temp_file_ext; } }),
				winCmd(gettext("Ctrl-A codes"), "A", "picture", function() { step(QWK_EXPCTLA, QWK_RETCTLA); }, {
					value: function() {
						return (user.qwk_settings & QWK_EXPCTLA) ? gettext("To ANSI")
							: (user.qwk_settings & QWK_RETCTLA) ? gettext("Leave in") : gettext("Strip");
					}
				}),
				flag(gettext("Extended (QWKE)"), "X", QWK_EXT),
				flag(gettext("Time zone (@TZ)"), "Z", QWK_TZ),
				flag(gettext("Path (@VIA)"), "P", QWK_VIA),
				flag(gettext("Message IDs"), "M", QWK_MSGID),
				flag(gettext("UTF-8 characters"), "U", QWK_UTF8),
				flag(gettext("MIME-encoded text"), "G", QWK_MIME),
				flag(gettext("Word-wrap text"), "W", QWK_WORDWRAP)
			] }]
		]
	});
}

function chooseArchiveType()
{
	var types;
	if (typeof bbs.get_archive_formats === "function")
		types = bbs.get_archive_formats();
	else
		types = (typeof Archive === "function" && Archive.supported_formats) || ["zip"];
	var index = pickWindow(gettext("Archive Type"), "package", types, types.indexOf(user.temp_file_ext));
	if (index !== null)
		user.temp_file_ext = types[index];
}

// ---- Text files -----------------------------------------------------------------

function openTextFiles()
{
	if (!usesStockModule("textsec", "text_sec"))
	{
		runText(function() { bbs.text_sec(); });
		return;
	}
	var fname = (typeof file_cfgname === "function" ? file_cfgname(system.ctrl_dir, "file.ini") : system.ctrl_dir + "file.ini");
	var file = new File(fname);
	if (!file.open("r"))
	{
		runText(function() { bbs.text_sec(); });
		return;
	}
	var sections = file.iniGetAllObjects("code", "text:");
	file.close();
	sections = sections.filter(function(pSection) { return bbs.compare_ars(pSection.ars); });
	if (sections.length === 0)
	{
		showTextString(bbs.text.NoTextSections, "info");
		return;
	}
	if (sections.length === 1 && !user.is_sysop)
	{
		openTextSection(sections[0]);
		return;
	}
	listWindow({
		title: gettext("Text Files"),
		icon: "folder",
		action: NODE_RTXT,
		columns: [{ title: "#", width: 3, right: true }, { title: gettext("Section"), width: 50 }],
		count: function() { return sections.length; },
		row: function(i) { return { cells: [i + 1, sections[i].name] }; },
		open: function(i) { openTextSection(sections[i]); },
		commands: [
			winCmd(gettext("Open"), "O", "folder", function(w) { w.open(); }),
			cmd(gettext("Edit"), "E", "wrench", function() { bbs.text_sec(); }, { ars: "SYSOP" })
		]
	});
}

function openTextSection(pSection)
{
	var base = system.data_dir + "text/" + pSection.code.toLowerCase();
	var settings = {};
	var list = [];
	var file = new File(base + ".ini");
	if (file.open("r"))
	{
		settings = file.iniGetObject(null) || {};
		list = file.iniGetAllObjects();
		file.close();
	}
	list = list.filter(function(pItem) { return pItem.ars === undefined || bbs.compare_ars(pItem.ars); });
	listWindow({
		title: pSection.name,
		icon: "page",
		action: NODE_RTXT,
		columns: [{ title: "#", width: 3, right: true }, { title: gettext("Text file"), width: 66 }],
		count: function() { return list.length; },
		row: function(i) { return { cells: [i + 1, list[i].desc || file_getname(list[i].name)] }; },
		empty: gettext("There are no files in this section"),
		commands: [winCmd(gettext("Read"), "R", "book", function(w) { w.open(); })],
		open: function(i, pWin) {
			var item = list[i];
			var path = file_getcase(base + "/" + item.name) || file_getcase(bbs.cmdstr(item.name))
				|| base + "/" + file_getname(item.name);
			log(LOG_INFO, "read text file: " + path);
			// The mode is an expression, such as "P_CPM_EOF | P_NOATCODES"
			var mode = eval(item.mode || settings.mode || "P_CPM_EOF");
			var bps = outputRate(item.bps === undefined ? settings.bps : item.bps);
			var delay = item.line_delay;
			// A file with its own bps of 0 is shown at full speed, without the section's delay
			if (delay === undefined && (item.bps === undefined || bps > 0))
				delay = settings.line_delay;
			delay = Math.max(0, Math.min(parseInt(delay, 10) || 0, 9999));
			// A file that is shown slowly, or just the end of it, needs the text screen. So
			// does one with other kinds of color codes.
			var isPlain = (!bps && !delay && !item.tail && !item.petscii_graphics && !(mode & TEXT_CODE_MODES));
			if (!isPlain || !showPlainFile(path, item.desc, Boolean(mode & (P_UTF8 | P_AUTO_UTF8))))
				runText(function() { printTextFile(path, item, mode, item.cols || settings.cols, bps, delay); });
			if (settings.auto_advance && i < list.length - 1)
				pWin.sel = i + 1;
		}
	});
}

// The print modes for files that have something other than plain text or Ctrl-A codes
var TEXT_CODE_MODES = P_PETSCII | P_MARKUP | P_WILDCAT | P_PCBOARD | P_WWIV | P_CELERITY | P_RENEGADE;

// Returns the fastest speed that a terminal can be set to that isn't more than pBPS, or
// 0 for unlimited (see console.output_rate)
function outputRate(pBPS)
{
	var RATES = [300, 600, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 76800, 115200];
	var bps = parseInt(pBPS, 10) || 0;
	if (bps <= 0)
		return 0;
	var rate = RATES[0];
	for (var i = 0; i < RATES.length && RATES[i] <= bps; ++i)
		rate = RATES[i];
	return rate;
}

// Shows a file on the text screen and waits for a key, in the same way as text_sec.js.
//
// Parameters:
//  pPath: The path of the file
//  pItem: The file's settings, from the section's .ini file
//  pMode: The print mode (P_* flags)
//  pColumns: The width that the file was made for, or undefined
//  pBPS: The speed to show it at, from outputRate()
//  pDelay: The number of milliseconds to pause after each line, if the terminal's speed
//          isn't changed
function printTextFile(pPath, pItem, pMode, pColumns, pBPS, pDelay)
{
	// A RIP file can change the text window & viewport, so they are reset before and after
	var RESET_WINDOWS = "\x02|*\r\n";
	var savedRate = console.output_rate;
	var savedDelay = console.line_delay;
	if (pItem.petscii_graphics)
		console.putbyte(142);
	console.write(RESET_WINDOWS);
	try
	{
		if (pBPS)
			console.output_rate = pBPS;
		// The rate is still 0 if the terminal can't change it
		if (pDelay && (!pBPS || console.output_rate !== pBPS))
			console.line_delay = pDelay;
		if (pItem.tail)
			console.printtail(pPath, pItem.tail, pMode, pColumns);
		else
			console.printfile(pPath, pMode, pColumns);
		console.line_delay = savedDelay;
		console.pause();
	}
	finally
	{
		// The speed is changed back after the pause, because the terminal could still be
		// showing the file until then
		console.line_delay = savedDelay;
		if (pBPS)
			console.output_rate = savedRate;
		console.write(RESET_WINDOWS);
		console.line_counter = 0; // It has been read, so don't wait for another key
	}
}

// Shows a file in a window if it is plain text. Returns false if it isn't (because it
// has colors, graphics, RIP commands, or @-codes), so that it can be shown on the text
// screen. pIsUTF8 is optional: Whether the file might be UTF-8 rather than CP437, in which
// case only ASCII text is shown in a window.
function showPlainFile(pPath, pTitle, pIsUTF8)
{
	var file = new File(pPath);
	if (file_size(pPath) > 200000 || !file.open("rb"))
		return false;
	var text = file.read() || "";
	file.close();
	text = text.replace(/\x1a[\s\S]*$/, "").replace(/\t/g, "    ").replace(/\r/g, "");
	if (/[\x00-\x09\x0b\x0e-\x1f]|@[A-Z][A-Z_0-9:\-]*@/.test(text) || /[\x80-\xff]{3}/.test(text) || /^!\|/m.test(text) || (pIsUTF8 && /[\x80-\xff]/.test(text)))
		return false;
	textWindow({ title: pTitle || file_getname(pPath), lines: word_wrap(text, TEXT_W, 79, false).split("\n") });
	return true;
}

// ---- External programs ----------------------------------------------------------

function openPrograms()
{
	if (!usesStockModule("xtrnsec", "xtrn_sec"))
	{
		runText(function() { bbs.xtrn_sec(); });
		return;
	}
	if (user.security.restrictions & UREST_XTRN)
	{
		showTextString(bbs.text.R_ExternalPrograms);
		return;
	}
	var options = moduleOptions("xtrn_sec");
	var sections = xtrn_area.sec_list.slice();
	if (sections.length === 0)
	{
		showTextString(bbs.text.NoXtrnPrograms, "info");
		return;
	}
	if (options.sort)
		sections.sort(compareNames);
	if (sections.length === 1)
	{
		openProgramSection(sections[0], options);
		return;
	}
	listWindow({
		title: gettext("External Programs"),
		icon: "folder",
		action: NODE_XTRN,
		columns: [
			{ title: "#", width: 3, right: true },
			{ title: gettext("Section"), width: 44 },
			{ title: gettext("Programs"), width: 8, right: true }
		],
		count: function() { return sections.length; },
		row: function(i) { return { cells: [i + 1, sections[i].name, sections[i].prog_list.length] }; },
		open: function(i) { openProgramSection(sections[i], options); },
		commands: [winCmd(gettext("Open"), "O", "folder", function(w) { w.open(); })]
	});
}

function compareNames(pA, pB)
{
	var a = pA.name.toLowerCase();
	var b = pB.name.toLowerCase();
	return (a > b ? 1 : a < b ? -1 : 0);
}

function openProgramSection(pSection, pOptions)
{
	var programs = pSection.prog_list.slice();
	js.global.xtrn_sec = pSection.name; // Some programs & menus use this
	function runProgram(pIndex)
	{
		if (programs[pIndex])
			runText(function() { bbs.exec_xtrn(programs[pIndex].code); });
	}
	if (programs.length === 1 && pOptions.autoexec)
	{
		runProgram(0);
		return;
	}
	if (pOptions.sort)
		programs.sort(compareNames);
	var hasCost = programs.some(function(pProgram) { return pProgram.cost > 0; });
	var columns = [{ title: "#", width: 3, right: true }, { title: gettext("Program"), width: 44 }];
	if (hasCost)
		columns.push({ title: gettext("Cost"), width: 9, right: true });
	listWindow({
		title: pSection.name,
		icon: "joystick",
		action: NODE_XTRN,
		columns: columns,
		count: function() { return programs.length; },
		row: function(i) { return { cells: [i + 1, programs[i].name, hasCost ? numText(programs[i].cost) : ""] }; },
		empty: gettext("No programs are available in this section"),
		open: runProgram,
		commands: [winCmd(gettext("Run"), "R", "rocket", function(w) { w.open(); })]
	});
}

// ---- Message & file areas -------------------------------------------------------

function subLabel()
{
	var group = msg_area.grp_list[bbs.curgrp];
	var sub = (group ? group.sub_list[bbs.cursub] : null);
	return sub ? group.name + " / " + sub.name : gettext("No message areas");
}

function dirLabel()
{
	var library = file_area.lib_list[bbs.curlib];
	var dir = (library ? library.dir_list[bbs.curdir] : null);
	return dir ? library.name + " / " + dir.name : gettext("No file areas");
}

// Lets the user choose from message groups, sub-boards, file libraries, or directories.
//
// Parameters:
//  pTitle: The window title
//  pAreas: The array of areas
//  pCurrent: The index of the current one
//  pCountTitle: The title of the column with the counts
//  pCount: A function that returns the count for an area
function pickArea(pTitle, pAreas, pCurrent, pCountTitle, pCount)
{
	if (pAreas.length === 0)
	{
		showMessage(gettext("None are available."));
		return null;
	}
	return listWindow({
		title: pTitle,
		icon: "folder",
		columns: [
			{ title: "#", width: 4, right: true },
			{ title: gettext("Description"), width: 50 },
			{ title: pCountTitle, width: 9, right: true }
		],
		count: function() { return pAreas.length; },
		row: function(i) { return { cells: [i + 1, pAreas[i].description, numText(pCount(pAreas[i]))], bold: (i === pCurrent) }; },
		sel: pCurrent
	});
}

function pickGroup()
{
	return pickArea(gettext("Message Groups"), msg_area.grp_list, bbs.curgrp, gettext("Areas"),
	                function(pGroup) { return pGroup.sub_list.length; });
}
function pickLibrary()
{
	return pickArea(gettext("File Libraries"), file_area.lib_list, bbs.curlib, gettext("Areas"),
	                function(pLibrary) { return pLibrary.dir_list.length; });
}
function pickSub(pGroup)
{
	var group = msg_area.grp_list[pGroup];
	var sub = pickArea(group ? group.name : gettext("Message Areas"), group ? group.sub_list : [], shell.cursub(pGroup), gettext("Messages"),
	                   function(pSub) { return pSub.posts; });
	if (sub === null)
		return false;
	bbs.curgrp = pGroup;
	bbs.cursub = sub;
	return true;
}
function pickDir(pLibrary)
{
	var library = file_area.lib_list[pLibrary];
	var dir = pickArea(library ? library.name : gettext("File Areas"), library ? library.dir_list : [], shell.curdir(pLibrary), gettext("Files"),
	                   function(pDir) { return pDir.files; });
	if (dir === null)
		return false;
	bbs.curlib = pLibrary;
	bbs.curdir = dir;
	return true;
}

// Chooses a group and then a sub-board. Canceling the second goes back to the first.
function jumpToSub()
{
	if (msg_area.grp_list.length === 1)
	{
		pickSub(0);
		return;
	}
	var group;
	while (bbs.online && (group = pickGroup()) !== null && !pickSub(group))
		;
}
function jumpToDir()
{
	if (file_area.lib_list.length === 1)
	{
		pickDir(0);
		return;
	}
	var library;
	while (bbs.online && (library = pickLibrary()) !== null && !pickDir(library))
		;
}

// Asks for the number of an area.
//
// Parameters:
//  pPrompt: The text for the dialog
//  pMax: The highest number
//  pInitial: The digit that the user already typed, if any
//  pApply: A function that is given the index
function goToNumber(pPrompt, pMax, pInitial, pApply)
{
	if (pMax < 1)
		return;
	if (pInitial && Number(pInitial) * 10 > pMax) // There can't be another digit
	{
		if (Number(pInitial) <= pMax)
			pApply(Number(pInitial) - 1);
		return;
	}
	var text = askText(format("%s (1-%u):", pPrompt, pMax), "target", pInitial || "", 5, true);
	var num = parseInt(text, 10);
	if (num >= 1 && num <= pMax)
		pApply(num - 1);
}
function goToSub(pDigit)
{
	var group = msg_area.grp_list[bbs.curgrp];
	goToNumber(gettext("Message area number"), group ? group.sub_list.length : 0, pDigit, function(i) { bbs.cursub = i; });
}
function goToGroup(pDigit)
{
	goToNumber(gettext("Message group number"), msg_area.grp_list.length, pDigit, function(i) { bbs.curgrp = i; });
}
function goToDir(pDigit)
{
	var library = file_area.lib_list[bbs.curlib];
	goToNumber(gettext("File area number"), library ? library.dir_list.length : 0, pDigit, function(i) { bbs.curdir = i; });
}
function goToLibrary(pDigit)
{
	goToNumber(gettext("File library number"), file_area.lib_list.length, pDigit, function(i) { bbs.curlib = i; });
}

// ---- Files ----------------------------------------------------------------------

function currentDir()
{
	var library = file_area.lib_list[bbs.curlib];
	return (library && library.dir_list[bbs.curdir]) || null;
}

// Shows the files in the current directory
function openFileList()
{
	var dir = currentDir();
	if (dir === null)
	{
		showMessage(gettext("No file areas are available."));
		return;
	}
	if (!usesStockModule("listfiles", "listfiles", /* built-in: */true))
	{
		runText(function() { shell.list_files(); });
		return;
	}
	var files = [];
	function loadFiles()
	{
		files = [];
		var base = new FileBase(dir.code);
		if (!base.open())
			return false;
		files = (base.get_names() || []).map(function(pName) { return { name: pName, info: null }; });
		base.close();
		return true;
	}
	if (!loadFiles())
	{
		// This is also what happens if nothing was ever uploaded there
		showTextString(bbs.text.EmptyDir, "info");
		return;
	}
	// The details are only read for the files that are shown
	function getInfo(pIndex)
	{
		var file = files[pIndex];
		if (file.info === null)
		{
			file.info = {};
			var fileBase = new FileBase(dir.code);
			if (fileBase.open())
			{
				file.info = fileBase.get(file.name, FileBase.DETAIL.EXTENDED) || {};
				fileBase.close();
			}
		}
		return file.info;
	}
	// Runs a function for the selected file, using its complete name
	function withFile(pFn)
	{
		return function(pWin) {
			if (files.length > 0)
				pFn(getInfo(pWin.sel).name || files[pWin.sel].name, pWin.sel);
		};
	}
	var canDownload = Boolean(dir.can_download && !(user.security.restrictions & UREST_DOWNLOAD));
	var download = withFile(function(pName) {
		runText(function() { bbs.list_file_info(dir.number, pName, FI_DOWNLOAD); });
	});
	var hasStockInfo = usesStockModule("fileinfo", "fileinfo", /* built-in: */true)
		&& usesStockModule("extfileinfo", "extfileinfo", /* built-in: */true);
	var showInfo = withFile(function(pName, pIndex) {
		if (hasStockInfo)
			showFileDetails(dir, pName, getInfo(pIndex));
		else
			runText(function() { bbs.list_file_info(dir.number, pName, FI_INFO); }, null, true);
	});
	listWindow({
		title: dir.description,
		icon: "page",
		action: NODE_XFER,
		columns: [
			{ title: gettext("Name"), width: 22 },
			{ title: gettext("Size"), width: 6, right: true },
			{ title: gettext("Description"), width: 40 }
		],
		count: function() { return files.length; },
		row: function(i) {
			var info = getInfo(i);
			return { cells: [info.name || files[i].name, info.size >= 0 ? sizeText(info.size) : "", info.desc] };
		},
		empty: gettext("There are no files in this directory"),
		status: function() { return format(gettext("%u files"), files.length); },
		open: function(pIndex, pWin) { showInfo(pWin); },
		commands: [
			winCmd(gettext("Info"), "I", "info", showInfo),
			winCmd(gettext("View"), "V", "view", withFile(function(pName) {
				runText(function() { bbs.list_files(dir.number, pName, FL_VIEW); }, null, true);
			})),
			winCmd(gettext("Get"), "D", "download", download, { on: canDownload }),
			winCmd(gettext("Queue"), "B", "stack", withFile(function(pName) {
				var added = false;
				runText(function() { added = bbs.batch_add_file(dir.code, pName); }, null, true);
				if (added)
					showMessage(format(gettext("%s was added to your batch download queue."), pName), "stack");
			}), { on: canDownload && typeof bbs.batch_add_file === "function" }),
			cmd(gettext("Terminal"), "T", "terminal", function() {
				shell.list_files();
				loadFiles(); // Files could have been removed or renamed
			})
		]
	});
}

function showFileDetails(pDir, pName, pInfo)
{
	var lines = [
		[gettext("File name"), pName],
		[gettext("Directory"), pDir.lib_name + " / " + pDir.name],
		[gettext("Size"), numText(pInfo.size) + " " + gettext("bytes")],
		[gettext("Cost"), pDir.is_exempt || !pInfo.cost ? gettext("Free") : numText(pInfo.cost) + " " + gettext("credits")],
		[gettext("Date"), dateText(pInfo.time)],
		[gettext("Uploaded"), dateText(pInfo.added)],
		[gettext("Uploaded by"), pInfo.anon ? gettext("Anonymous") : pInfo.from || ""],
		[gettext("Times downloaded"), numText(pInfo.times_downloaded)],
		[gettext("Description"), pInfo.desc || ""]
	];
	if (pInfo.extdesc)
	{
		var text = plainLines(pInfo.extdesc);
		lines = lines.concat([""], text);
	}
	textWindow({ title: pName, lines: lines, width: 66, labelWidth: 20 });
}

// Splits text into lines, without any color codes
function plainLines(pText)
{
	return trimTextEnd(pText.replace(/\x1b\[[0-9;?]*[@-~]/g, "").replace(/\r/g, "")).split("\n").map(function(pLine) { return plainText(pLine); });
}

// Changes to the file section. The first time, this can offer a scan for new files.
var gFileSectionEntered = false;
function enterFileSection()
{
	if (gFileSectionEntered)
		return;
	gFileSectionEntered = true;
	if (bbs.menu_exists("tmessage"))
		runText(function() { bbs.menu("tmessage", P_NOERROR); }, null, true);
	if (bbs.file_cmds > 0 || !(user.settings & USER_ASK_NSCAN) || user.new_file_time === 0)
		return;
	if (askYesNo(gettext("Search all libraries for new files?"), "newFile"))
		runText(function() { bbs.scan_dirs(FL_ULTIME, /* all: */true); });
}

function openBatch()
{
	if (!usesStockModule("batxfer", "batchxfer"))
	{
		runText(function() { bbs.batch_menu(); });
		return;
	}
	var options = moduleOptions("batchxfer");
	var queue = [];
	function readQueue(pFileName, pUpload)
	{
		var file = new File(pFileName);
		if (!file.open("r"))
			return;
		file.iniGetAllObjects().forEach(function(pItem) {
			var item = { name: pItem.name, upload: pUpload, size: 0, cost: 0, desc: pItem.desc };
			if (!pUpload && file_area.dir[pItem.dir])
			{
				var base = new FileBase(pItem.dir);
				if (base.open())
				{
					var info = base.get(pItem.name);
					base.close();
					if (info)
						item = { name: info.name, key: pItem.name, upload: false, size: info.size, cost: info.cost, desc: info.desc };
				}
			}
			queue.push(item);
		});
		file.close();
	}
	function loadQueue()
	{
		queue = [];
		readQueue(user.batch_download_list, false);
		readQueue(user.batch_upload_list, true);
	}
	loadQueue();
	listWindow({
		title: gettext("Batch Transfer"),
		icon: "page",
		action: NODE_XFER,
		columns: [
			{ title: gettext("Queue"), width: 8 },
			{ title: gettext("Name"), width: 22 },
			{ title: gettext("Size"), width: 6, right: true },
			{ title: gettext("Description"), width: 30 }
		],
		count: function() { return queue.length; },
		row: function(i) {
			return { cells: [queue[i].upload ? gettext("Upload") : gettext("Download"), queue[i].name, queue[i].upload ? "" : sizeText(queue[i].size), queue[i].desc] };
		},
		empty: gettext("There are no files in your batch queues"),
		status: function() {
			var total = 0;
			queue.forEach(function(pItem) { total += pItem.size || 0; });
			return format(gettext("%u files, %s"), queue.length, sizeText(total));
		},
		open: function() { },
		commands: [
			cmd(gettext("Download"), "D", "download", function() { bbs.batch_download(); loadQueue(); }, { on: options.download, pause: true }),
			winCmd(gettext("Upload"), "U", "upload", function() {
				if (user.security.restrictions & UREST_UPLOAD)
					showTextString(bbs.text.R_Upload);
				else
					runText(function() { bbs.batch_upload(); loadQueue(); }, null, true);
			}, { on: options.upload }),
			winCmd(gettext("Remove"), "R", "trash", function(w) {
				var item = queue[w.sel];
				if (!item)
					return;
				bbs.batch_remove(item.upload, item.key || item.name);
				loadQueue();
				w.refresh();
			}, { on: options.remove }),
			winCmd(gettext("Clear"), "C", "exit", function(w) {
				if (queue.length === 0 || !askYesNo(gettext("Remove all files from your batch queues?"), "trash", true))
					return;
				bbs.batch_clear(/* upload_queue: */true);
				bbs.batch_clear(/* upload_queue: */false);
				loadQueue();
			}, { on: options.clear })
		]
	});
}

// The temporary directory, for making and extracting archives
function openTempFiles()
{
	if (!usesStockModule("tempxfer", "tempxfer"))
	{
		runText(function() { bbs.temp_xfer(); });
		return;
	}
	if (user.security.restrictions & UREST_DOWNLOAD)
	{
		showTextString(bbs.text.R_Download);
		return;
	}
	var options = moduleOptions("tempxfer");
	var archivePath = system.temp_dir + system.qwk_id + "." + (user.temp_file_ext || "zip");
	var source = null; // The library file that was extracted: its directory code & name
	var files = [];
	function loadList()
	{
		files = directory(system.temp_dir + "*").filter(function(pPath) { return !file_isdir(pPath); });
	}
	function cleanUp()
	{
		directory(system.temp_dir + "*").forEach(function(pPath) {
			if (!file_isdir(pPath))
				file_remove(pPath);
		});
		loadList();
	}
	function hasSpace()
	{
		if (dir_freespace(system.temp_dir) >= file_area.min_diskspace)
			return true;
		log(LOG_ERR, "Disk space is low: " + system.temp_dir);
		showTextString(bbs.text.LowDiskSpace);
		return false;
	}
	function extract(pPath)
	{
		try
		{
			var count = new Archive(pPath).extract(system.temp_dir);
			loadList();
			showMessage(format(gettext("Files extracted from %s: %u"), file_getname(pPath), count), "package");
			return true;
		}
		catch (e)
		{
			log(LOG_INFO, String(e));
			showMessage(format(gettext("%s could not be extracted."), file_getname(pPath)) + "\n" + e, "warning");
			return false;
		}
	}
	function extractFromLibrary()
	{
		if (!hasSpace())
			return;
		var name = askText(gettext("Extract which file from the file libraries?"), "package", "", 64);
		if (name === null)
			return;
		if (name.indexOf("..") >= 0 || /[\/\\]/.test(name))
		{
			showTextString(bbs.text.BadFilename);
			return;
		}
		cleanUp();
		source = null;
		for (var code in file_area.dir)
		{
			if (!file_area.dir[code].can_download)
				continue;
			var base = new FileBase(code);
			if (!base.open())
				continue;
			var path = base.get(name) ? base.get_path(name) : null;
			base.close();
			if (path)
			{
				if (extract(path))
					source = { dir: code, name: name };
				return;
			}
		}
		showTextString(bbs.text.FileNotFound, "info");
	}
	function makeList(pName, pMode)
	{
		cleanUp();
		source = null;
		runText(function() { bbs.export_filelist(pName, pMode); }, null, true);
		loadList();
	}
	// Runs a function with the path of the selected file
	function withFile(pFn)
	{
		return function(pWin) {
			if (files[pWin.sel])
				pFn(files[pWin.sel], pWin);
		};
	}
	var view = withFile(function(pPath) {
		if (!showPlainFile(pPath))
			runText(function() { bbs.view_file(pPath); }, null, true);
	});
	cleanUp();
	var more = [
		winCmd(gettext("Extract from the file libraries"), "E", "searchFolder", extractFromLibrary, { on: options.extract_lib }),
		winCmd(gettext("Extract the selected archive"), "X", "package", null, { on: options.extract }),
		winCmd(gettext("Make an archive of all files"), "A", "stack", null, { on: options.create }),
		winCmd(gettext("Make a list of new files"), "N", "newFile", function() { makeList("NEWFILES.TXT", FL_ULTIME); }, { on: options.new_file_list }),
		winCmd(gettext("Make a list of all files"), "F", "list", function() { makeList("FILELIST.TXT", 0); }, { on: options.file_list })
	];
	more[1].fn = withFile(function(pPath) {
		if (hasSpace())
			extract(pPath);
	});
	more[2].fn = function() {
		if (files.length === 0 || !hasSpace())
			return;
		try
		{
			var count = new Archive(archivePath).create(files.filter(function(pPath) { return pPath !== archivePath; }));
			loadList();
			showMessage(format(gettext("Files archived into %s: %u"), file_getname(archivePath), count), "package");
		}
		catch (e)
		{
			log(LOG_INFO, String(e));
			showMessage(String(e), "warning");
		}
	};
	more = available(more);
	var isArchive = function(pPath) { return file_getname(pPath).toLowerCase() === file_getname(archivePath).toLowerCase(); };
	listWindow({
		title: gettext("Temporary Files"),
		icon: "page",
		action: NODE_XFER,
		columns: [
			{ title: gettext("Name"), width: 40 },
			{ title: gettext("Size"), width: 8, right: true },
			{ title: gettext("Date"), width: 10 }
		],
		count: function() { return files.length; },
		row: function(i) { return { cells: [file_getname(files[i]), sizeText(file_size(files[i])), dateText(file_date(files[i]))] }; },
		empty: gettext("Empty. Use Make to extract or create files."),
		open: function(pIndex, pWin) { view(pWin); },
		commands: [
			winCmd(gettext("Make"), "M", "package", function(pWin) {
				var index = listWindow({
					title: gettext("Extract or Create"),
					icon: "package",
					columns: [{ title: gettext("Command"), width: 40 }],
					count: function() { return more.length; },
					row: function(i) { return { cells: [more[i].label] }; }
				});
				if (index !== null)
					more[index].fn(pWin);
			}, { on: more.length > 0 }),
			winCmd(gettext("View"), "V", "view", view, { on: options.view }),
			winCmd(gettext("Download"), "D", "download", withFile(function(pPath) {
				if (options.download_archive_only && !isArchive(pPath))
				{
					showMessage(gettext("Only the temporary archive can be downloaded. Make an archive first."));
					return;
				}
				runText(function() {
					if (bbs.send_file(pPath, user.download_protocol) && source)
						user.downloaded_file(source.dir, source.name, file_size(pPath));
				}, null, true);
			}), { on: options.download }),
			winCmd(gettext("Remove"), "R", "trash", withFile(function(pPath, pWin) {
				file_remove(pPath);
				loadList();
				pWin.refresh();
			}), { on: options.remove })
		]
	});
	cleanUp();
}

// ---- Scan configuration ---------------------------------------------------------

// pChooseFn is an optional function for choosing the areas for new message scans, for a
// shell that has another program for that.
function openMessageScanConfig(pChooseFn)
{
	var chooseFn = (typeof pChooseFn === "function" ? pChooseFn : function() { bbs.cfg_msg_scan(SCAN_CFG_NEW); });
	var options = moduleOptions("msgscancfg");
	menuWindow({
		title: gettext("Message Scan Configuration"),
		heading: gettext("Message Scans"),
		icon: "gear",
		width: 560,
		action: NODE_DFLT,
		banner: function() { return gettext("Choose which messages the scans look for"); },
		columns: [
			[{ label: gettext("Areas"), commands: [
				cmd(gettext("New message scans"), "N", "newMail", chooseFn, { on: options.new_scan }),
				cmd(gettext("Scans for you"), "S", "toYou", function() { bbs.cfg_msg_scan(SCAN_CFG_TOYOU); }, { on: options.your_scan }),
				cmd(gettext("Set pointers"), "P", "target", function() { bbs.cfg_msg_ptrs(); }, { on: options.pointers })
			] }],
			[{ label: gettext("Pointers & areas"), commands: [
				cmd(gettext("Undo changes"), "I", "prev", function() { bbs.reinit_msg_ptrs(); }, { on: options.reinit_pointers, pause: true }),
				winCmd(gettext("Reload"), "R", "download", function() {
					bbs.reload_msg_scan();
					showMessage(gettext("Message scan configuration and pointers re-loaded."));
				}, { on: options.reload }),
				winCmd(gettext("Save"), "W", "check", function() {
					bbs.save_msg_scan();
					showMessage(gettext("Message scan configuration and pointers saved."));
				}, { on: options.save })
			] },
			{ label: gettext("Settings"), commands: [
				flagCmd(gettext("Clear screen"), "C", "settings", USER_CLRSCRN, false, { on: options.clear_screen }),
				flagCmd(gettext("Ask for new scan"), "A", "settings", USER_ASK_NSCAN, false, { on: options.new_scan_prompt }),
				flagCmd(gettext("Ask for your scan"), "Y", "settings", USER_ASK_SSCAN, false, { on: options.your_scan_prompt })
			] }]
		]
	});
}

function openFileScanConfig()
{
	var options = moduleOptions("filescancfg");
	menuWindow({
		title: gettext("File Scan Configuration"),
		heading: gettext("File Scans"),
		icon: "gear",
		width: 600,
		action: NODE_DFLT,
		banner: function() { return gettext("New files are those since ") + system.timestr(bbs.new_file_time); },
		columns: [
			[{ label: gettext("Scan"), commands: [
				cmd(gettext("New-scan date"), "P", "calendar", function() {
					var newTime = bbs.get_newscantime(bbs.new_file_time);
					if (newTime !== null)
						bbs.new_file_time = newTime;
				}, { on: options.new_scan_time }),
				winCmd(gettext("Protocol"), "Z", "download", function() { chooseProtocol(options); }, { on: options.protocol, value: protocolName })
			] }],
			[{ label: gettext("Settings"), commands: [
				flagCmd(gettext("Batch flagging"), "B", "settings", USER_BATCHFLAG, false, { on: options.batch_flagging }),
				flagCmd(gettext("Extended descriptions"), "E", "settings", USER_EXTDESC, false, { on: options.extended_desc }),
				flagCmd(gettext("Scan after messages"), "A", "settings", USER_ANFSCAN, false, { on: options.auto_file_scan })
			] }]
		]
	});
}

// ---- User settings --------------------------------------------------------------

function userPrompts()
{
	return bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
}

function protocolName()
{
	var list = file_area.protocol_list || [];
	for (var i = 0; i < list.length; ++i)
	{
		if (String(list[i].key) === String(user.download_protocol))
			return list[i].name;
	}
	return plainText(bbs.text(bbs.text.None));
}

function chooseProtocol(pOptions)
{
	runText(function() { userPrompts().get_protocol(user, pOptions); });
}

// ---- Settings modules -----------------------------------------------------------

// Synchronet's settings menus (user_settings.js, and the user_terminal.js and
// user_personal.js that it runs) are scripts that make a text menu with menubar.js.
// runMenuModule() runs such a script as it is, but with its own versions of a few
// objects, so that the menu that it makes is shown in a window. What is in the window
// is whatever the script adds to its menu, so if the script changes (or the sysop has a
// modified copy in the mods directory), then the window changes with it. The script
// also does the work when something is chosen. Its yes/no questions and numbered lists
// are shown as dialogs & list windows; anything else uses the text screen.

// Returns the path of a script in the mods or exec directory, or null if there isn't one
function scriptPath(pName, pSubDir)
{
	var name = file_getname(pName);
	if (!/\.js$/i.test(name))
		name += ".js";
	var dirs = [system.mods_dir, system.exec_dir];
	for (var i = 0; i < dirs.length; ++i)
	{
		if (dirs[i] && file_exists(dirs[i] + (pSubDir || "") + name))
			return dirs[i] + (pSubDir || "") + name;
	}
	return null;
}

function readSource(pPath)
{
	var file = new File(pPath);
	if (!pPath || !file.open("r"))
		return "";
	var source = file.read();
	file.close();
	return source || "";
}

// Whether a script makes its menu with menubar.js
function usesMenuBar(pPath)
{
	return /["'\/]menubar\.js["']/.test(readSource(pPath));
}

// Adds to an object the members of another one that a script uses, so that it can be
// used in place of the other one. The names are looked for in the script because listing
// the members of Synchronet's own objects would undo changes that were made to them.
//
// Parameters:
//  pObj: The object to add to. Members that it already has are left alone.
//  pName: The name of the global object that it is used in place of
//  pTarget: That object
//  pSource: The script's source code
//  pQuiet: The names of the functions that don't use the screen
//  pBefore: A function to call before any other function is called
function addForwards(pObj, pName, pTarget, pSource, pQuiet, pBefore)
{
	function forward(pMember)
	{
		if (pObj.hasOwnProperty(pMember))
			return;
		if (typeof pTarget[pMember] !== "function")
		{
			Object.defineProperty(pObj, pMember, {
				get: function() { return pTarget[pMember]; },
				set: function(pValue) { pTarget[pMember] = pValue; },
				enumerable: true
			});
			return;
		}
		pObj[pMember] = function() {
			if (pQuiet.indexOf(pMember) < 0)
				pBefore();
			return pTarget[pMember].apply(pTarget, arguments);
		};
		pObj[pMember].__proto__ = pTarget[pMember]; // For the numbers in bbs.text
	}
	var regex = new RegExp("\\b" + pName + "\\.(\\w+)", "g");
	var match;
	while ((match = regex.exec(pSource)) !== null)
		forward(match[1]);
}

// Gets the parts of a menu item, from its text: "[K] Label : Value"
function parseMenuItem(pItem, pKeys)
{
	var text = trimText(plainText(pItem.text).replace(/ +/g, " "));
	var item = { cmd: pItem.cmd, key: pItem.cmd, label: text, value: "", hint: trimText(plainText(pItem.hint)) };
	// The text might show another key that does the same thing. 0x80-0xA5 are accented
	// letters in CP437, so they are part of a word rather than being around a key.
	var match = /^[^A-Za-z0-9\x80-\xa5]?([^ ])[^A-Za-z0-9 \x80-\xa5] *(.*)$/.exec(text);
	if (match && pKeys.toUpperCase().indexOf(match[1].toUpperCase()) >= 0)
	{
		item.key = match[1].toUpperCase();
		item.label = match[2];
	}
	match = /^(.*?) *(?:\.\.+ ?:?|:) *(.*)$/.exec(item.label);
	if (match && match[1])
	{
		item.label = match[1];
		item.value = match[2];
	}
	item.label = item.label || item.hint || item.key;
	return item;
}

// Icons for menu items, by what is in their text. Other items have a gear.
var MENU_ITEM_ICONS = [
	[/shell/i, "computer"], [/editor|signature/i, "pencil"], [/terminal|charset|character/i, "terminal"],
	[/protocol|download/i, "download"], [/archive/i, "package"], [/language/i, "globe"], [/password|personal/i, "badge"],
	[/\bkeys?\b/i, "key"], [/mail/i, "mail"], [/colou?r/i, "picture"], [/sound/i, "bell"], [/phone/i, "phone"],
	[/chat/i, "chat"], [/name|alias|gender/i, "person"], [/location|where/i, "home"]
];
function menuItemIcon(pItem)
{
	var texts = [pItem.label, pItem.hint];
	for (var t = 0; t < texts.length; ++t)
	{
		for (var i = 0; i < MENU_ITEM_ICONS.length; ++i)
		{
			if (MENU_ITEM_ICONS[i][0].test(texts[t]))
				return MENU_ITEM_ICONS[i][1];
		}
	}
	return "gear";
}

// Functions that don't use the screen, and ones that only write to it
var QUIET_CONSOLE_FUNCTIONS = ["term_supports", "term_updated", "clear_hotspots", "clearkeybuffer", "strlen"];
var QUIET_BBS_FUNCTIONS = ["text", "load_user_text", "compare_ars", "atcode", "expand_atcodes", "log_key", "log_str", "logline",
                           "user_sync", "check_name", "check_realname", "good_password", "matchuserdata", "trashcan",
                           "get_archive_formats"];
var OUTPUT_FUNCTIONS = ["print", "putmsg", "write", "writeln", "newline", "crlf", "cond_newline", "cond_blankline", "center",
                        "mnemonics", "add_hotspot"];

// Runs a menu script with its menu in a window.
//
// Parameters:
//  pPath: The path of the script
//  pScope: An object with any variables to give to the script
//  pTitle: The window title
//  pIcon: The name of the window's icon
//  pArg: Optional argument for the script
//
// Return value: Whether the script got as far as showing its menu
function runMenuModule(pPath, pScope, pTitle, pIcon, pArg)
{
	var scope = pScope || {};
	var fakeConsole = {};
	var fakeBbs = { mods: {} };
	var items = [];        // The menu, while the script is making it
	var chosen = null;     // The last item that was chosen
	var shown = false;
	// While the desktop is shown, the script's output is held, in case it asks for
	// something that needs the text screen after it.
	var holding = true;
	var held = [];
	var echo = null;       // A key that the script will print, which should be ignored

	function heldText()
	{
		return trimText(held.map(function(pItem) {
			if (/line$|^crlf$/.test(pItem.name))
				return "\n";
			return String(pItem.args[0]).replace(/\x01./g, "").replace(/~/g, "") + (pItem.name === "writeln" ? "\n" : "");
		}).join("").replace(/\r/g, "").replace(/\n{3,}/g, "\n\n"));
	}
	// Shows any text that wasn't seen because the desktop is shown
	function showHeld()
	{
		var text = heldText();
		held = [];
		if (text)
			showMessage(text);
	}
	function useTextScreen()
	{
		if (!holding)
			return;
		holding = false;
		leaveDesktop();
		var output = held;
		held = [];
		output.forEach(function(pItem) { console[pItem.name].apply(console, pItem.args); });
	}
	function endTextScreen()
	{
		if (!holding)
			console.clear(LIGHTGRAY); // This waits for a key if there is unread text
		holding = true;
	}
	// Asks a yes/no question. Returns null if the user cancels it.
	function ask(pText, pYes)
	{
		var text = heldText();
		held = [];
		text += (text ? "\n\n" : "") + trimText(String(pText).replace(/\x01./g, "").replace(/\r/g, ""));
		var yes = cmd(gettext("Yes"), "Y", "check", null, { result: true });
		var no = cmd(gettext("No"), "N", "exit", null, { result: false });
		var answer = dialog(text + (/[?:.]$/.test(text) ? "" : "?"), "question", pYes ? [no, yes] : [yes, no]);
		console.aborted = (answer === null);
		return answer;
	}

	// ---- The script's console object ----
	OUTPUT_FUNCTIONS.forEach(function(pName) {
		fakeConsole[pName] = function(pText) {
			if (!holding)
				return console[pName].apply(console, arguments);
			if (echo !== null && pName === "print" && String(pText).toUpperCase() === echo)
				echo = null;
			else
				held.push({ name: pName, args: Array.prototype.slice.call(arguments) });
			return true;
		};
	});
	fakeConsole.clear = function() {
		if (holding)
			showHeld();
		else
			endTextScreen();
	};
	fakeConsole.pause = function() {
		if (!holding)
			return console.pause.apply(console, arguments);
		showHeld();
		return true;
	};
	fakeConsole.yesno = function(pText) {
		return holding ? ask(pText, true) === true : console.yesno.apply(console, arguments);
	};
	fakeConsole.noyes = function(pText) {
		return holding ? ask(pText, false) !== true : console.noyes.apply(console, arguments);
	};
	var choices = [];
	fakeConsole.uselect = function(pNum, pTitle, pName, pARS) {
		if (!holding)
			return console.uselect.apply(console, arguments);
		if (arguments.length > 1)
		{
			if (!pARS || bbs.compare_ars(pARS))
				choices.push({ num: pNum, title: pTitle, name: pName });
			return 0;
		}
		var list = choices;
		choices = [];
		held = [];
		if (list.length === 0)
			return -1;
		var current = 0;
		list.forEach(function(pChoice, i) {
			if (pChoice.num === pNum)
				current = i;
		});
		var index = pickWindow(list[0].title, chosen ? menuItemIcon(chosen) : pIcon, list.map(function(pChoice) { return pChoice.name; }), current);
		return index === null ? -1 : list[index].num;
	};

	// ---- The script's bbs object ----
	fakeBbs.nodesync = function() {
		if (holding)
			syncNode(bbs.node_action);
		else
			bbs.nodesync();
	};
	fakeBbs.select_shell = function(pUser) {
		if (!holding)
			return bbs.select_shell.apply(bbs, arguments);
		held = [];
		return chooseShell(pUser || user);
	};
	fakeBbs.select_editor = function(pUser) {
		if (!holding)
			return bbs.select_editor.apply(bbs, arguments);
		held = [];
		return chooseEditor(pUser || user);
	};

	// Adds what a script uses, and also what the libraries that it loads use
	var scanned = {};
	function addAllForwards(pPath)
	{
		if (!pPath || scanned[pPath])
			return;
		scanned[pPath] = true;
		var source = readSource(pPath);
		addForwards(fakeConsole, "console", console, source, QUIET_CONSOLE_FUNCTIONS, useTextScreen);
		addForwards(fakeBbs, "bbs", bbs, source, QUIET_BBS_FUNCTIONS, useTextScreen);
		var regex = /\b(?:load|require)\s*\([^"'\n]*["']([\w.\-]+\.js)["']/g;
		var match;
		while ((match = regex.exec(source)) !== null)
		{
			if (match[1] !== "menubar.js")
				addAllForwards(scriptPath(match[1], "load/") || scriptPath(match[1]));
		}
	}

	// ---- The script's menu ----
	function MenuBar()
	{
	}
	MenuBar.prototype.item = function(pCmd, pText, pHint) {
		items.push({ cmd: String(pCmd), text: pText, hint: pHint });
	};
	MenuBar.prototype.show = function() { };
	MenuBar.prototype.getkey = MenuBar.prototype.getkeys = function(pKeys) {
		var menu = items.map(function(pItem) { return parseMenuItem(pItem, pKeys); });
		items = [];
		if (menu.length === 0) // It isn't a menu that is known here
		{
			useTextScreen();
			return console.getkeys(pKeys);
		}
		shown = true;
		held = [];
		chosen = showModuleMenu(menu, chosen, scope, pTitle, pIcon);
		// The last key is the one for quitting
		var key = (chosen ? chosen.cmd : String(pKeys).slice(-1));
		echo = key.toUpperCase();
		return key;
	};

	// ---- Loading and running other scripts ----
	function moduleExec(pName)
	{
		var path = (file_exists(pName) ? pName : scriptPath(pName));
		if (!holding || !path || !usesMenuBar(path))
		{
			useTextScreen();
			return js.exec.apply(js, arguments);
		}
		var childScope = {};
		for (var i = 1; i < arguments.length; ++i)
		{
			if (typeof arguments[i] === "object" && arguments[i] !== null)
			{
				childScope = arguments[i];
				break;
			}
		}
		held = [];
		runMenuModule(path, childScope, chosen ? chosen.label : pTitle, chosen ? menuItemIcon(chosen) : pIcon);
		return 0;
	}
	scope.console = fakeConsole;
	scope.bbs = fakeBbs;
	scope.load = function() {
		scope.js.exec = moduleExec;
		var args = Array.prototype.slice.call(arguments);
		var hasScope = (typeof args[0] === "object" && args[0] !== null);
		var name = String(args[hasScope ? 1 : 0]);
		if (/(^|[\/\\])menubar\.js$/i.test(name))
			return { MenuBar: MenuBar };
		addAllForwards(file_exists(name) ? name : scriptPath(name, "load/") || scriptPath(name));
		if (hasScope)
		{
			// The library's questions are for the user, too
			args[0].console = fakeConsole;
			args[0].bbs = fakeBbs;
			return js.global.load.apply(js.global, args);
		}
		// The library is loaded in the script's scope, which gives it other arguments
		var scriptArgs = scope.argv;
		var result = js.global.load.apply(js.global, [scope].concat(args));
		Object.defineProperty(scope, "argv", { value: scriptArgs, writable: true, enumerable: true, configurable: true });
		return result;
	};
	addAllForwards(pPath);

	var error = js.exec(pPath, scope, pArg);
	if (error instanceof Error || (error && error.fileName))
		logError(error);
	if (holding)
		held = [];
	else
		endTextScreen();
	console.aborted = false;
	painted = null;
	return shown;
}

// Shows a script's menu in a window. Returns the chosen item, or null if the user
// closes the window.
//
// Parameters:
//  pItems: The menu's items, from parseMenuItem()
//  pChosen: The item to select at first, or null
//  pScope: The script's scope. If it has an 'info' object with the flag for an item
//          (as user_settings.js does), then the item is a check box, which is changed
//          without leaving the window.
//  pTitle, pIcon: The window's title and icon
function showModuleMenu(pItems, pChosen, pScope, pTitle, pIcon)
{
	var who = pScope.thisuser || pScope.user || user;
	var values = [];
	var checks = [];
	var focusKey = null;
	pItems.forEach(function(pItem) {
		var info = (pScope.info && pScope.info[pItem.cmd]) || {};
		if (pChosen && pChosen.cmd === pItem.cmd)
			focusKey = pItem.key;
		if (typeof info.flag === "number" && info.flag)
		{
			checks.push(checkCmd(pItem.label, pItem.key,
				function() { return Boolean(who.settings & info.flag) !== Boolean(info.inverted); },
				function() { who.settings ^= info.flag; }, { hint: pItem.hint }));
			return;
		}
		values.push(winCmd(pItem.label, pItem.key, menuItemIcon(pItem), function(pWin) { pWin.close(pItem); },
		                   { value: function() { return pItem.value; }, hint: pItem.hint }));
	});

	var ROWS = 9; // As many as fit in a column
	var all = values.concat(checks);
	if (all.length > ROWS * 2)
	{
		var index = pickWindow(pTitle, pIcon, pItems.map(function(pItem) { return pItem.label + (pItem.value ? ": " + pItem.value : ""); }),
		                       pChosen ? pItems.map(function(pItem) { return pItem.cmd; }).indexOf(pChosen.cmd) : 0);
		return index === null ? null : pItems[index];
	}
	var groups;
	if (checks.length > 0 && values.length > 0 && Math.max(checks.length, values.length) <= ROWS)
		groups = [{ label: gettext("Preferences"), commands: values }, { label: gettext("Options"), commands: checks }];
	else if (all.length <= 6)
		groups = [{ label: pTitle, commands: all }];
	else
	{
		var half = Math.ceil(all.length / 2);
		groups = [{ label: pTitle, commands: all.slice(0, half) }, { label: gettext("More"), commands: all.slice(half) }];
	}
	return menuWindow({
		title: pTitle,
		icon: pIcon,
		width: (groups.length > 1 ? 624 : 480),
		action: NODE_DFLT,
		heading: pTitle,
		banner: function() { return format("%s #%u", who.alias, who.number); },
		focusKey: focusKey,
		columns: groups.map(function(pGroup) { return [pGroup]; })
	});
}

// Lets the user choose a command shell. Returns whether one was chosen.
function chooseShell(pUser)
{
	var shells = system.shell_list.filter(function(pShell) { return pUser.number !== user.number || user.compare_ars(pShell.ars); });
	var codes = shells.map(function(pShell) { return pShell.code.toLowerCase(); });
	var index = pickWindow(gettext("Command Shell"), "computer", shells.map(function(pShell) { return pShell.name; }),
	                       codes.indexOf(pUser.command_shell.toLowerCase()));
	if (index === null)
		return false;
	pUser.command_shell = shells[index].code;
	return true;
}

// Lets the user choose a message editor. Returns false if there aren't any.
function chooseEditor(pUser)
{
	var codes = [];
	var names = [];
	for (var code in xtrn_area.editor)
	{
		if (pUser.compare_ars(xtrn_area.editor[code].ars))
		{
			codes.push(code);
			names.push(xtrn_area.editor[code].name);
		}
	}
	if (codes.length === 0)
		return false;
	var index = pickWindow(gettext("Message Editor"), "pencil", names, codes.indexOf(String(pUser.editor).toLowerCase()));
	if (index !== null)
		pUser.editor = codes[index];
	return true;
}

function openSettings()
{
	var path = null;
	if (usesStockModule("usercfg", "user_settings") && system.shell_list)
		path = scriptPath("user_settings.js");
	if (path === null || !usesMenuBar(path) || !runMenuModule(path, {}, gettext("Settings"), "gear", user.number))
		runText(function() { bbs.user_config(); });
	// The module uses its own User object, so read what it changed
	user.cached = false;
	bbs.user_sync();
	leaveIfShellChanged();
}

var gInitialShell = user.command_shell;
// Synchronet runs the user's shell again after this one exits. That is needed if the
// user chose another shell, or can't see this one any more.
function leaveIfShellChanged()
{
	if (console.term_supports(USER_RIP) && user.command_shell === gInitialShell)
		return;
	leaveDesktop();
	exit(0);
}

// ---- Users ----------------------------------------------------------------------

// Shows the nodes and web users.
//
// Parameters:
//  pAll: Whether to include nodes that aren't in use
function openNodeList(pAll)
{
	if (!usesStockModule(pAll ? "nodelist" : "whosonline", "nodelist", /* built-in: */true))
	{
		runText(function() {
			if (pAll)
				bbs.list_nodes();
			else
				bbs.whos_online();
		}, null, true);
		return;
	}
	var presence = bbs.mods.presence_lib || (bbs.mods.presence_lib = load({}, "presence_lib.js"));
	var options = load({}, "nodelist_options.js");
	var list = [];
	function loadList()
	{
		list = [];
		for (var i = 0; i < system.nodes; ++i)
		{
			var node = (typeof system.get_node === "function" ? system.get_node(i + 1) : system.node_list[i]);
			var inUse = (node.status === NODE_INUSE || (user.is_sysop && node.status === NODE_QUIET));
			if (pAll || inUse)
				list.push({ num: i + 1, text: presence.node_status(node, user.is_sysop, options, i), inUse: inUse });
		}
		if (options.include_web_users !== false)
		{
			presence.web_users(options.web_inactivity).forEach(function(pUser) {
				list.push({ num: "", text: presence.web_user_status(pUser, options.web_browsing, options), inUse: true });
			});
		}
	}
	loadList();
	listWindow({
		title: pAll ? gettext("Node Activity") : gettext("Who's Online"),
		icon: "person",
		columns: [{ title: gettext("Node"), width: 4, right: true }, { title: gettext("Activity"), width: 66 }],
		count: function() { return list.length; },
		row: function(i) { return { cells: [list[i].num, trimText(plainText(list[i].text))], dim: !list[i].inUse, bold: list[i].num === bbs.node_num }; },
		open: function() { },
		commands: [
			winCmd(gettext("Refresh"), "R", "clockPage", function(w) { loadList(); w.refresh(); }),
			cmd(gettext("Message"), "M", "quote", function() { bbs.private_message(); }),
			cmd(gettext("Chat"), "C", "chat", function() { bbs.private_chat(); }, { on: !(user.security.restrictions & UREST_CHAT) })
		]
	});
}

function openUserLists()
{
	menuWindow({
		title: gettext("User Lists"),
		icon: "people",
		width: 460,
		banner: function() { return format(gettext("%s users on %s"), numText(system.stats.total_users), system.name); },
		columns: [[{ label: gettext("List"), commands: [
			cmd(gettext("Logons today"), "L", "phone", function() { bbs.list_logons(); }, { pause: true }),
			cmd(gettext("Logons yesterday"), "Y", "calendar", function() { bbs.exec("?logonlist -y"); }, { pause: true }),
			cmd(gettext("Users of this message area"), "S", "mail", function() { bbs.list_users(UL_SUB); }, { pause: true }),
			cmd(gettext("All users"), "A", "people", function() { bbs.list_users(UL_ALL); }, { pause: true })
		] }]]
	});
}

// ---- Information ----------------------------------------------------------------

function openInfo()
{
	var options = moduleOptions("shell");
	menuWindow({
		title: gettext("Information"),
		icon: "info",
		banner: function() { return system.name; },
		columns: [
			[{ label: gettext("About you"), commands: [
				winCmd(gettext("Your statistics"), "Y", "chart", showUserInfo, { on: options.main_info_user }),
				winCmd(gettext("This message area"), "S", "mail", showSubInfo, { on: options.main_info_subs })
			] }],
			[{ label: gettext("About this BBS"), commands: [
				winCmd(gettext("System"), "I", "home", showSystemInfo, { on: options.main_info_system }),
				winCmd(gettext("Version"), "V", "computer", showVersion, { on: options.main_info_version })
			] }]
		]
	});
}

function openFileInfo()
{
	var options = moduleOptions("shell");
	menuWindow({
		title: gettext("File Information"),
		icon: "info",
		width: 560,
		banner: function() { return dirLabel(); },
		columns: [
			[{ label: gettext("Files"), commands: [
				winCmd(gettext("This directory"), "D", "folder", showDirInfo, { on: options.file_info_dirs }),
				cmd(gettext("Users with access"), "U", "people", function() { bbs.list_users(UL_DIR); }, { on: options.file_info_users, pause: true }),
				cmd(gettext("Transfer policy"), "T", "book", function() { bbs.xfer_policy(); }, { on: options.file_info_policy, pause: true })
			] }],
			[{ label: gettext("General"), commands: [
				winCmd(gettext("Your statistics"), "Y", "chart", showUserInfo, { on: options.file_info_user }),
				winCmd(gettext("Version"), "V", "computer", showVersion, { on: options.file_info_version })
			] }]
		]
	});
}

// Shows a table of labels & values
function showFacts(pTitle, pFacts, pFullText)
{
	textWindow({
		title: pTitle,
		width: 66,
		labelWidth: 24,
		lines: pFacts,
		commands: pFullText ? [cmd(gettext("More"), "M", "terminal", pFullText, { pause: true })] : []
	});
}

function showUserInfo()
{
	var stats = user.stats;
	var limits = user.limits;
	var security = user.security;
	showFacts(gettext("Your Statistics"), [
		[gettext("Name"), format("%s #%u", user.alias, user.number)],
		[gettext("Security level"), security.level],
		[gettext("Expiration"), security.expiration_date > 0 ? dateText(security.expiration_date) : gettext("Never")],
		[gettext("First call"), dateText(stats.firston_date)],
		[gettext("Last call"), system.timestr(stats.laston_date)],
		[gettext("Calls"), format(gettext("%s (%s today, %s allowed)"), numText(stats.total_logons), numText(stats.logons_today), numText(limits.logons_per_day))],
		[gettext("Time online"), format(gettext("%s (%s today, %s allowed)"), minutesText(stats.total_timeon), minutesText(stats.timeon_today), minutesText(limits.time_per_day))],
		[gettext("Minutes in the bank"), numText(security.minutes)],
		"",
		[gettext("Messages posted"), format(gettext("%s (%s today)"), numText(stats.total_posts), numText(stats.posts_today))],
		[gettext("E-mail sent"), format(gettext("%s (%s today)"), numText(stats.total_emails), numText(stats.email_today))],
		[gettext("Feedback sent"), numText(stats.total_feedbacks)],
		[gettext("E-mail waiting"), format(gettext("%s (%s unread)"), numText(stats.mail_waiting), numText(stats.unread_mail_waiting))],
		"",
		[gettext("Files uploaded"), format("%s (%s)", numText(stats.files_uploaded), sizeText(stats.bytes_uploaded))],
		[gettext("Files downloaded"), format("%s (%s)", numText(stats.files_downloaded), sizeText(stats.bytes_downloaded))],
		[gettext("Credits"), format(gettext("%s (%s free, %s free per day)"), numText(security.credits), numText(security.free_credits), numText(limits.free_credits_per_day))]
	], function() { bbs.user_info(); });
}

function showSystemInfo()
{
	var stats = system.stats;
	showFacts(system.name, [
		[gettext("Sysop"), system.operator],
		[gettext("Location"), system.location],
		[gettext("Internet address"), system.inet_addr],
		[gettext("QWK ID"), system.qwk_id],
		[gettext("Running since"), system.timestr(system.uptime)],
		[gettext("Nodes"), system.nodes],
		"",
		[gettext("Users"), format(gettext("%s (%s new today)"), numText(stats.total_users), numText(stats.new_users_today))],
		[gettext("Calls"), format(gettext("%s (%s today)"), numText(stats.total_logons), numText(stats.logons_today))],
		[gettext("Time online today"), minutesText(stats.timeon_today)],
		[gettext("Messages"), format(gettext("%s (%s today)"), numText(stats.total_messages), numText(stats.messages_posted_today))],
		[gettext("E-mail"), format(gettext("%s (%s today)"), numText(stats.total_email), numText(stats.email_sent_today))],
		[gettext("Files"), format(gettext("%s (%s uploaded today)"), numText(stats.total_files), numText(stats.files_uploaded_today))],
		[gettext("Downloads today"), numText(stats.files_downloaded_today)]
	], function() { bbs.sys_info(); });
}

function showVersion()
{
	showFacts(gettext("Version"), [
		[gettext("BBS software"), system.version_notice],
		[gettext("Revision"), system.full_version],
		[gettext("Operating system"), system.os_version],
		[gettext("JavaScript"), system.js_version],
		[gettext("Message base"), system.msgbase_lib],
		[gettext("Sockets"), system.socket_lib],
		[gettext("Compiled with"), system.compiled_with],
		"",
		system.copyright
	], function() { bbs.ver(); });
}

function showSubInfo()
{
	var group = msg_area.grp_list[bbs.curgrp];
	var sub = (group ? group.sub_list[bbs.cursub] : null);
	if (!sub)
	{
		showMessage(gettext("No message areas are available."));
		return;
	}
	showFacts(sub.name, [
		[gettext("Group"), group.description],
		[gettext("Description"), sub.description],
		[gettext("Internal code"), sub.code],
		[gettext("Newsgroup"), sub.newsgroup],
		[gettext("QWK conference"), format("%s (%s)", sub.qwk_name, sub.qwk_conf)],
		"",
		[gettext("Messages"), numText(sub.posts)],
		[gettext("Your last read message"), numText(sub.last_read)],
		[gettext("Maximum messages"), sub.max_msgs > 0 ? numText(sub.max_msgs) : gettext("Unlimited")],
		[gettext("Maximum age"), sub.max_age > 0 ? format(gettext("%u days"), sub.max_age) : gettext("Unlimited")],
		"",
		[gettext("You can post here"), yesNo(sub.can_post)],
		[gettext("Your posts are moderated"), yesNo(sub.is_moderated)],
		[gettext("You are an operator"), yesNo(sub.is_operator)]
	], function() { bbs.sub_info(); });
}

function showDirInfo()
{
	var dir = currentDir();
	if (dir === null)
	{
		showMessage(gettext("No file areas are available."));
		return;
	}
	showFacts(dir.name, [
		[gettext("Library"), dir.lib_name],
		[gettext("Description"), dir.description],
		[gettext("Internal code"), dir.code],
		"",
		[gettext("Files"), numText(dir.files)],
		[gettext("Maximum files"), dir.max_files > 0 ? numText(dir.max_files) : gettext("Unlimited")],
		[gettext("Maximum age"), dir.max_age > 0 ? format(gettext("%u days"), dir.max_age) : gettext("Unlimited")],
		[gettext("Allowed file types"), dir.extensions || gettext("Any")],
		[gettext("Credit for uploads"), dir.upload_credit_pct + "%"],
		[gettext("Credit for downloads"), dir.download_credit_pct + "%"],
		"",
		[gettext("You can upload here"), yesNo(dir.can_upload)],
		[gettext("You can download here"), yesNo(dir.can_download)],
		[gettext("Downloads are free"), yesNo(dir.is_exempt)],
		[gettext("You are an operator"), yesNo(dir.is_operator)]
	], function() { bbs.dir_info(); });
}

// ---- Sysop & string commands ----------------------------------------------------

var gLastStringCmd = "";
function runStringCmd(pCommand)
{
	var command = (pCommand === "!" ? gLastStringCmd : pCommand);
	gLastStringCmd = command;
	runText(function() { load({}, "str_cmds.js", command); }, null, true);
}

function askStringCmd()
{
	var command = askText(gettext("Command (HELP for a list, or ! to repeat the last one)") + ":", "terminal", "", 100);
	if (command !== null)
		runStringCmd(command);
}

function openSysopMenu(pForFiles)
{
	// Users with some of the exemptions can use this menu without being a sysop
	if (!user.is_sysop)
	{
		runText(function() { bbs.menu(pForFiles ? "sysxfer" : "sysmain"); }, null, true);
		return;
	}
	function stringCmd(pLabel, pKey, pIcon, pCommand)
	{
		return winCmd(pLabel, pKey, pIcon, function() { runStringCmd(pCommand); });
	}
	var all = [
		winCmd(gettext("Other command"), ";", "terminal", askStringCmd),
		cmd(gettext("List commands"), "?", "list", function() { bbs.menu(pForFiles ? "sysxfer" : "sysmain"); }, { pause: true })
	];
	var columns;
	if (pForFiles)
	{
		columns = [
			[{ label: gettext("Files"), commands: [
				stringCmd(gettext("Add files on disk"), "U", "upload", "UPLOAD"),
				stringCmd(gettext("Directory listing"), "D", "folder", "DIR"),
				stringCmd(gettext("Offline files"), "F", "trash", "OFFLINE")
			] }],
			[{ label: gettext("Old files"), commands: [
				stringCmd(gettext("Not downloaded"), "O", "clockPage", "OLD"),
				stringCmd(gettext("Uploaded before"), "L", "calendar", "OLDUL")
			] }, { label: gettext("Commands"), commands: all }]
		];
	}
	else
	{
		columns = [
			[{ label: gettext("View"), commands: [
				stringCmd(gettext("Error log"), "E", "warning", "ERR"),
				stringCmd(gettext("Today's log"), "L", "book", "LOG"),
				stringCmd(gettext("Yesterday's log"), "Y", "calendar", "YLOG"),
				stringCmd(gettext("Guru log"), "G", "guru", "GURU"),
				stringCmd(gettext("System statistics"), "S", "chart", "SS"),
				stringCmd(gettext("Statistics log"), "T", "clockPage", "SLOG")
			] }],
			[{ label: gettext("Manage"), commands: [
				stringCmd(gettext("Edit users"), "U", "people", "UEDIT"),
				stringCmd(gettext("All e-mail"), "M", "mail", "MAIL"),
				stringCmd(gettext("Bulk e-mail"), "B", "inbox", "BULKMAIL"),
				checkCmd(gettext("Available to chat"), "A", function() { return system.operator_available; },
				         function() { system.operator_available = !system.operator_available; })
			] }, { label: gettext("Commands"), commands: all }]
		];
	}
	menuWindow({
		title: pForFiles ? gettext("Sysop File Commands") : gettext("Sysop Commands"),
		icon: "key",
		action: NODE_SYSP,
		columns: columns
	});
}

// ---- Logging off ----------------------------------------------------------------

function logOff(pFast)
{
	// With files in the queue, there are more questions to ask
	if (pFast || bbs.batch_dnload_total > 0)
	{
		runText(function() { shell.logoff(pFast); });
		return;
	}
	if (!askYesNo(format(gettext("Log off of %s?"), system.name), "exit"))
		return;
	runText(function() { bbs.logoff(/* prompt: */false); });
}

// ---- Main window ----------------------------------------------------------------

// The main window has a tab for each part of the default shell's main menu, and one
// for its file transfer menu. As with the default shell, all of the main menu's keys
// can be used from either of its tabs.
var TAB_MAIN = 0;
var TAB_MESSAGES = 1;
var TAB_FILES = 2;
var TAB_STRIP_H = 24;
var TAB_W = 130;
var BANNER_H = 40;

function heading(pText)
{
	return "\r\n\x01c\x01h" + pText + "\r\n";
}

var gMain = new Win(system.name, 3, 2, 635, 345);
gMain.canClose = false;
gMain.tab = TAB_MAIN;
gMain.panel = { x0: gMain.x0 + 6, y0: gMain.y0 + 26, x1: gMain.x1 - 6, y1: 310 };

gMain.tabs = [
	{
		label: gettext("Main"), icon: "home", columns: 3, action: NODE_MAIN,
		banner: function() { return format(gettext("Hello, %s. Where would you like to go?"), user.alias); },
		commands: [
			winCmd(function() {
				var unread = user.stats.unread_mail_waiting;
				return gettext("E-mail") + (unread > 0 ? " (" + unread + ")" : "");
			}, "E", "mail", openEmail),
			winCmd(gettext("Files"), "T", "folder", function() { showTab(TAB_FILES); }),
			winCmd(gettext("Programs"), "X", "joystick", openPrograms),
			winCmd(gettext("Text files"), "G", "page", openTextFiles),
			winCmd(gettext("QWK packets"), "Q", "package", openQWK),
			winCmd(gettext("Information"), "I", "info", openInfo),
			winCmd(gettext("User lists"), "U", "people", openUserLists),
			winCmd(gettext("Node list"), "/L", "nodes", function() { openNodeList(true); }),
			cmd(gettext("Time bank"), "M", "hourglass", function() { bbs.time_bank(); }, { pause: true }),
			winCmd(gettext("Settings"), "D", "gear", openSettings),
			winCmd(gettext("Scan config"), "&", "newMail", openMessageScanConfig),
			cmd(gettext("Your avatar"), "/A", "face", function() { runScript("avatar_chooser.js"); }, { ars: "ANSI and not GUEST" }),
			winCmd(gettext("Sysop"), "!", "key", function() { openSysopMenu(false); }, { ars: "SYSOP or EXEMPT Q or I or N" })
		],
		// These commands don't have a button
		hidden: [
			cmd("", "/U", null, function() { bbs.list_users(UL_ALL); }, { pause: true })
		]
	},
	{
		label: gettext("Messages"), icon: "mail", columns: 4, action: NODE_MAIN,
		area: subLabel,
		commands: [
			cmd(gettext("Read"), "R", "book", function() { bbs.scan_msgs(); }),
			cmd(gettext("List"), "L", "list", function() { bbs.list_msgs(); }),
			cmd(gettext("Post"), "P", "pencil", function() { bbs.post_msg(); }),
			winCmd(gettext("Jump to area"), "J", "jump", jumpToSub),
			cmd(gettext("New scan"), "N", "newMail", function() { bbs.scan_subs(SCAN_NEW); }, { msg: heading(gettext("New Message Scan")) }),
			cmd(gettext("Continuous"), "Z", "download", function() { bbs.scan_subs(SCAN_NEW | SCAN_CONT); }, { msg: heading(gettext("Continuous New Message Scan")) }),
			cmd(gettext("Browse new"), "B", "view", function() { bbs.scan_subs(SCAN_BACK); }, { msg: heading(gettext("Browse/New Message Scan")) }),
			winCmd(gettext("List areas"), "*", "folder", function() { pickSub(bbs.curgrp); }),
			cmd(gettext("New: all"), "/N", "newMail", function() { bbs.scan_subs(SCAN_NEW, /* all: */true); }),
			cmd(gettext("Contin.: all"), "/Z", "download", function() { bbs.scan_subs(SCAN_NEW | SCAN_CONT, /* all: */true); }),
			cmd(gettext("Auto-message"), "A", "note", function() { bbs.auto_msg(); }),
			winCmd(gettext("List groups"), "/*", "tree", function() {
				var group = pickGroup();
				if (group !== null)
					bbs.curgrp = group;
			}),
			cmd(gettext("Scan for you"), "S", "toYou", function() { bbs.scan_subs(SCAN_TOYOU); }, { msg: heading(gettext("Scan for Messages Posted to You")) }),
			cmd(gettext("Find text"), "F", "search", function() { bbs.scan_subs(SCAN_FIND); }, { msg: heading(gettext("Find Text in Messages")) }),
			cmd(gettext("Post a poll"), "/P", "chart", function() { runScript("postpoll.js"); }),
			winCmd(gettext("Go to area"), "#", "target", function() { goToSub(); }),
			cmd(gettext("For you: all"), "/S", "toYou", function() { bbs.scan_subs(SCAN_TOYOU, /* all: */true); }),
			cmd(gettext("Find: all"), "/F", "search", function() { bbs.scan_subs(SCAN_FIND, /* all: */true); }),
			cmd(gettext("Post a meme"), "/M", "picture", function() { runScript("postmeme.js"); }),
			winCmd(gettext("Go to group"), "/#", "target", function() { goToGroup(); }),
			cmd(gettext("View polls"), "V", "ballot", function() { runScript("scanpolls.js"); }),
			cmd(gettext("Polls: all"), "/V", "ballot", function() { runScript("scanpolls.js", ["all"]); }),
			winCmd(gettext("E-mail"), "E", "mail", openEmail),
			winCmd(gettext("Scan config"), "&", "gear", openMessageScanConfig),
			winCmd(gettext("Prev area"), "{", "prev", function() { changeArea("sub_down"); }),
			winCmd(gettext("Next area"), "}", "next", function() { changeArea("sub_up"); }),
			winCmd(gettext("Prev group"), "[", "prevGroup", function() { changeArea("grp_down"); }),
			winCmd(gettext("Next group"), "]", "nextGroup", function() { changeArea("grp_up"); })
		],
		hidden: []
	},
	{
		label: gettext("Files"), icon: "folder", columns: 4, action: NODE_XFER,
		area: dirLabel,
		commands: [
			winCmd(gettext("List files"), "L", "list", openFileList),
			cmd(gettext("Download"), "D", "download", function() { shell.download_files(); }, { ars: "REST NOT D", msg: heading(gettext("Download File(s)")) }),
			cmd(gettext("Upload"), "U", "upload", function() { shell.upload_file(); }, { msg: heading(gettext("Upload File")) }),
			winCmd(gettext("Jump to area"), "J", "jump", jumpToDir),
			cmd(gettext("New files"), "N", "newFile", function() { bbs.scan_dirs(FL_ULTIME); }, { msg: heading(gettext("New File Scan")) }),
			cmd(gettext("View file"), "V", "view", function() { shell.view_files(); }, { msg: heading(gettext("View File(s)")) }),
			winCmd(gettext("Batch"), "B", "stack", openBatch),
			winCmd(gettext("List dirs"), "*", "folder", function() { pickDir(bbs.curlib); }),
			cmd(gettext("New: all"), "/N", "newFile", function() { bbs.scan_dirs(FL_ULTIME, /* all: */true); }),
			cmd(gettext("Extended info"), "E", "indexed", function() { shell.view_file_info(FI_INFO); }, { msg: heading(gettext("List Extended File Information")) }),
			winCmd(gettext("Temp files"), "T", "clockPage", openTempFiles),
			winCmd(gettext("List libs"), "/*", "drives", function() {
				var library = pickLibrary();
				if (library !== null)
					bbs.curlib = library;
			}),
			cmd(gettext("Search names"), "S", "find", function() { bbs.scan_dirs(FL_NO_HDR); }, { msg: heading(gettext("Search for Filename(s)")) }),
			cmd(gettext("Find text"), "F", "search", function() { bbs.scan_dirs(FL_FINDDESC); }, { msg: heading(gettext("Find Text in File Descriptions (no wildcards)")) }),
			cmd(gettext("From a user"), "/D", "fromYou", function() { shell.download_user_files(); }, { ars: "REST NOT D", msg: heading(gettext("Download File(s) from User(s)")) }),
			winCmd(gettext("Go to dir"), "#", "target", function() { goToDir(); }),
			cmd(gettext("Names: all"), "/S", "searchFolder", function() { bbs.scan_dirs(FL_NO_HDR, /* all: */true); }),
			cmd(gettext("Find: all"), "/F", "searchFolder", function() { bbs.scan_dirs(FL_FINDDESC, /* all: */true); }),
			cmd(gettext("To a user"), "/U", "toYou", function() { shell.upload_user_file(); }, { msg: heading(gettext("Upload File to User")) }),
			winCmd(gettext("Go to lib"), "/#", "target", function() { goToLibrary(); }),
			winCmd(gettext("File info"), "I", "info", openFileInfo),
			winCmd(gettext("Scan config"), "&", "gear", openFileScanConfig),
			cmd(gettext("To the sysop"), "Z", "upload", function() { shell.upload_sysop_file(); }, { msg: heading(gettext("Upload File to Sysop")) }),
			cmd(gettext("Remove/edit"), "R", "trash", function() { shell.view_file_info(FI_REMOVE); }, { msg: heading(gettext("Remove/Edit File(s)")) }),
			winCmd(gettext("Prev dir"), "{", "prev", function() { changeArea("dir_down"); }),
			winCmd(gettext("Next dir"), "}", "next", function() { changeArea("dir_up"); }),
			winCmd(gettext("Prev library"), "[", "prevGroup", function() { changeArea("lib_down"); }),
			winCmd(gettext("Next library"), "]", "nextGroup", function() { changeArea("lib_up"); }),
			winCmd(gettext("Main menu"), "Q", "home", function() { showTab(TAB_MAIN); }),
			winCmd(gettext("Node list"), "/L", "nodes", function() { openNodeList(true); }),
			winCmd(gettext("Sysop"), "!", "key", function() { openSysopMenu(true); }, { ars: "SYSOP" })
		],
		hidden: []
	}
];

// The commands below the tabs, which are in both of the default shell's menus
gMain.globalCommands = [
	winCmd(gettext("Chat"), "C", "chat", openChat),
	winCmd(gettext("Online"), "W", "people", function() { openNodeList(false); }),
	winCmd(gettext("Command"), ";", "terminal", askStringCmd),
	winCmd(gettext("Help"), "?", "question", showHelp),
	winCmd(gettext("Log off"), "O", "exit", function() { logOff(false); }),
	winCmd(gettext("Fast"), "/O", "power", function() { logOff(true); })
];

// Goes to the next or previous area, with one of the functions in shell_lib.js
function changeArea(pFunction)
{
	var isFiles = /^(dir|lib)/.test(pFunction);
	if ((isFiles ? file_area.lib_list : msg_area.grp_list).length === 0)
		return;
	shell[pFunction]();
	if (painted === gMain && gMain.tabs[gMain.tab].area)
	{
		var pen = new BeOSPen();
		gMain.drawArea(pen);
		sendRIP(pen.rip);
	}
}

function showTab(pTab)
{
	if (pTab === gMain.tab)
		return;
	gMain.tabs[gMain.tab].focus = gMain.focus;
	gMain.tab = pTab;
	gMain.layOut();
	if (painted === gMain)
		gMain.paintTab();
	if (pTab === TAB_FILES)
		enterFileSection();
}

// Makes the buttons for the current tab
gMain.layOut = function()
{
	var tab = this.tabs[this.tab];
	var commands = available(tab.commands);
	var panel = this.panel;
	var firstY = panel.y0 + TAB_STRIP_H + GAP;
	tab.contentY = firstY;
	tab.contentX = panel.x0 + 4;
	var width = Math.floor((panel.x1 - panel.x0 - 7 - GAP * (tab.columns - 1)) / tab.columns);
	tab.contentX1 = tab.contentX + tab.columns * (width + GAP) - GAP - 1;
	var height = 26;
	if (tab.banner)
	{
		firstY += BANNER_H + GAP;
		height = 38;
	}
	else
		firstY += 19;
	this.buttons = [];
	for (var i = 0; i < commands.length; ++i)
	{
		this.addButton(commands[i], tab.contentX + (i % tab.columns) * (width + GAP),
		               firstY + Math.floor(i / tab.columns) * (height + GAP), width, height);
	}
	this.numTabButtons = commands.length;
	var globals = available(this.globalCommands);
	var x = panel.x0 + 1;
	var extra = Math.floor((panel.x1 - panel.x0 - rowWidth(globals)) / globals.length);
	for (var i = 0; i < globals.length; ++i)
	{
		var buttonW = commandWidth(globals[i]) + extra;
		this.addButton(globals[i], x, 313, buttonW, 26);
		x += buttonW + GAP;
	}
	this.focus = Math.min(tab.focus || 0, this.buttons.length - 1);
	this.action = tab.action;
};

// Draws the current message or file area
gMain.drawArea = function(pPen)
{
	var tab = this.tabs[this.tab];
	beosField(pPen, tab.contentX, tab.contentY, tab.contentX1, tab.contentY + 15);
	beosIcon(pPen, tab.icon, tab.contentX + 4, tab.contentY + 1, 14);
	pPen.text(BEOS_BLACK, tab.contentX + 23, tab.contentY + 5, plainText(tab.area(), 72));
};

gMain.drawPanel = function(pPen)
{
	var win = this;
	var tab = this.tabs[this.tab];
	var panel = this.panel;
	beosTabPanel(pPen, panel.x0, panel.y0, panel.x1, panel.y1, TAB_STRIP_H, this.tabs.map(function(pTab) {
		return { label: pTab.label, icon: pTab.icon, width: TAB_W };
	}), this.tab);
	if (tab.banner)
		beosBanner(pPen, tab.contentX, tab.contentY, tab.contentX1, tab.contentY + BANNER_H - 1, tab.icon, plainText(system.name, 34), plainText(tab.banner(), 68));
	else
		this.drawArea(pPen);
	drawButtons(pPen, this.buttons.slice(0, this.numTabButtons), this.focus);
	this.tabs.forEach(function(pTab, pIndex) {
		win.addRegion(panel.x0 + pIndex * TAB_W, panel.y0, panel.x0 + (pIndex + 1) * TAB_W - 1, panel.y0 + TAB_STRIP_H - 1,
		              function() { showTab(pIndex); });
	});
};

gMain.paint = function()
{
	var pen = this.beginPaint();
	beosWindow(pen, this.x0, this.y0, this.x1, this.y1, TAB_H, this.title.substr(0, 38));
	drawDeskbar(pen);
	this.drawPanel(pen);
	drawButtons(pen, this.buttons.slice(this.numTabButtons), this.focus - this.numTabButtons);
	this.endPaint(pen);
};

// Draws only what changes when another tab is chosen
gMain.paintTab = function()
{
	var pen = new BeOSPen();
	this.regions = [];
	drawDeskbar(pen);
	this.drawPanel(pen);
	drawButtons(pen, this.buttons.slice(this.numTabButtons), this.focus - this.numTabButtons);
	this.endPaint(pen);
};

// Runs a command that isn't on the current tab
gMain.runHidden = function(pKey)
{
	var tabs = (this.tab === TAB_FILES ? [TAB_FILES] : [TAB_MAIN, TAB_MESSAGES]);
	for (var t = 0; t < tabs.length; ++t)
	{
		var tab = this.tabs[tabs[t]];
		var commands = available(tab.commands.concat(tab.hidden));
		for (var i = 0; i < commands.length; ++i)
		{
			if (commands[i].key.toUpperCase() === pKey.toUpperCase())
			{
				this.activate({ cmd: commands[i] });
				return true;
			}
		}
	}
	return false;
};

gMain.activate = function(pButton)
{
	if (this.tab === TAB_FILES)
		++bbs.file_cmds;
	else
		++bbs.main_cmds;
	if (pButton.cmd.key)
		bbs.log_key(pButton.cmd.key, /* comma: */true);
	Win.prototype.activate.call(this, pButton);
};

// Other keys for the next & previous areas, as in the default shell
var AREA_KEYS = { ">": "}", ")": "}", "+": "}", "=": "}", "<": "{", "(": "{", "-": "{" };

gMain.onKey = function(pKey)
{
	if (pKey === "\t")
	{
		showTab((this.tab + 1) % this.tabs.length);
		return true;
	}
	if (AREA_KEYS[pKey])
	{
		this.runHidden(AREA_KEYS[pKey]);
		return true;
	}
	var isFiles = (this.tab === TAB_FILES);
	if (/^[1-9]$/.test(pKey))
	{
		(isFiles ? goToDir : goToSub)(pKey);
		painted = null;
		return true;
	}
	if (/^\/[1-9]$/.test(pKey))
	{
		(isFiles ? goToLibrary : goToGroup)(pKey.charAt(1));
		painted = null;
		return true;
	}
	return (pKey > " " && this.findKey(pKey) < 0 && this.runHidden(pKey));
};

function showHelp()
{
	openHelp(gMain.tabs);
}

// Shows the help window.
//
// Parameters:
//  pSections: An array of objects with a 'label' and an array of 'commands'
function openHelp(pSections)
{
	var lines = [
		gettext("Click on a button, or press the key that is shown on it."),
		"",
		[gettext("Arrow keys"), gettext("Move between buttons, or up and down in a list")],
		[gettext("Enter"), gettext("Use the button or list item that is highlighted")],
		[gettext("Tab"), gettext("Go to the next tab or button")],
		[gettext("Page Up & Down"), gettext("Scroll a list or text")],
		[gettext("Esc or Q"), gettext("Close a window")],
		[gettext("1-9"), gettext("Go to a message or file area by number")],
		[gettext("/1-9"), gettext("Go to a message group or file library by number")],
		[gettext("Ctrl-U"), gettext("List the users online")],
		[gettext("Ctrl-P"), gettext("Send a message to another node")],
		[gettext("Ctrl-K"), gettext("List the other Ctrl keys")]
	];
	pSections.forEach(function(pSection) {
		lines.push("", "-- " + pSection.label + " --");
		available(pSection.commands).forEach(function(pCommand) {
			var name = (pCommand.msg ? trimText(plainText(pCommand.msg)) : labelOf(pCommand));
			lines.push([pCommand.key, name]);
		});
	});
	textWindow({ title: gettext("Help"), width: 70, labelWidth: 18, lines: lines });
}

if (!gIsLibrary)
{
	gMain.layOut();
	console.clear(LIGHTGRAY);
	gMain.run();
	leaveDesktop();
}
