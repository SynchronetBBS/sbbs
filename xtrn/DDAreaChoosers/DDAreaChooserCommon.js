// This file defines functions & things used by both
// DDFileAreaChooser and DDMsgAreaChooser.

"use strict";

// Definitions for getAreaHeirarchy()
var DDAC_FILE_AREAS = 0;
var DDAC_MSG_AREAS = 1;


// Creates a file/message area heirarchy object. This function exists because
// we may want to build such a structure with name collapsing, and the result
// may be different than how the message/file areas are structured in the BBS
// configuration. The return value is an array which is a sort of recursive
// array structure of objects. Each entry in the array will be an object with
// a 'name' property and either an 'items' property if it has sub-items or a
// 'subItemObj' property if it's a sub-item object (either a Synchronet
// sub-board or file directory). The last item in the array chain will have
// the 'subItemObj' property. Note: The topLevelIdx properties refer to either
// the message group index or file library index, depending on which structure
// it's retreiving.
//
// Parameters:
//  pWhichAreas: Either DDAC_FILE_AREAS to get a file area heirarchy or DDAC_MSG_AREAS to
//               get a message area heirarchy
//  pCollapsing: Boolean - Whether or not to use directory collapsing
//  pCollapsingSeparator: The separator used to split file lib/dir names when using collapsing
function getAreaHeirarchy(pWhichAreas, pCollapsing, pCollapsingSeparator)
{
	// Determine whether to use the file areas or message areas
	var topLevelArray;
	var subArrayName;
	switch (pWhichAreas)
	{
		case DDAC_FILE_AREAS:
			topLevelArray = file_area.lib_list;
			subArrayName = "dir_list";
			break;
		case DDAC_MSG_AREAS:
		default:
			topLevelArray = msg_area.grp_list;
			subArrayName = "sub_list";
			break;
	}

	// Create the heirarchy object
	var areaHeirarchy = [];
	if (pCollapsing)
	{
		// First, check the library descriptions for strings before the separator character
		var topArrayItemsBeforeSeparator = {}; // Will be an object indexed by description with a count as the value
		for (var topLevelIdx = 0; topLevelIdx < topLevelArray.length; ++topLevelIdx)
		{
			var topArrayItemDesc = skipsp(truncsp(topLevelArray[topLevelIdx].description));
			var sepIdx = topLevelArray[topLevelIdx].description.indexOf(pCollapsingSeparator);
			if (sepIdx > -1)
			{
				var libDescBeforeSep = topLevelArray[topLevelIdx].description.substr(0, sepIdx);
				if (topArrayItemsBeforeSeparator.hasOwnProperty(libDescBeforeSep))
					topArrayItemsBeforeSeparator[libDescBeforeSep] += 1;
				else
					topArrayItemsBeforeSeparator[libDescBeforeSep] = 1;
			}
		}

		// A regular expression intended to be used for replacing all double instances
		// of the separator character with a single instance
		// Modifiers can be "gi" for global case insensitive
		var doubleSepCharGlobalRegex = new RegExp(quoteLiteralCharsForRegEx(pCollapsingSeparator + pCollapsingSeparator), "g");

		// Build the heirarchy
		// For each library, go through each directory
		var uniqueNumber = 0; // A unique number for each item (for sorting as 'none')
		for (var topLevelIdx = 0; topLevelIdx < topLevelArray.length; ++topLevelIdx)
		{
			for (var subArrayIdx = 0; subArrayIdx < topLevelArray[topLevelIdx][subArrayName].length; ++subArrayIdx)
			{
				// 1. Join the library name & directory name separated by a colon
				// 2. Split on colons into an array (of names)
				// 3. Go through the array of names and build the appropriate structure in areaHeirarchy.
				// TODO: Initially, I thought of having collapsing restricted to
				// areas where there are no spaces before or after the :, but that
				// isn't how I did it before..
				/*
				var topArrayAndSubItemName = topLevelArray[topLevelIdx].description + ":" + topLevelArray[topLevelIdx][subArrayName][subArrayIdx].description;
				var nameArray = splitStrNoSpacesBeforeSeparator(topArrayAndSubItemName, pCollapsingSeparator);
				*/
				var topArrayItemDesc = skipsp(truncsp(topLevelArray[topLevelIdx].description));
				var shortName = skipsp(truncsp(topLevelArray[topLevelIdx].name));
				var subArrayItemDesc = skipsp(truncsp(topLevelArray[topLevelIdx][subArrayName][subArrayIdx].description));
				var topArrayAndSubItemName = topArrayItemDesc + pCollapsingSeparator + subArrayItemDesc;
				var nameArray = removeEmptyStrsFromArray(splitStringOnSingleCharByItself(topArrayAndSubItemName, pCollapsingSeparator));
				var arrayToSearch = areaHeirarchy;
				// If the library description has the separator character and the first element
				// only appears once, then use the whole library name as one name
				var sepCountInLibDesc = countSubstrInStr(topArrayItemDesc, pCollapsingSeparator);
				var startIdx = 0;
				if (sepCountInLibDesc > 0 && topArrayItemsBeforeSeparator.hasOwnProperty(nameArray[0]) && topArrayItemsBeforeSeparator[nameArray[0]] == 1)
					startIdx += sepCountInLibDesc;
				for (var i = startIdx; i < nameArray.length; ++i)
				{
					//var name = skipsp(truncsp(nameArray[i]));
					var name = ""; // Description
					if (startIdx > 0 && i == startIdx)
						name = topArrayItemDesc;
					else
						name = skipsp(truncsp(nameArray[i]));
					// Replace any double instances of the separator character with
					// a single instance
					name = name.replace(doubleSepCharGlobalRegex, pCollapsingSeparator);
					// Look for this one in the heirarchy; if not found, add it.
					// Look for an entry in the array that matches the name and has its own "items" array
					var heirarchyIdx = -1;
					for (var j = 0; j < arrayToSearch.length; ++j)
					{
						if (arrayToSearch[j].name == name && arrayToSearch[j].hasOwnProperty("items"))
						{
								heirarchyIdx = j;
								break;
						}
					}
					if (heirarchyIdx > -1)
						arrayToSearch = arrayToSearch[heirarchyIdx].items;
					else
					{
						// If we're at the last name, add a subItemObj item; otherwise, add
						// an items array.
						if (i == nameArray.length - 1)
						{
							arrayToSearch.push(
							{
								name: name,
								shortName: shortName,
								altName: topLevelArray[topLevelIdx][subArrayName][subArrayIdx].name,
								topLevelIdx: topLevelIdx,
								parent: arrayToSearch,
								uniqueNumber: uniqueNumber++,
								subItemObj: topLevelArray[topLevelIdx][subArrayName][subArrayIdx]
							});
						}
						else
						{
							arrayToSearch.push(
							{
								name: name,
								shortName: shortName,
								altName: name,
								topLevelIdx: topLevelIdx,
								parent: arrayToSearch,
								uniqueNumber: uniqueNumber++,
								items: []
							});
							arrayToSearch = arrayToSearch[arrayToSearch.length-1].items;
						}
					}
				}
			}
		}
	}
	else
	{
		// No collapsing. Have areaHeirarchy match the lib/dir structure
		// configured on the BBS.
		for (var topLevelIdx = 0; topLevelIdx < topLevelArray.length; ++topLevelIdx)
		{
			areaHeirarchy.push(
			{
					name: topLevelArray[topLevelIdx].description,
					altName: topLevelArray[topLevelIdx].name,
					topLevelIdx: topLevelIdx,
					parent: arrayToSearch,
					uniqueNumber: uniqueNumber++,
					items: []
			});
			var libIdxInHeirarchy = areaHeirarchy.length - 1;
			for (var subArrayIdx = 0; subArrayIdx < topLevelArray[topLevelIdx][subArrayName].length; ++subArrayIdx)
			{
				areaHeirarchy[libIdxInHeirarchy].items.push(
				{
					name: topLevelArray[topLevelIdx][subArrayName][subArrayIdx].description,
					altName: topLevelArray[topLevelIdx][subArrayName][subArrayIdx].name,
					topLevelIdx: topLevelIdx,
					parent: arrayToSearch,
					uniqueNumber: uniqueNumber++,
					subItemObj: topLevelArray[topLevelIdx][subArrayName][subArrayIdx]
				});
			}
		}
	}
	// Ensure the heirarchy items (including arrays) have a 'sorted' property. Set them
	// to true; the sorting type can be considered to be unsorted
	//setSortedPropertyInStructure(areaHeirarchy, true);
	setSortedPropertyInStructure(areaHeirarchy, false);
	return areaHeirarchy;
}

// Returns the number of times a substring apears in a string
//
// Parameters:
//  pStr: The string to search
//  pSubstr: The substring inside the string to count
//
// Return: The number of times the substring appears in the string
function countSubstrInStr(pStr, pSubstr)
{
	var substrCount = 0;
	var substrIdx = pStr.indexOf(pSubstr);
	while (substrIdx > -1)
	{
		++substrCount;
		substrIdx = pStr.indexOf(pSubstr, substrIdx+1);
	}
	return substrCount;
}

// Removes empty strings from an array - Given an array,
// makes a new array with only the non-empty strings and returns it.
function removeEmptyStrsFromArray(pArray)
{
	var newArray = [];
	for (var i = 0; i < pArray.length; ++i)
	{
		if (pArray[i].length > 0 && !/^\s+$/.test(pArray[i]))
			newArray.push(pArray[i]);
	}
	return newArray;
}

// Splits a string on a single instance of a character (more than 1 repeated
// instances of the character in a row won't result in a split point)
//
// Parameters:
//  pStr: The string to be split
//  pSeparatorChar: The character to split the string with
//
// Return value: An array of substrings as a result of the split
function splitStringOnSingleCharByItself(pStr, pSeparatorChar)
{
	if (typeof(pStr) !== "string")
		return [];
	if (typeof(pSeparatorChar) !== "string")
		return [pStr];

	var strArray = [];
	var startIdx = 0;
	var colonIdx = indexOfOneCharByItself(pStr, pSeparatorChar, startIdx);
	while (colonIdx > -1 && startIdx < pStr.length)
	{
		strArray.push(pStr.substr(startIdx, colonIdx-startIdx));
		startIdx = colonIdx + 1;
		colonIdx = indexOfOneCharByItself(pStr, pSeparatorChar, startIdx);
	}
	if (colonIdx == -1 && startIdx < pStr.length)
		strArray.push(pStr.substr(startIdx));
	return strArray;
}

// Finds the (next) index of a single instance of a character (more than 1
// repeated instances of the character in a row will be ignored)
//
// Parameters:
//  pStr: The string to search
//  pChar: The character to find
//  pStartIdx: Optional - The starting index to search from. Defaults to 0.
//
// Return value: The index of the found character, or -1 if not found
function indexOfOneCharByItself(pStr, pChar, pStartIdx)
{
	var startIdx = 0;
	if (typeof(pStartIdx) === "number" && pStartIdx >= 0 && pStartIdx < pStr.length)
		startIdx = pStartIdx;
	var foundIdx = -1;
	var lastStrIdx = pStr.length - 1;

	for (var i = startIdx; i < pStr.length && foundIdx == -1; ++i)
	{
		if (pStr[i] == pChar)
		{
			if (pStr[i] == pChar)
			{
				if (i == lastStrIdx)
					foundIdx = i;
				else
				{
					if (pStr[i+1] == pChar)
						++i;
					else
						foundIdx = i;
				}
			}
		}
	}
	return foundIdx;
}

// Splits a string on a separator, except when there's a space after a
// separator; if there's a space after a the separator, both parts of the
// string before & after the separator are included as one item in the
// resulting array. For instance, "Magic: The Gathering:Information"
// would be split up such that "Magic: The Gathering" would be one string
// and "Information" would be another, whereas "Mirror:Simtel:DOS:Games"
// would all be split up into 4 strings
function splitStrNoSpacesBeforeSeparator(pStr, pSep)
{
	var strArray = [];
	var splitArray = pStr.split(pSep);
	for (var i = 0; i < splitArray.length; ++i)
	{
		if (i < splitArray.length-1 && splitArray[i+1].indexOf(" ") == 0)
			strArray.push(splitArray[i] + ":" + splitArray[++i]);
		else
			strArray.push(splitArray[i]);
	}
	return strArray;
}

// Adds backslash characters to a string to quote characters as needed
// to match the literal character in a regular expression
//
// Parameters:
//  pStr: The string to search
//
// Return value: The string with special regex characters back-quoted
function quoteLiteralCharsForRegEx(pStr)
{
	if (typeof(pStr) !== "string")
		return "";

	const specialChars = "^$.*+?()[]{}|\\";

	var newStr = "";
	for (var i = 0; i < pStr.length; ++i)
	{
		if (specialChars.indexOf(pStr[i]) > -1)
			newStr += "\\";
		newStr += pStr[i];
	}
	return newStr;
}

// Recursively sets the/a 'sorted' property in an area structure and any of its
// items
//
// Parameters:
//  pStructure: The area information structure (should have an "items" property, as
//              that's the level where it would also have a 'sorted' property)
//
//  pSorted: Boolean - Whether or not the structure is known to be sorted
function setSortedPropertyInStructure(pStructure, pSorted)
{
	if (Array.isArray(pStructure))
		pStructure.sorted = pSorted;
	else if (pStructure.hasOwnProperty("items"))
	{
		pStructure.sorted = pSorted;
		pStructure.items.sorted = pSorted;
		for (var i = 0; i < pStructure.items.length; ++i)
			setSortedPropertyInStructure(pStructure.items[i], pSorted);
	}
}

function findMatchingAreaInfoObjFromInfoObj(pInfoObj, pName, pAltName)
{
	var obj = null;
	if (pInfoObj.hasOwnProperty("name") && pInfoObj.hasOwnProperty("altName") && pName == pInfoObj.name && pAltName == pInfoObj.altName)
	{
		obj = pInfoObj;
	}
	else if (pInfoObj.hasOwnProperty("items"))
	{
		for (var i = 0; i < pInfoObj.items.length && obj == null; ++i)
			obj = findMatchingAreaInfoObjFromInfoObj(pInfoObj.items[i], pName, pAltName);
	}
	return obj;
}

/*
function findMatchingArrayOfStructuresInStructureArray(pTopLevelArray, pArrayToFind, namesInArrayToFind, altNamesInArrayToFind, topLevelIndexesInArrayToFind)
{
	var theArray = null;
	if (Array.isArray(pTopLevelArray) && Array.isArray(pArrayToFind))
	{
		if (!Array.isArray(namesInArrayToFind) && !Array.isArray(altNamesInArrayToFind) && !Array.isArray(topLevelIndexesInArrayToFind))
		{
			namesInArrayToFind = [];
			altNamesInArrayToFind = [];
			topLevelIndexesInArrayToFind = [];
			for (var j = 0; j < pArrayToFind.length; ++j)
			{
				if (pArrayToFind[j].hasOwnProperty("name") && pArrayToFind[j].hasOwnProperty("altName") && pArrayToFind[j].hasOwnProperty("topLevelIdx"))
				{
					namesInArrayToFind.push(pArrayToFind[j].name);
					altNamesInArrayToFind.push(pArrayToFind[j].altName);
					topLevelIndexesInArrayToFind.push(pArrayToFind[j].topLevelIdx);
				}
			}
		}

		for (var i = 0; i < pTopLevelArray.length && theArray == null; ++i)
		{
			if (pTopLevelArray[i].hasOwnProperty("items"))
			{
				for (var j = 0; j < pTopLevelArray[i].length && theArray == null; ++i)
				{
					var nameFound = namesInArrayToFind.indexOf(pTopLevelArray[i].items[j].name) > -1;
					var altNameFound = altNamesInArrayToFind.indexOf(pTopLevelArray[i].items[j].altName) > -1;
					var topLevelIndexFound = topLevelIndexesInArrayToFind.indexOf(pTopLevelArray[i].items[j].topLevelIdx) > -1;
					if (nameFound && altNameFound && topLevelIndexFound)
						theArray = pTopLevelArray[i].items[j];
					else
						theArray = findMatchingArrayOfStructuresInStructureArray(pTopLevelArray[i].items, pArrayToFind, namesInArrayToFind, altNamesInArrayToFind, topLevelIndexesInArrayToFind);
				}
			}
		}
	}
	return theArray;
}
*/

// Recursively finds an object in an area info array with a matching name, alternate name, and top-level index
function findMatchingStructureInStructureArray(pArray, pName, pAltName, pTopLevelIdx)
{
	var obj = null;
	for (var i = 0; i < pArray.length && obj == null; ++i)
	{
		if (pName == pArray[i].name && pAltName == pArray[i].altName && pTopLevelIdx == pArray[i].topLevelIdx)
			obj = pArray[i];
		else if (pArray[i].hasOwnProperty("items"))
			obj = findMatchingStructureInStructureArray(pArray[i].items, pName, pAltName, pTopLevelIdx);
	}
	/*
	if (obj == null)
	{
		for (var i = 0; i < pArray.length && obj == null; ++i)
		{
			if (pArray[i].hasOwnProperty("items"))
				obj = findMatchingStructureInStructureArray(pArray[i].items, pName, pAltName, pTopLevelIdx);
		}
	}
	*/
	return obj;
}

// For user settings with the traditional UI: Returns a string where for each word,
// the first letter will have one set of Synchronet attributes applied and the remainder of the word
// will have another set of Synchronet attributes applied
function colorFirstCharAndRemainingCharsInWords(pStr, pWordFirstCharAttrs, pWordRemainderAttrs)
{
	if (typeof(pStr) !== "string" || pStr.length == 0)
		return "";
	if (typeof(pWordFirstCharAttrs) !== "string" || typeof(pWordRemainderAttrs) !== "string")
		return pStr;

	var wordsArray = pStr.split(" ");
	for (var i = 0; i < wordsArray.length; ++i)
	{
		if (wordsArray[i] != " ")
			wordsArray[i] = "\x01n" + pWordFirstCharAttrs + wordsArray[i].substr(0, 1) + "\x01n" + pWordRemainderAttrs + wordsArray[i].substr(1);
	}
	return wordsArray.join(" ");
}

// For user settings with the traditional UI: Returns a string where for each word,
// the first letter will have one set of Synchronet attributes applied and the remainder of the word
// will have another set of Synchronet attributes applied
function printTradUserSettingOption(pOptNum, pStr, pWordFirstCharAttrs, pWordRemainderAttrs)
{
	printf("\x01c\x01h%d\x01g: %s\r\n", pOptNum, colorFirstCharAndRemainingCharsInWords(pStr, pWordFirstCharAttrs, pWordRemainderAttrs));
}

// Changes a character in a string, and returns the new string.  If any of the
// parameters are invalid, then the original string will be returned.
//
// Parameters:
//  pStr: The original string
//  pCharIndex: The index of the character to replace
//  pNewText: The new character or text to place at that position in the string
//
// Return value: The new string
function chgCharInStr(pStr, pCharIndex, pNewText)
{
	if (typeof(pStr) != "string")
		return "";
	if ((pCharIndex < 0) || (pCharIndex >= pStr.length))
		return pStr;
	if (typeof(pNewText) != "string")
		return pStr;

	return (pStr.substr(0, pCharIndex) + pNewText + pStr.substr(pCharIndex+1));
}


// RIP/RIPScrip UI shared by the file and message area choosers.
// Loaded only when the user's terminal supports RIP. The list itself is a
// RIPLightbarMenu (monospace 8x8 font, RIP scrollbar when the list or a line
// does not fit). Headers, prompts, help, and settings are drawn with the
// same RIP monospace font.

var DDAC_USING_RIP = false;
if (typeof(console) !== "undefined" && typeof(console.term_supports) === "function"
    && typeof(USER_RIP) !== "undefined" && console.term_supports(USER_RIP))
{
	require("rip_lib.js", "RIPFontStyleNumeric");
	require("rip_scrollbar.js", "RIPScrollbar");
	require("rip_lightbar_menu.js", "RIPLightbarMenu");
	require("key_defs.js", "KEY_UP");
	DDAC_USING_RIP = true;
}

// 640x350 is the standard RIP 1.54 graphics viewport.
var DDAC_RIP = {
	VIEW_W: 640,
	VIEW_H: 350,
	TITLE_H: 16,
	COL_H: 12,
	STATUS_H: 16,
	MENU_X: 0,
	MENU_Y: 28,
	MENU_WIDTH: 640,
	MENU_HEIGHT: 306,
	STATUS_Y: 334,
	CHAR_W: 8
};

var DDAC_RIP_KEY_HELP = "Up/Dn Enter  F/L  / Find  N Next  # Jump  ^U Settings  ? Help  Q Quit";

// Turn the chooser's RIP interface on only when the terminal supports RIP
// and the user setting "Use RIP for RIP terminal" is enabled (default true).
// Leaves RIP graphics mode when the setting turns RIP off.
// Return value: true when the active interface changed.
function ddacApplyUseRIPSetting(pChooser)
{
	var wasRIP = (pChooser.useRIP ? true : false);
	var termSupportsRIP = (typeof(DDAC_USING_RIP) !== "undefined" && DDAC_USING_RIP);
	var settingOn = true;
	if (pChooser.userSettings && typeof(pChooser.userSettings.useRIPForRIPTerminal) === "boolean")
		settingOn = pChooser.userSettings.useRIPForRIPTerminal;
	var useRIP = (termSupportsRIP && settingOn);
	if (wasRIP && !useRIP)
		ddacRIPEndSession();
	pChooser.useRIP = useRIP;
	return (wasRIP !== useRIP);
}

// How many characters of item text fit in the area-chooser RIP list.
// Reserves the vertical scrollbar (it is present whenever a list is long
// enough to scroll) and the menu's 4-pixel text inset. Item lines should
// stay within this width so RIP does not add a horizontal scrollbar.
function ddacRIPVisibleItemChars()
{
	var sbWidth = (typeof(RIP_LBMENU_SCROLLBAR_WIDTH) === "number" ? RIP_LBMENU_SCROLLBAR_WIDTH : 14);
	var sbGap = (typeof(RIP_LBMENU_SCROLLBAR_GAP) === "number" ? RIP_LBMENU_SCROLLBAR_GAP : 2);
	var textXOffset = 4;
	var right = DDAC_RIP.MENU_X + DDAC_RIP.MENU_WIDTH - 1 - sbWidth - sbGap;
	var chars = Math.floor((right - DDAC_RIP.MENU_X - textXOffset) / DDAC_RIP.CHAR_W);
	if (chars < 40)
		chars = 40;
	return chars;
}

function ddacSendRIP(pCmds)
{
	if (typeof(pCmds) === "string" && pCmds.length > 0)
		console.write("\r!" + pCmds + "\r\n");
}

// Strip characters that would break a RIP text command, and clip to a width.
function ddacRIPClip(pText, pMaxLen)
{
	var text = (typeof(pText) === "string" ? pText : "");
	text = text.replace(/[\x00-\x1f\x7f|]/g, " ");
	var maxLen = (typeof(pMaxLen) === "number" && pMaxLen > 0 ? pMaxLen : 78);
	if (text.length > maxLen)
		text = text.substring(0, maxLen);
	return text;
}

// Monospace font style used for every RIP string this UI draws.
// Font 0 is the RIP default 8x8 bit-mapped monospace font; size 1 keeps it 8x8.
function ddacRIPMonoFont()
{
	return RIPWriteMode(0) + RIPFontStyleNumeric(RIP_FONT_DEFAULT, 0, 1, 0);
}

// Clear the RIP viewport back to black and drop mouse regions, then return
// the terminal to the normal text screen.
function ddacRIPEndSession()
{
	if (!DDAC_USING_RIP)
		return;
	var rip = RIPKillMouseFields();
	rip += RIPWriteMode(0);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_BLACK);
	rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
	rip += RIPNoMore();
	ddacSendRIP(rip);
	console.clear("\x01n");
}

// Draw the title bar, column-header bar, and bottom key/status bar.
// pClearAll fills the whole viewport first (after a dialog). Otherwise only
// the three bars are repainted so the list underneath can stay put.
// pColors is the chooser's color object. The bottom bar uses the lightbar
// help-line colors (background, hotkey, general text, parentheses). The
// standard help text is requested by passing DDAC_RIP_KEY_HELP as pStatus.
function ddacRIPDrawChrome(pTitle, pColumnHeader, pStatus, pClearAll, pColors)
{
	if (!DDAC_USING_RIP)
		return;
	var helpBg = RIP_COLOR_LT_GRAY;
	var useHelpColors = (pColors && typeof(pColors.lightbarHelpLineBkg) === "string");
	if (useHelpColors)
		helpBg = syncCtrlAApply("\x01n" + pColors.lightbarHelpLineBkg).bg;
	var columnFg = RIP_COLOR_WHITE;
	if (pColors && typeof(pColors.header) === "string")
		columnFg = syncCtrlAApply(pColors.header).fg;

	var rip = RIPKillMouseFields();
	rip += RIPWriteMode(0);
	if (pClearAll)
	{
		rip += RIPFillStyleNumeric(1, RIP_COLOR_BLACK);
		rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
	}
	rip += RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
	rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.TITLE_H - 1);
	rip += RIPBarNumeric(0, DDAC_RIP.TITLE_H, DDAC_RIP.VIEW_W - 1, DDAC_RIP.MENU_Y - 1);
	rip += RIPFillStyleNumeric(1, helpBg);
	rip += RIPBarNumeric(0, DDAC_RIP.STATUS_Y, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
	rip += ddacRIPMonoFont();
	rip += RIPColorNumeric(RIP_COLOR_YELLOW);
	rip += RIPTextXYNumeric(4, 4, ddacRIPClip(pTitle, 78));
	rip += RIPColorNumeric(columnFg);
	rip += RIPTextXYNumeric(4, DDAC_RIP.TITLE_H + 2, ddacRIPClip(pColumnHeader, 78));
	if (pStatus === DDAC_RIP_KEY_HELP && useHelpColors)
		rip += ddacRIPHelpLineRIP(pColors);
	else
	{
		var statusFg = RIP_COLOR_BLACK;
		if (useHelpColors)
			statusFg = syncCtrlAApply("\x01n\x01y\x01h").fg;
		rip += RIPColorNumeric(statusFg);
		rip += RIPTextXYNumeric(4, DDAC_RIP.STATUS_Y + 4, ddacRIPClip(pStatus, 78));
	}
	rip += RIPGotoXYNumeric(0, 0);
	ddacSendRIP(rip);
}

// The visible lightbar help line, in the same words and color roles as the
// ANSI help line (hotkeys, general text, and parentheses).
function ddacRIPHelpPieces(pColors)
{
	var hot = "\x01n" + pColors.lightbarHelpLineHotkey + pColors.lightbarHelpLineBkg;
	var gen = "\x01n" + pColors.lightbarHelpLineGeneral + pColors.lightbarHelpLineBkg;
	var par = "\x01n" + pColors.lightbarHelpLineParen + pColors.lightbarHelpLineBkg;
	return [
		{ attr: hot, text: "Up" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "Dn" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "PgUp" },
		{ attr: gen, text: "/" },
		{ attr: hot, text: "Dn" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "HOME" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "END" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "F" },
		{ attr: par, text: ")" },
		{ attr: gen, text: "irst pg, " },
		{ attr: hot, text: "L" },
		{ attr: par, text: ")" },
		{ attr: gen, text: "ast pg, " },
		{ attr: hot, text: "#" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "CTRL-F" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "/" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "N" },
		{ attr: gen, text: ", " },
		{ attr: hot, text: "Q" },
		{ attr: par, text: ")" },
		{ attr: gen, text: "uit, " },
		{ attr: hot, text: "?" }
	];
}

function ddacRIPHelpLineRIP(pColors)
{
	var pieces = ddacRIPHelpPieces(pColors);
	var totalChars = 0;
	for (var i = 0; i < pieces.length; ++i)
		totalChars += pieces[i].text.length;
	var x = Math.floor((DDAC_RIP.VIEW_W - totalChars * DDAC_RIP.CHAR_W) / 2);
	if (x < 2)
		x = 2;
	var rip = "";
	var y = DDAC_RIP.STATUS_Y + 4;
	for (var pi = 0; pi < pieces.length; ++pi)
	{
		var color = syncCtrlAApply(pieces[pi].attr);
		rip += RIPColorNumeric(color.fg);
		rip += RIPTextXYNumeric(x, y, pieces[pi].text);
		x += pieces[pi].text.length * DDAC_RIP.CHAR_W;
	}
	return rip;
}

// Column header lined up with the lightbar item format (number, description, count).
function ddacRIPColumnHeader(pItemNumLen, pDescLen, pNumItemsLen, pItemsColumnLabel)
{
	var itemNumLen = (typeof(pItemNumLen) === "number" && pItemNumLen > 0 ? pItemNumLen : 4);
	var descLen = (typeof(pDescLen) === "number" && pDescLen > 0 ? pDescLen : 20);
	var numItemsLen = (typeof(pNumItemsLen) === "number" && pNumItemsLen > 0 ? pNumItemsLen : 6);
	var itemNumLabel = (itemNumLen >= 5 ? "Item#" : "#");
	var itemsLabel = "# " + (typeof(pItemsColumnLabel) === "string" ? pItemsColumnLabel : "Items");
	return format("%" + itemNumLen + "s %-" + descLen + "s %" + numItemsLen + "s", itemNumLabel, "Description", itemsLabel);
}

// Area list for a RIP terminal. The menu draws with the RIP 8x8 monospace
// font and adds a vertical (and, if a line is wider than the window, horizontal)
// RIP scrollbar only when the items do not fit.
function ddacRIPNewListMenu()
{
	var menu = new RIPLightbarMenu(DDAC_RIP.MENU_X, DDAC_RIP.MENU_Y, DDAC_RIP.MENU_WIDTH, DDAC_RIP.MENU_HEIGHT, false);
	menu.colors.itemBg = RIP_COLOR_BLACK;
	menu.colors.itemFg = RIP_COLOR_LT_CYAN;
	menu.colors.selectedBg = RIP_COLOR_CYAN;
	menu.colors.selectedFg = RIP_COLOR_WHITE;
	menu.colors.contentBg = RIP_COLOR_BLACK;
	menu.GetNumItemsPerPage = function() {
		if (this._layout && typeof(this._layout.visibleCount) === "number" && this._layout.visibleCount > 0)
			return this._layout.visibleCount;
		return Math.max(1, Math.floor(this.size.height / this.itemHeight));
	};
	return menu;
}

// Read one line of input, echoing it in the RIP status bar with the monospace font.
// Returns the string, or "" if the user presses ESC.
function ddacRIPGetLine(pPrompt, pMaxLen, pInitial)
{
	var maxLen = (typeof(pMaxLen) === "number" && pMaxLen > 0 ? pMaxLen : 40);
	var text = (typeof(pInitial) === "string" ? pInitial : "");
	if (text.length > maxLen)
		text = text.substring(0, maxLen);
	var prompt = (typeof(pPrompt) === "string" ? pPrompt : "");
	if (prompt.length > 0 && prompt.charAt(prompt.length - 1) != " ")
		prompt += " ";

	function redraw()
	{
		var shown = ddacRIPClip(prompt + text, 76);
		var rip = RIPKillMouseFields();
		rip += RIPWriteMode(0);
		rip += RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
		rip += RIPBarNumeric(0, DDAC_RIP.STATUS_Y, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
		rip += ddacRIPMonoFont();
		rip += RIPColorNumeric(RIP_COLOR_WHITE);
		rip += RIPTextXYNumeric(4, DDAC_RIP.STATUS_Y + 4, shown + "_");
		rip += RIPGotoXYNumeric(0, 0);
		ddacSendRIP(rip);
	}

	redraw();
	while (bbs.online && !js.terminated)
	{
		var key = console.getkey(K_NOCRLF|K_NOECHO|K_NOSPIN);
		if (key == "\r" || key == "\n")
			return text;
		if (key == "\x1b")
			return "";
		if (key == "\x08" || key == "\x7f")
		{
			if (text.length > 0)
				text = text.substring(0, text.length - 1);
			redraw();
			continue;
		}
		if (typeof(key) === "string" && key.length == 1 && key.charCodeAt(0) >= 32 && text.length < maxLen)
		{
			text += key;
			redraw();
		}
	}
	return text;
}

// Scrollable RIP text screen. A RIP scrollbar is drawn only when the lines
// do not fit in the content area. Returns when the user closes it.
function ddacRIPShowText(pTitle, pLines)
{
	if (!DDAC_USING_RIP)
		return;
	var contentTop = DDAC_RIP.MENU_Y;
	var contentBottom = DDAC_RIP.STATUS_Y - 4;
	var lineHeight = 10;
	var maxVisible = Math.floor((contentBottom - contentTop) / lineHeight);
	if (maxVisible < 1)
		maxVisible = 1;
	var sbWidth = 14;
	var needsScrollbar = (pLines.length > maxVisible);
	var textRight = needsScrollbar ? (DDAC_RIP.VIEW_W - sbWidth - 10) : (DDAC_RIP.VIEW_W - 8);
	var charsPerLine = Math.floor((textRight - 8) / DDAC_RIP.CHAR_W);
	var lines = ddacRIPWrapLines(pLines, charsPerLine);
	needsScrollbar = (lines.length > maxVisible);
	if (needsScrollbar)
	{
		textRight = DDAC_RIP.VIEW_W - sbWidth - 10;
		charsPerLine = Math.floor((textRight - 8) / DDAC_RIP.CHAR_W);
		lines = ddacRIPWrapLines(pLines, charsPerLine);
	}
	var top = 0;
	var scrollbar = null;
	if (lines.length > maxVisible)
	{
		scrollbar = new RIPScrollbar(DDAC_RIP.VIEW_W - sbWidth - 4, contentTop, sbWidth, contentBottom - contentTop);
		scrollbar.computeLayout();
		scrollbar.setScrollState(lines.length, maxVisible, 0);
	}

	function draw()
	{
		var rip = RIPKillMouseFields();
		rip += RIPWriteMode(0);
		rip += RIPFillStyleNumeric(1, RIP_COLOR_BLACK);
		rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
		rip += RIPFillStyleNumeric(1, RIP_COLOR_BLUE);
		rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.TITLE_H - 1);
		rip += RIPFillStyleNumeric(1, RIP_COLOR_LT_GRAY);
		rip += RIPBarNumeric(0, DDAC_RIP.STATUS_Y, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
		rip += ddacRIPMonoFont();
		rip += RIPColorNumeric(RIP_COLOR_YELLOW);
		rip += RIPTextXYNumeric(4, 4, ddacRIPClip(pTitle, 78));
		rip += RIPColorNumeric(RIP_COLOR_LT_GRAY);
		var shown = Math.min(maxVisible, lines.length - top);
		for (var i = 0; i < shown; ++i)
			rip += RIPTextXYNumeric(8, contentTop + i * lineHeight, ddacRIPClip(lines[top + i], charsPerLine));
		if (scrollbar !== null)
		{
			scrollbar.setScrollState(lines.length, maxVisible, top);
			rip += scrollbar.buildFullRIP();
			rip += scrollbar.buildMouseRegionsRIP();
		}
		rip += RIPColorNumeric(RIP_COLOR_BLACK);
		rip += RIPTextXYNumeric(4, DDAC_RIP.STATUS_Y + 4, "Up/Dn PgUp/PgDn Home/End    Enter/ESC/Q = Close");
		rip += RIPGotoXYNumeric(0, 0);
		ddacSendRIP(rip);
	}

	function pageSize()
	{
		return maxVisible;
	}

	draw();
	while (bbs.online && !js.terminated)
	{
		var key = console.getkey(K_NOCRLF|K_NOECHO|K_NOSPIN);
		var oldTop = top;
		var maxTop = Math.max(0, lines.length - maxVisible);
		if (key == "\r" || key == "\x1b" || key.toUpperCase() == "Q")
			return;
		if (scrollbar !== null && key.charCodeAt(0) == scrollbar.mouseChars.scrollUp)
		{
			if (top > 0)
				--top;
		}
		else if (scrollbar !== null && key.charCodeAt(0) == scrollbar.mouseChars.scrollDn)
		{
			if (top < maxTop)
				++top;
		}
		else if (scrollbar !== null && key.charCodeAt(0) == scrollbar.mouseChars.trackPgUp)
			top = Math.max(0, top - pageSize());
		else if (scrollbar !== null && key.charCodeAt(0) == scrollbar.mouseChars.trackPgDn)
			top = Math.min(maxTop, top + pageSize());
		else if (scrollbar !== null && key.charCodeAt(0) == scrollbar.mouseChars.thumbDrag)
		{
			var yStr = "";
			for (var d = 0; d < 4; ++d)
			{
				var dc = console.inkey(0, 500);
				if (dc === "")
					break;
				yStr += dc;
			}
			var mouseY = parseInt(yStr, 10);
			if (!isNaN(mouseY))
				top = ddacRIPThumbToTop(scrollbar, mouseY, lines.length, maxVisible);
		}
		else if (key == KEY_UP)
		{
			if (top > 0)
				--top;
		}
		else if (key == KEY_DOWN)
		{
			if (top < maxTop)
				++top;
		}
		else if (key == KEY_PAGEUP)
			top = Math.max(0, top - pageSize());
		else if (key == KEY_PAGEDN)
			top = Math.min(maxTop, top + pageSize());
		else if (key == KEY_HOME)
			top = 0;
		else if (key == KEY_END)
			top = maxTop;
		if (top != oldTop)
			draw();
	}
}

function ddacRIPThumbToTop(pScrollbar, pMouseY, pLineCount, pVisible)
{
	var layout = pScrollbar._layout;
	var maxTop = pLineCount - pVisible;
	var thumb = pScrollbar.getThumbGeometry();
	var thumbRange = layout.trackHeight - thumb.h;
	if (thumbRange <= 0 || maxTop <= 0)
		return 0;
	var clampedY = pMouseY;
	if (clampedY < layout.trackTop)
		clampedY = layout.trackTop;
	if (clampedY > layout.trackBot)
		clampedY = layout.trackBot;
	var top = Math.round((clampedY - layout.trackTop) * maxTop / thumbRange);
	if (top < 0)
		top = 0;
	if (top > maxTop)
		top = maxTop;
	return top;
}

function ddacRIPWrapLines(pLines, pWidth)
{
	var width = (typeof(pWidth) === "number" && pWidth > 8 ? pWidth : 70);
	var out = [];
	for (var i = 0; i < pLines.length; ++i)
	{
		var src = (typeof(pLines[i]) === "string" ? pLines[i] : "");
		if (src.length == 0)
		{
			out.push("");
			continue;
		}
		while (src.length > width)
		{
			var cut = src.lastIndexOf(" ", width);
			if (cut < 1)
				cut = width;
			out.push(src.substring(0, cut));
			src = src.substring(cut).replace(/^\s+/, "");
		}
		out.push(src);
	}
	return out;
}

// Centered RIP list used for settings and sort choices.
// pExtraQuitKeys: optional extra keys that close the list without a choice.
// Returns the chosen retval, or null if the user quits.
function ddacRIPPick(pTitle, pLabels, pRetvals, pSelectedIdx, pExtraQuitKeys)
{
	var count = pLabels.length;
	var menuW = 500;
	var menuH = Math.min(280, 16 + count * 16);
	if (menuH < 48)
		menuH = 48;
	var menuX = Math.floor((DDAC_RIP.VIEW_W - menuW) / 2);
	var menuY = Math.floor((DDAC_RIP.VIEW_H - menuH) / 2);
	if (menuY < 24)
		menuY = 24;

	var rip = RIPKillMouseFields();
	rip += RIPWriteMode(0);
	rip += RIPFillStyleNumeric(1, RIP_COLOR_BLACK);
	rip += RIPBarNumeric(0, 0, DDAC_RIP.VIEW_W - 1, DDAC_RIP.VIEW_H - 1);
	rip += ddacRIPMonoFont();
	rip += RIPColorNumeric(RIP_COLOR_YELLOW);
	rip += RIPTextXYNumeric(menuX, menuY - 14, ddacRIPClip(pTitle, 60));
	rip += RIPGotoXYNumeric(0, 0);
	ddacSendRIP(rip);

	var menu = new RIPLightbarMenu(menuX, menuY, menuW, menuH, true);
	menu.colors.itemBg = RIP_COLOR_BLACK;
	menu.colors.itemFg = RIP_COLOR_LT_CYAN;
	menu.colors.selectedBg = RIP_COLOR_CYAN;
	menu.colors.selectedFg = RIP_COLOR_WHITE;
	menu.colors.contentBg = RIP_COLOR_BLACK;
	for (var i = 0; i < count; ++i)
		menu.Add(pLabels[i], pRetvals[i]);
	if (typeof(pSelectedIdx) === "number" && pSelectedIdx >= 0 && pSelectedIdx < count)
		menu.selectedItemIdx = pSelectedIdx;
	menu.AddAdditionalQuitKeys("qQ\x1b");
	if (typeof(pExtraQuitKeys) === "string" && pExtraQuitKeys.length > 0)
		menu.AddAdditionalQuitKeys(pExtraQuitKeys);
	return menu.GetVal();
}

