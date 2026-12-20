// Sounds of lightbar events, played on terminals that can play audio files
// (e.g. SyncTERM), if the sysop has turned them on (system.lightbar_sounds)
// and the user hasn't turned sound off: the LightbarMoveSound,
// LightbarHoverSound, LightbarChooseSound and LightbarHotKeySound text
// strings (customizable in ctrl/text.ini; an empty string is silent)

require("sbbsdefs.js", "P_SAVEATR");

// event: "move" (the highlight moved by a key), "hover" (moved by the mouse
// pointer), "choose" (an item chosen with Enter) or "hotkey" (chosen by its
// own key); the latter two aren't played for a key input by a mouse click,
// which played its own sound already
function lightbar_sound(event)
{
	if (system.lightbar_sounds !== true || console.audio_files !== true)
		return;
	if ((event == "choose" || event == "hotkey") && console.key_clicked === true)
		return;
	var id = {
		move: "LightbarMoveSound",
		hover: "LightbarHoverSound",
		choose: "LightbarChooseSound",
		hotkey: "LightbarHotKeySound"
	}[event];
	if (!id || bbs.text[id] === undefined)
		return;
	var str = bbs.text(bbs.text[id]);
	if (str)
		console.putmsg(str, P_SAVEATR | P_NOABORT | P_NOPAUSE);
}

this;
