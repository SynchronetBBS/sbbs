// Run from exec: jsexec -n -C tests/lightbar_gamepad_test.js
// Exercise the real input decoder and menus against a simulated SyncTERM.
var input = '', output = '';
var bbs = {online:true, mods:{ansiterm_lib:{}}, compare_ars:function() { return false; }};
var console = {
	cterm_version:2000, cterm_da:['0','7'], status:0, screen_rows:25,
	clear:function() {},
	term_supports:function() { return true; },
	gotoxy:function() {},
	write:function(s) {
		if (s.indexOf('\x1b[=') === 0)
			output += s;
	},
	inkey:function() {
		if (!input.length)
			throw new Error('Unexpected read');
		var key = input[0];
		input = input.slice(1);
		return key;
	},
	ungetkeys:function(s) { input = s + input; },
	ungetstr:function(s) { input += s; }
};
require('sbbsdefs.js', 'SYS_CLOSED');
require('nodedefs.js', 'NODE_WFC');
require('lightbar.js', 'Lightbar');
require('lightbar_gamepad.js', 'LightbarGamepad');

function equal(actual, expected, message)
{
	if (actual !== expected)
		throw new Error(message+': got '+actual+', expected '+expected);
}

function cleararea() {}
var file = new File(js.exec_dir+'../lbshell.js');
if (!file.open('r'))
	throw new Error(file.name);
var shell = file.read();
file.close();
function message_callback() {}
eval(shell.slice(shell.indexOf('function ShellLB()'), shell.indexOf('function top_bar(')));
eval(shell.slice(shell.indexOf('ShellLB.prototype.gamepad ='), shell.indexOf('var mainbar=')));
eval(shell.slice(shell.indexOf('function mouse_enable('), shell.indexOf('function clear_screen(')));

function report(s) { return '\x1b[='+s+'J'; }
function frame(s) { return report('3;1;'+s)+report('4;1'); }
function button(code, value) { return frame('1;'+code+';'+value); }
function axis(code, value) { return frame('3;'+code+';'+value); }

var main = new Mainbar();
var menu = new ShellLB();
for (var i = 0; i < 12; i++)
	menu.add('Item '+i, i);
menu.items[1].disabled = true;
equal(new Lightbar().gamepad, undefined, 'Ordinary lightbars do not opt in');
start_menu_input();
equal(output, '', 'No mode change without capability 9');
console.cterm_da = ['9'];
start_menu_input();
equal(output, '', 'Require a valid CTDA');
console.cterm_da = ['0','7','9'];
start_menu_input();
start_menu_input();
equal(output, '\x1b[=6h', 'Enable exactly once');
equal(main.gamepad, menu.gamepad, 'Shared across shell menus');

var attach = report('1;1;2;3');
var buttons = [304,305,310,311,544,545,546,547];
for (i = 0; i < buttons.length; i++)
	attach += report('2;1;1;'+buttons[i]+';0;1');
attach += report('2;1;3;0;65535;65534')+report('2;1;3;1;65535;65534')
	+report('2;1;3;16;1;2')+report('2;1;3;17;1;2');
input = attach+button(304,1)+report('6')+button(304,0)+button(547,1)
	+button(547,1)+button(547,0)+button(304,1);
equal(main.getval(), 'M', 'Ignore initial and repeated presses, move right and select');
input = button(304,1)+button(304,0)+button(310,1)+button(310,0)
	+report('3;1;1;545;1')+axis(17,2)+axis(17,0)+button(545,0)+button(305,1);
equal(menu.getval(), KEY_ESC, 'East backs out, shoulder does not invoke Ctrl-P');
equal(menu.current, 2, 'Hat and D-pad together move once and skip disabled item');
input = button(305,0)+axis(1,100)+axis(1,32768)+axis(1,30000)+axis(1,35000)+'\r';
equal(menu.getval(), 3, 'Stick dead zone and hysteresis');
input = axis(1,0)+axis(1,65535)+axis(1,0)+'\r';
equal(menu.getval(), 2, 'Negative stick direction and keyboard selection');
menu.max_height = 4;
input = button(311,1)+button(311,0)+'\r';
equal(menu.getval(), 6, 'Right shoulder pages down');
menu.hotkeys = menu.hotkeys.replace(KEY_PAGEUP, '');
input = button(310,1)+button(310,0)+'\r';
equal(menu.getval(), 2, 'Left shoulder pages up');
input = report('3;1;1;304;1')+report('5;1')+report('4;1')+button(305,1)
	+report('3;1;1;304;99999999999')+report('4;1;1')+'\x1b[<0;2;4M';
equal(menu.getval(), 3, 'Removal drops pending frame, mouse still works');
input = report('6')+attach+report('4;1')+axis(0,65535);
equal(menu.getval(), KEY_LEFT, 'Hotplug and shell hotkey');

output = '';
input = button(304,0)+'ab'+axis(1,300)+'\x1b[=6;2$yc';
stop_menu_input();
stop_menu_input();
equal(output, '\x1b[=6l\x1b[=6$p', 'Disable and query exactly once');
equal(input, 'abc', 'Only keyboard input reaches the next program');
equal(console.mouse_mode, MOUSE_MODE_OFF, 'Mouse disabled too');
input = '';
start_menu_input();
input = button(305,1)+attach+button(304,1)+button(304,0)+button(305,1);
equal(menu.getval(), KEY_ESC, 'Fresh inventory after return, held select ignored');
input = '\x1b[=6;2$y';
stop_menu_input();
equal(input, '', 'No report bytes left');

// Run the shell's actual Externals loop and log off after the door returns.
function test_door()
{
	var bars80 = new Array(81).join('-');
	var menus_displayed = [];
	var xtrn_area = {sec_list:[{name:'Games', prog_list:[{name:'Door', number:42, can_access:true}]}]};
	function clear_screen() {}
	function draw_main() {}
	eval(shell.slice(shell.indexOf('function setup_xtrn_menu('), shell.indexOf('function Infomenu()')));
	output = '';
	input = 'x1'+attach+report('4;1')+button(304,1)+button(304,0)+'\x1b[=6;2$y';
	bbs.exec_xtrn = function(number) {
		equal(number, 42, 'Selected door');
		equal(output, '\x1b[=6h\x1b[=6l\x1b[=6$p', 'Reporting disabled before door');
		equal(input, '', 'Door receives no controller reports');
		equal(console.mouse_mode, MOUSE_MODE_OFF, 'Door receives no mouse reports');
		output = '';
		input = attach+button(304,1)+button(305,1)+button(305,0)+button(305,1)+'g\x1b[=6;2$y';
	};
	bbs.logoff = function() {
		equal(output, '\x1b[=6h\x1b[=6l\x1b[=6$p', 'Reporting resumed after door and disabled on logoff');
		bbs.online = false;
	};
	eval(shell.slice(shell.indexOf('var mainbar='), shell.indexOf('function todone_getfiles(')));
	equal(bbs.online, false, 'Returned to the main bar and logged off');
}
test_door();
print('Passed: Lightbar controller input and lbshell handoffs');
