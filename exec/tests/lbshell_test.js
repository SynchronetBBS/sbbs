// Run from exec with jsexec -n -C tests/lbshell_test.js
// Drive the actual File and Messages menus with simulated input and BBS calls.
require('sbbsdefs.js', 'SYS_CLOSED');
require('text.js', 'MsgSubj');
require('mouse_getkey.js', 'mouse_getkey');

function source(name)
{
	var file = new File(js.exec_dir + '../' + name);
	if (!file.open('r'))
		throw new Error(file.name);
	var text = file.read();
	file.close();
	return text;
}

function equal(actual, expected, message)
{
	if (actual !== expected)
		throw new Error(message + ': got ' + actual + ', expected ' + expected);
}

function test()
{
	var restrictPost = false;
	var input, calls, spec = 'test.txt', scanTime = null, match = 42;
	var done = false, menus_displayed = [], inputEnabled = true;
	var bars80 = new Array(81).join('-'), spaces80 = new Array(81).join(' ');
	var dir = {name:'Current', number:17, can_upload:true, can_download:true};
	var file_area = {
		lib_list:[{name:'First', dir_list:[{number:0}]},
			{name:'Second', dir_list:[dir, {number:42}]}],
		upload_dir:{number:23}, sysop_dir:{number:31}, user_dir:{number:57}
	};
	var sub = {name:'Current', number:5, can_post:false, scan_cfg:SCAN_CFG_TOYOU};
	var msg_area = {grp_list:[{name:'Group', sub_list:[sub,
		{number:6, scan_cfg:SCAN_CFG_NEW}, {number:8, scan_cfg:SCAN_CFG_TOYOU}]}]};
	function list(number, filespec, mode) {
		calls.push(Array.prototype.join.call(arguments, '/'));
		return number == match ? 1 : 0;
	}
	var bbs = {
		online:true, curlib:1, curdir:0, curgrp:0, cursub:0, new_file_time:1234567890,
		compare_ars:function(ars) { return restrictPost && ars == 'REST P'; },
		post_msg:function() { calls.push('post'); },
		text:function() { return ''; },
		get_filespec:function() { return spec; },
		get_newscantime:function() { return scanTime; },
		upload_file:function(number) { calls.push(number); },
		list_files:list, list_file_info:list,
		scan_posts:function(number, mode) {
			equal(mode, SCAN_TOYOU, 'Scan mode');
			calls.push(number);
			return true;
		},
		menu:function(name, mode) {
			equal(mode, P_NOERROR, 'Optional menu');
			calls.push(name);
			return true;
		}
	};
	function noop() {}
	var console = {
		screen_rows:25, term_supports:function() { return true; },
		gotoxy:noop, write:noop, putmsg:noop, mnemonics:noop,
		getnum:function() { return 0; },
		pause:function() { calls.push('pause'); }
	};
	function alert(message) { throw new Error(message); }
	function message_callback() {}
	function cleararea() {}
	function stop_menu_input() { inputEnabled = false; }
	function clear_screen() {}
	function draw_main() { calls.push('redraw'); }
	function start_menu_input() { inputEnabled = true; }
	function mouse_getkey() {
		equal(inputEnabled, true, 'Input restored before reading next key');
		if (!input.length)
			throw new Error('Unexpected read');
		return {key:input.shift(), mouse:null};
	}
	var shell = source('lbshell.js');
	eval(source('load/lightbar.js'));
	eval(shell.slice(shell.indexOf('function ShellLB()'), shell.indexOf('function Chatmenu()')));
	eval(shell.slice(shell.indexOf('function menu_opt('), shell.indexOf('function show_emailmenu(')));

	function run(menu, keys, expected) {
		input = (keys + KEY_ESC + (keys.length > 1 ? KEY_ESC : '')).split('');
		calls = [];
		menu();
		equal(input.length, 0, keys + ' consumed input');
		equal(menus_displayed.length, 0, keys + ' closed menus');
		equal(calls.join(','), expected, keys);
	}

	run(show_filemenu, 'US', '31,redraw');
	run(show_filemenu, 'UU', '57,redraw');
	run(show_filemenu, 'UD', '17,redraw');
	dir.can_upload = false;
	run(show_filemenu, 'UD', '23,redraw');
	run(show_filemenu, 'DN', '17/test.txt/' + FI_DOWNLOAD + ',redraw');
	run(show_filemenu, 'DU', '57/' + FI_USERXFER + ',redraw');
	delete file_area.user_dir;
	run(show_filemenu, 'DU', '');
	spec = null;
	['DN', 'FA', 'FL', 'FD', 'VC', 'VI'].forEach(function(keys) {
		run(show_filemenu, keys, 'redraw');
	});
	spec = '*';
	run(show_filemenu, 'DN', '17/*/' + FI_DOWNLOAD + ',redraw');
	run(show_filemenu, 'NN', 'redraw');
	equal(bbs.new_file_time, 1234567890, 'Cancelled scan date');
	scanTime = 0;
	run(show_filemenu, 'NN', 'redraw');
	equal(bbs.new_file_time, 0, 'Explicit zero scan date');
	spec = 'test.txt';
	run(show_filemenu, 'VC', '17/test.txt/' + FL_VIEW + ',42/test.txt/' + FL_VIEW + ',pause,redraw');
	run(show_filemenu, 'VI', '17/test.txt/' + FI_INFO + ',42/test.txt/' + FI_INFO + ',pause,redraw');
	match = 0;
	run(show_filemenu, 'VI', '17/test.txt/' + FI_INFO + ',42/test.txt/' + FI_INFO + ',0/test.txt/' + FI_INFO + ',pause,redraw');
	run(show_messagemenu, 'YG', '5,8,redraw');
	run(show_messagemenu, 'P', '');
	sub.can_post = true;
	run(show_messagemenu, 'P', 'post,redraw');
	restrictPost = true;
	run(show_messagemenu, 'P', '');
	run(show_filemenu, 'C', 'libs,dirs2,redraw');
	run(show_messagemenu, 'C', 'subs1,redraw');
}

test();
print('Passed: Lightbar file and message menus');
