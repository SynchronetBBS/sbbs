// Poll ballot: choose the answer(s) to vote for in a poll
// for Synchronet v3.22+
// Set SCFG->System->Loadable Modules->Cast Ballot to "votepoll"

// Usage: votepoll <sub-board code> <message number> <maximum answers>
//
// Exits with the chosen answers as a bit-field (1 for the first answer, 2 for
// the second, 4 for the third, etc.), or 0 when the user chose not to vote.
// The Terminal Server checks that the user may vote and records the vote.

// Customizable via modopts/votepoll options:
// - selected_item_prefix, unselected_item_prefix: what marks the highlighted
//   answer and what takes its place before the other answers
// - selected_item_attr: the highlighted answer's colors, as attribute letters
// - marked, unmarked: what's shown before a marked and an unmarked answer, in
//   a poll that allows more than one
// - glint: the color (attribute letters) of the highlight that sweeps across
//   the highlighted answer, or false for none (default: the glint color of
//   attr.ini, none when that is blank)

require("sbbsdefs.js", "P_NOATCODES");
require("smbdefs.js", "SMB_POLL_ANSWER");
require("select_item.js", "select_item");
require("attr_option.js", "attr_options");
require("gettext.js", "gettext");

var options = load("modopts.js", "votepoll", {});
if (options.selected_item_prefix === undefined)
	options.selected_item_prefix = "\x01U->";
if (options.unselected_item_prefix === undefined)
	options.unselected_item_prefix = "  ";
if (options.selected_item_attr === undefined)
	options.selected_item_attr = "V";
if (options.marked === undefined)
	options.marked = "\x01h\x01w[\x01gx\x01w] ";
if (options.unmarked === undefined)
	options.unmarked = "\x01h\x01k[ ] ";
options = attr_options(options);

function read_poll(code, number)
{
	var msgbase = new MsgBase(code);
	if (!msgbase.open()) {
		log(LOG_ERR, "Error opening " + code + ": " + msgbase.last_error);
		return null;
	}
	var hdr = msgbase.get_msg_header(/* by_offset: */false, number);
	if (hdr === null)
		log(LOG_ERR, "Error reading message #" + number + " in " + code + ": " + msgbase.last_error);
	msgbase.close();
	if (hdr === null)
		return null;
	var poll = { question: strip_ctrl(hdr.subject), mode: hdr.is_utf8 ? P_UTF8 : P_NONE, answers: [] };
	var fields = hdr.field_list || [];
	for (var i = 0; i < fields.length && poll.answers.length < MSG_POLL_MAX_ANSWERS; i++) {
		if (fields[i].type == SMB_POLL_ANSWER)
			poll.answers.push(strip_ctrl(fields[i].data));
	}
	return poll;
}

// Returns the chosen answers (a bit-field), 0 for none
function cast_ballot(poll, max)
{
	var count = poll.answers.length;
	var multi = max > 1;
	var votes = 0;
	var note;			// replaces the prompt's instructions, until the user moves on
	var highlight = -1;	// the highlighted answer
	var mode = poll.mode | P_NOATCODES;	// (a poll may be from another system)

	function prefix(highlighted)
	{
		return highlighted ? options.selected_item_prefix : options.unselected_item_prefix;
	}

	function votes_cast()
	{
		var total = 0;
		for (var i = 0; i < count; i++) {
			if (votes & (1 << i))
				total++;
		}
		return total;
	}

	// The columns before an answer's text
	var indent = Math.max(console.strlen(prefix(true)), console.strlen(prefix(false))) + 4;
	if (multi)
		indent += Math.max(console.strlen(options.marked), console.strlen(options.unmarked));

	// An answer that's too long for a line is wrapped
	var width = Math.max(console.screen_columns - 1 - indent, 10);
	var widest = 0;
	var rows = 0;
	var lines = [];
	for (var i = 0; i < count; i++) {
		lines[i] = [poll.answers[i]];
		if (console.strlen(poll.answers[i], poll.mode) > width)
			lines[i] = word_wrap(poll.answers[i], width, poll.answers[i].length + 1, /* handle_quotes: */false, poll.mode)
				.replace(/\s+$/, "").split(/\r?\n/);
		rows += lines[i].length;
		for (var j = 0; j < lines[i].length; j++)
			widest = Math.max(widest, console.strlen(lines[i][j], poll.mode));
	}

	function print_header()
	{
		var hdr = bbs.text(bbs.text.BallotHdr);
		if (!sel.no_clear)	// already cleared
			hdr = hdr.replace(/\x01l/i, "").replace(/^[\r\n]+/, "");
		var at = hdr.indexOf("%s");
		if (at < 0) {
			console.print(hdr);
			return;
		}
		console.print(hdr.substr(0, at));
		console.print(poll.question, mode);
		console.print(hdr.substr(at + 2));
	}

	function print_answer(i, highlighted, redraw)
	{
		if (highlighted && i != highlight) {
			highlight = i;
			note = undefined;
		}
		console.print(prefix(highlighted));
		if (!redraw)
			console.add_hotspot((i + 1) * 10 <= count ? (i + 1) + "\r" : i + 1);
		console.print(format("\x01n\x01h\x01c%2u\x01n\x01c: ", i + 1));
		if (multi)
			console.print((votes & (1 << i)) ? options.marked : options.unmarked);
		for (var j = 0; j < lines[i].length; j++) {
			if (j)
				console.print("\x01n\r\n" + format("%*s", indent, ""));
			var str = lines[i][j];
			var attr = highlighted ? options.selected_item_attr : "";
			if (attr)
				str += format("%*s", widest - console.strlen(str, poll.mode), "");
			select_item_print("\x01n\x01c" + attr + str + "\x01n", attr, mode, options.glint);
		}
	}

	function prompt()
	{
		var str = note;
		if (str === undefined) {
			if (multi)
				str = format(gettext("Mark up to %u (%u marked), ~@Quit@ or [Cast]: ", "ballot_mark"), max, votes_cast());
			else if (highlight >= 0)
				str = gettext("@Which@ answer, ~@Quit@ or [Vote]: ", "ballot_which_or_vote");
			else
				str = gettext("@Which@ answer or ~@Quit@: ", "ballot_which");
		}
		return "\r\n" + str;
	}

	function toggle(i)
	{
		highlight = i;
		note = undefined;
		if (!multi)	// Enter votes for the highlighted answer
			return;
		if (!(votes & (1 << i)) && votes_cast() >= max)
			note = format(gettext("Limit is %u: unmark one first, ~@Quit@ or [Cast]: ", "ballot_limit"), max);
		else
			votes ^= 1 << i;
	}

	var question_rows = Math.ceil((console.strlen(poll.question, poll.mode) + 20) / console.screen_columns);
	var sel = {
		count: count,
		current: -1,	// so that Enter alone doesn't vote
		header: print_header,
		prompt: prompt,
		print_item: print_answer,
		toggle: toggle,
		// Wrapped answers that don't all fit on the screen can't be scrolled
		no_clear: rows > count && rows + question_rows + 4 > console.screen_rows
	};
	while (bbs.online && !js.terminated) {
		var choice = select_item(sel);
		if (choice == -1)
			break;
		if (!multi && choice >= 0)
			return 1 << choice;
		if (votes)
			return votes;
		sel.current = Math.max(choice, -1);
		note = multi ? gettext("Mark an answer first, ~@Quit@ or [Cast]: ", "ballot_none_marked")
			: gettext("Choose an answer first or ~@Quit@: ", "ballot_none_chosen");
	}
	return 0;
}

var poll = read_poll(argv[0], parseInt(argv[1], 10));
if (poll === null || poll.answers.length < 1)
	exit(0);
exit(cast_ballot(poll, Math.min(Math.max(parseInt(argv[2], 10) || 1, 1), poll.answers.length)));
