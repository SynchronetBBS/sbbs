// As many systems as fit on the screen (up to 12), so the list ends the logoff screen without a pause
var rows = console.screen_rows - console.line_counter - 2;
if (rows > 0)
	load('sbbslist.js', 'randomize', 'list=' + Math.min(rows, 12), '-quiet', '-format=1'
		, '-filter=software.substr(0,10).toLowerCase()=="synchronet" && name!="' + system.name + '"');
