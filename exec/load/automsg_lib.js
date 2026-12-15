// Auto-message files: the message itself (data/msgs/automsg.msg) and who
// wrote it and when (data/msgs/automsg.ini). An auto.msg from an earlier
// version (which has its author and date inside it) is still shown when
// there's no newer message.
// @format.tab-size 4, @format.use-tabs true

"use strict";

require("sbbsdefs.js", "P_NOERROR");

var automsg_lib = {
	msg_file: system.data_dir + "msgs/automsg.msg",
	ini_file: system.data_dir + "msgs/automsg.ini",
	legacy_file: system.data_dir + "msgs/auto.msg",

	// Returns { text, author, anonymous, number, time, replaced } (see about(),
	// but with "Anonymous" as an anonymous author), or { text, legacy: true },
	// or null when there's no auto-message
	read: function () {
		var legacy = !file_exists(this.msg_file);
		var f = new File(legacy ? this.legacy_file : this.msg_file);
		if (!f.open("r"))
			return null;
		var text = f.read();
		f.close();
		if (!text)
			return null;
		if (legacy)
			return { text: text, legacy: true };
		var info = this.about();
		info.text = text;
		if (info.anonymous)
			info.author = (typeof bbs == "object") ? bbs.text(bbs.text.Anonymous) : "Anonymous";
		return info;
	},

	// The current auto-message's { author, number, anonymous, time } (the real
	// author, even if anonymous) and the one it replaced, if known: { author,
	// number, anonymous, time }, or { time } for an old auto.msg
	about: function () {
		var info = { time: file_date(this.msg_file), author: "", number: 0, anonymous: false, replaced: null };
		var f = new File(this.ini_file);
		if (f.open("r")) {
			info.author = f.iniGetValue(null, "author", "");
			info.number = f.iniGetValue(null, "number", 0);
			info.anonymous = f.iniGetValue(null, "anonymous", false);
			// Older files have no time: the message file's time stamp is used
			info.time = Math.floor(f.iniGetValue(null, "time", new Date(info.time * 1000)).getTime() / 1000);
			var replaced = f.iniGetObject("replaced");
			if (replaced && replaced.time !== undefined)
				info.replaced = {
					author: replaced.author,
					number: replaced.number,
					anonymous: replaced.anonymous,
					time: Math.floor(f.iniGetValue("replaced", "time", new Date(0)).getTime() / 1000)
				};
			f.close();
		}
		return info;
	},

	// Saves a new auto-message; false on failure (with an alert)
	write: function (text, anonymous, backup_level) {
		// The auto-message this one replaces
		var replaced = null;
		if (file_exists(this.msg_file))
			replaced = this.about();
		else if (file_exists(this.legacy_file))
			replaced = { time: file_date(this.legacy_file) };
		if (typeof backup_level == "number") {
			// The author with the text (automsg.N.ini with automsg.N.msg); an old
			// auto.msg joins its earlier backups (auto.N.msg) before it's removed
			if (file_exists(this.msg_file)) {
				file_backup(this.msg_file, backup_level);
				file_backup(this.ini_file, backup_level);
			}
			if (file_exists(this.legacy_file))
				file_backup(this.legacy_file, backup_level);
		}
		var f = new File(this.msg_file);
		if (!f.open("w")) {
			alert("Error " + f.error + " opening " + f.name);
			return false;
		}
		f.write(text);
		f.close();
		f = new File(this.ini_file);
		if (!f.open("w+")) {
			alert("Error " + f.error + " opening " + f.name);
			return false;
		}
		f.iniSetValue(null, "author", user.alias);
		f.iniSetValue(null, "number", user.number);
		f.iniSetValue(null, "anonymous", Boolean(anonymous));
		f.iniSetValue(null, "time", new Date());
		if (replaced) {
			if (replaced.author !== undefined) {
				f.iniSetValue("replaced", "author", replaced.author);
				f.iniSetValue("replaced", "number", replaced.number);
				f.iniSetValue("replaced", "anonymous", replaced.anonymous);
			}
			f.iniSetValue("replaced", "time", new Date(replaced.time * 1000));
		}
		f.close();
		file_remove(this.legacy_file);
		return true;
	},

	remove: function () {
		file_remove(this.msg_file);
		file_remove(this.ini_file);
		file_remove(this.legacy_file);
	},

	// The date/time 't', in full if it fits in 'width' columns, else the short
	// date with hh:mm (and "pm", or "p" if that won't fit either)
	date: function (t, width) {
		var str = system.timestr(t);
		if (width === undefined || str.length <= width)
			return str;
		var tm = new Date(t * 1000);
		var hour = tm.getHours();
		var ampm = "";
		if (!(system.settings & SYS_MILITARY)) {
			ampm = (typeof bbs == "object") ? bbs.text(hour >= 12 ? bbs.text.PM : bbs.text.AM) : (hour >= 12 ? "pm" : "am");
			ampm = ampm.replace(/^\s+|\s+$/g, "");
			hour = (hour % 12) || 12;
		}
		str = system.datestr(t) + format(" %02u:%02u", hour, tm.getMinutes());
		if (str.length + ampm.length > width)
			ampm = ampm.substr(0, 1);
		return str + ampm;
	},

	// A plain-text heading, for services that send the message as text
	heading: function (info) {
		if (info.legacy)
			return "";
		return "Auto-message by " + info.author + " on " + this.date(info.time) + "\r\n\r\n";
	},

	// Displays the auto-message to the terminal user; false if there's none.
	// A sysop's text/menu/automsghdr.* replaces the built-in heading:
	// @JS:author@, @JS:date@ and @JS:number@ show what they say.
	// center_heading: center the heading (or the automsghdr file) on the screen.
	show: function (pmode, center_heading) {
		var info = this.read();
		if (!info)
			return false;
		if (info.legacy) {
			console.printfile(this.legacy_file, pmode);
			return true;
		}
		var cols = console.screen_columns - 1;
		var author = info.author;
		if (bbs.menu_exists("automsghdr")) {
			bbs.menu("automsghdr", P_NOERROR | (center_heading ? P_CENTER : 0)
				, { author: author, number: info.number
				, date: this.date(info.time, cols) });
		} else {
			// The author in a tab box, the date beside it if it fits, else under it
			var box = 1 + author.length + 4;
			var date = this.date(info.time, cols - box - 1);
			var beside = box + 1 + date.length <= cols;
			var below = beside ? "" : this.date(info.time, cols - 1);
			var margin = " ";
			if (center_heading) {
				var width = beside ? box + date.length : Math.max(box - 1, below.length);
				margin = format("%*s", Math.max(0, Math.floor((console.screen_columns - width) / 2)), "");
			}
			var line = new Array(author.length + 3).join("\xc4");
			console.print(margin + "\x01n\x01b\x01h\xda" + line + "\xbf\r\n");
			console.print(margin + "\xb3 \x01y" + author + " \x01b\xb3");
			if (beside)
				console.print(" \x01n\x01c" + date);
			console.print("\r\n" + margin + "\x01h\x01b\xc0" + line + "\xd9\x01n\r\n");
			if (!beside)
				console.print(margin + "\x01c" + below + "\x01n\r\n");
		}
		// The heading ends its own line: no line break before the message
		if (console.current_column > 0)
			console.crlf();
		console.printfile(this.msg_file, pmode | P_NOCRLF);
		return true;
	}
};
