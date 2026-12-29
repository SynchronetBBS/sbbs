// Redisplay instant messages (telegrams and notifications)

// The most recent batch is shown first. Previous goes back in time (to an
// older batch) and Next forward, as in the message readers (#364).
//
// Option (modopts.ini [viewimsgs]): box (default: false), drawn as set in [showimsgs]

require("sbbsdefs.js", 'P_NOATCODES');
require("key_defs.js", 'KEY_HOME');

var prev_key = console.prev_key;
var next_key = console.next_key;
var num = -1;   // -1 = the most recent batch (.last.msg), N = .last.N.msg (older as N grows)
var displayed = 0;
var options = load({}, "modopts.js", "viewimsgs") || {};
var box_lib = options.box ? load({}, "showimsgs_lib.js") : null;

function msg_fname(n)
{
	var path = system.data_dir + "msgs/" + format("%04u", user.number) + ".last";
	if (n >= 0)
		path += "." + n;
	return path + ".msg";
}

function read_msg(fname)
{
	var file = new File(fname);
	if (!file.open("rb"))
		return null;
	var msg = file.read();
	file.close();
	return msg;
}

// The highest N of the contiguous run of history files (-1 when only the most recent exists)
function oldest_num()
{
	var n = -1;
	while (file_exists(msg_fname(n + 1)))
		n++;
	return n;
}

loop:
while (bbs.online && !console.aborted) {
	var msg = msg_fname(num);
	console.clear();
	if (!file_exists(msg))
		break;
	var oldest = oldest_num();
	var timestamp = system.timestr(file_date(msg));
	var heading = "\1n\1c(" + (num + 2) + "/" + (oldest + 2) + ") Instant messages displayed \1h"
		+ timestamp + "\1n";
	var text = box_lib ? read_msg(msg) : null;
	if (text)
		box_lib.show_boxed(text, console.screen_columns < 80	// the heading is cut to fit
			? heading.replace("Instant messages displayed ", "") : heading
			, box_lib.get_options("showimsgs"));
	else {
		print(heading);
		console.printfile(msg, P_NOATCODES | P_AUTO_UTF8 | P_WORDWRAP | P_OPENCLOSE
			, 999);	// the original width: long lines are split, but none are joined
	}
	++displayed;
	var has_older = num < oldest;
	var has_newer = num >= 0;
	// Only the moves possible from here are offered (and lightbarred), with
	// [Previous] the default, else [Quit]
	var cmds = [has_older ? "~@Quit@" : "[~@Quit@]"];
	if (num > 0)
		cmds.push("~Recent");
	if (has_newer)
		cmds.push("~@Next@");
	if (has_older)
		cmds.push("[~@Previous@]");
	var prompt = "\r\n" + cmds.join(", ");
	if (cmds.length > 1)
		prompt = prompt.replace(/, ([^,]*)$/, " or $1");
	prompt += ": ";
	console.cmd_keys = "R" + prev_key + next_key;
	console.mnemonics(prompt);
	// Left and Right are left out so they move the lightbar among the command words
	switch (console.getkeys("\b-+[]" + KEY_HOME + KEY_UP + KEY_DOWN + "R"
		+ prev_key + next_key + "\r" + console.quit_key, 0)) {
		case 'R':
		case KEY_HOME:
			num = -1;
			break;
		case '\r':  // the default: Previous, else Quit
			if (!has_older)
				break loop;
			// Fall-through
		case prev_key:
		case '\b':
		case '-':
		case '[':
		case KEY_UP:
			if (has_older)
				num++;
			else
				console.beep();
			break;
		case next_key:
		case '+':
		case ']':
		case KEY_DOWN:
			if (has_newer)
				num--;
			else
				console.beep();
			break;
		case console.quit_key:
		default:
			break loop;
	}
}
console.cmd_keys = "";
if (!displayed)
	writeln("Sorry, no messages.");
displayed;
