/* Web index of the file areas (FileIndexScript)
 *
 * Lists libraries, directories and files as plain links: the files themselves
 * are sent by the Web Server, which does all the access checks, credits and
 * accounting.  The pages need no client-side script nor external resources.
 *
 * Query strings:
 *   sort=N    sort the files of a directory (see FileBase.SORT)
 *   page=N    page of a directory's files
 *   ext=1     show the extended descriptions
 *   view=F    view the contents of a file (archive or image)
 *   file=F    details of a file
 *   new=N     files added in the last N days
 *   search=T  files with T in their name or description
 *   login     handled by the Web Server: asks for a password
 * new and search cover what's below the requested path: a directory, a library
 * or all of them.
 *
 * Options: ctrl/modopts/webfileindex.ini
 * Site content, looked for in the virtual host's directory of the web root (if
 * it has one) and then in the web root itself:
 *   webfileindex_header.html  HTML for the top of each page
 *   webfileindex_footer.html  HTML for the bottom of each page
 *   webfileindex.css          style rules, added after the default ones
 */

var start = new Date();

require("file_size.js", "file_size_float");
var contents = load({}, "filecontents_lib.js");
var options = load("modopts.js", "webfileindex") || {};
var page_size = option_num("page_size", 100);
var max_results = option_num("max_results", 500);
var new_days = option_num("new_days", 30);
var vs15 = "&#xFE0E;";
var dir_icon = "&#x1F4C1;";
var lib_icon = "&#x1F5C4;";
var image_icon = "&#x1F5BC;";
var info_icon = "&#x2139;" + vs15;
var archive_icon = "&#x1F50E;" + vs15;

function option_num(name, def)
{
	var val = parseInt(options[name], 10);
	return val > 0 ? val : def;
}

// The value of a query string key, or undefined
function query(name)
{
	var val = http_request.query[name];
	return val === undefined ? undefined : String(val[0]);
}

/* Text for a page (or a double-quoted attribute): only what HTML requires is
   escaped, so markup, ANSI sequences and such in it are shown, not rendered.
   Text that is valid UTF-8 is taken as that and any other as CP437, the same
   test newsutil.js applies to a message body. */
function html_text(str)
{
	var html = html_encode(String(str), false, false, false, false);

	if(str_is_utf8(str))
		return html;
	return utf8_encode(html);
}

// Encode a name, byte for byte, for use in a URL
function url_name(str)
{
	return String(str).replace(/[^A-Za-z0-9_.~-]/g, function(ch) {
		return format("%%%02X", ch.charCodeAt(0) & 0xff);
	});
}

function url_path(vpath)
{
	return file_area.web_vpath_prefix + vpath.split('/').map(url_name).join('/');
}

/* The path of a directory below the prefix.  Not its 'vpath': for one with a
   virtual shortcut that's the shortcut, which is only valid in the web root. */
function dir_path(dir)
{
	return file_area.lib[dir.lib_name].vdir + "/" + dir.vdir + "/";
}

function link(html, url, attr)
{
	return '<a href="' + url + '"' + (attr ? ' ' + attr : '') + '>' + html + '</a>';
}

/* Can the visitor access this directory?
   A web server older than this script reports everything as accessible when
   the visitor isn't logged in, so check the requirements here too. */
function can_access(dir)
{
	if(!dir.can_access)
		return false;
	return Boolean(user.number) || (meets(file_area.lib[dir.lib_name].ars) && meets(dir.ars));
}

// Does the visitor meet these access requirements? (each is checked only once)
var ars_met = {};
function meets(ars)
{
	if(!ars)
		return true;
	if(ars_met[ars] === undefined)
		ars_met[ars] = user.compare_ars(ars);
	return ars_met[ars];
}

// The path of one of the site's own content files, or undefined
function site_file(name)
{
	var root = backslash(web_root_dir);
	var paths = [root + name];
	var host = String(http_request.vhost || "");
	// The name is from the request: use it in a path only if it's a plain one
	if(/^[a-z0-9_-]+(\.[a-z0-9_-]+)*$/i.test(host))
		paths.unshift(root + host + "/" + name);
	for(var i = 0; i < paths.length; ++i) {
		if(file_exists(paths[i]))
			return paths[i];
	}
	return undefined;
}

function site_content(name)
{
	var path = site_file(name);
	if(!path)
		return "";
	var file = new File(path);
	if(!file.open("rb"))
		return "";
	var text = file.read();
	file.close();
	return text || "";
}

function header(title)
{
	title = html_text(system.name + " " + title);
	writeln('<!DOCTYPE html>');
	writeln('<html lang="en">');
	writeln('<head>');
	writeln('<meta charset="utf-8">');
	writeln('<meta name="viewport" content="width=device-width, initial-scale=1">');
	writeln('<title>' + title + '</title>');
	writeln('<style>');
	writeln(':root { color-scheme: light dark; }');
	writeln('body { font-family: system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue","Noto Sans","Liberation Sans",Arial,sans-serif,"Apple Color Emoji","Segoe UI Emoji","Segoe UI Symbol","Noto Color Emoji"; }');
	writeln('a { text-decoration: none; }');
	writeln('a:hover { text-decoration: underline; }');
	writeln('ul.areas { list-style: none; }');
	writeln('form { margin: .5rem 0; }');
	writeln('div.table-container { overflow-x: auto; }');
	writeln('table { border-collapse: collapse; }');
	writeln('th, td { padding: .5rem; text-align: left; vertical-align: top; }');
	writeln('tbody > tr { border-top: 1px solid silver; }');
	writeln('tbody > tr:nth-child(even) { background-color: whitesmoke; }');
	writeln('.num { text-align: right; white-space: nowrap; }');
	writeln('.hash { font-family: monospace; overflow-wrap: anywhere; }');
	writeln('.extdesc { margin-top: .5rem; white-space: pre; line-height: 1; font-family: monospace; overflow-x: auto; }');
	writeln('summary { cursor: pointer; }');
	writeln('img.view { max-width: 100%; height: auto; }');
	writeln('.pager { display: flex; flex-wrap: wrap; gap: .5rem 1.5rem; align-items: center; margin: 1rem 0; }');
	writeln('.pager nav { display: flex; flex-wrap: wrap; gap: .25rem; }');
	writeln('.pager nav > * { padding: .25rem .6rem; border: 1px solid silver; border-radius: .25rem; }');
	writeln('.pager nav > b { color: white; background-color: #0B5CAD; border-color: #0B5CAD; }');
	writeln('.pager nav > .off { opacity: .5; border-color: transparent; }');
	writeln('@media (prefers-color-scheme: dark) { body { color: #FAFAFA; background-color: #0A0A0A; } a { color: #FAFAFA; font-weight: bold; } tbody > tr:nth-child(even) { background-color: #2A2A2A; } tbody > tr { border-color: #1F1F1F; } }');
	write(site_content("webfileindex.css"));
	writeln('</style>');
	writeln('</head>');
	writeln('<body>');
	write(site_content("webfileindex_header.html"));
	writeln('<h1>' + title + '</h1>');
}

function footer()
{
	var now = new Date();
	writeln('<p>Dynamically generated in ' + (now.valueOf() - start.valueOf()) + ' milliseconds by '
		+ link(html_text(server.version), "http://www.synchro.net") + '<br>' + now + '</p>');
	write(site_content("webfileindex_footer.html"));
	writeln('</body>');
	writeln('</html>');
}

function root_link()
{
	return link("root", file_area.web_vpath_prefix);
}

function lib_link(name)
{
	var lib = file_area.lib[name];
	return link(html_text(lib.description), url_path(lib.vdir + "/"));
}

function dir_link(dir)
{
	return link(html_text(dir.description), url_path(dir_path(dir)));
}

// Links to the levels above (and optionally, including) a library or directory
function breadcrumbs(lib, dir)
{
	var list = ["[" + root_link() + "]"];
	if(lib !== undefined)
		list.push(lib_link(lib));
	if(dir !== undefined)
		list.push(dir_link(dir));
	writeln('<p>' + list.join(" / ") + '</p>');
}

function login_url()
{
	/* Always the root, since a browser may send its credentials only for the
	   path it was asked for them at, and what's below that. */
	return file_area.web_vpath_prefix + '?login';
}

/* A visitor who has not logged in is shown only what anyone may access:
   offer a login when that left something out (of the library, if given). */
function login_link(lib)
{
	if(user.number)
		return;
	for(var d in file_area.dir) {
		var dir = file_area.dir[d];
		if(lib !== undefined && dir.lib_name != lib)
			continue;
		if(!can_access(dir)) {
			writeln('<p>' + link("Log in to see more", login_url(), 'rel="nofollow"') + '</p>');
			return;
		}
	}
}

/* Reading every directory of a library (or of them all) takes a while, so
   it's only for users who have logged in, unless the sysop allows others. */
function can_scan()
{
	return http_request.dir !== undefined || Boolean(user.number) || options.anonymous_scan === true;
}

// Search form and link to the new files of the current path
function scan_form(text)
{
	if(!can_scan())
		return;
	writeln('<form method="get">');
	writeln('<input type="search" name="search" aria-label="Search for" required value="' + html_text(text || "") + '">');
	writeln('<button type="submit">Search</button>');
	writeln(link("New files", "?new=" + new_days, 'rel="nofollow"'));
	writeln('</form>');
}

/* Named to avoid shadowing the file_size() and file_date() globals, which
   take a path and return a number; these take a file object and return
   HTML.  Any library loaded here would otherwise get these instead. */
function file_size_cell(file)
{
	var size = file_size_float(file.size, 1, 1);

	if(file.sha1 === undefined)
		return size;
	return '<span title="SHA1: ' + file.sha1 + '">' + size + '</span>';
}

// e.g. "9.2M (9626550) bytes"
function file_size_exact(size)
{
	if(size < 1024)
		return size + " bytes";
	return file_size_float(size, 1, 1) + " (" + size + ") bytes";
}

function file_date_cell(file)
{
	if(!file.added)
		return "";
	return '<span title="' + system.timestr(file.added) + '">'
		+ strftime("%b %d, %Y", file.added) + '</span>';
}

function extdesc_html(file)
{
	return '<div class="extdesc">'
		+ html_text(file.extdesc.replace(/\x01\//g, "\n").replace(/\x01./g, '')) + '</div>';
}

function file_desc_cell(file, open)
{
	var desc = html_text(file.desc || '');
	if(!file.extdesc)
		return desc;
	if(!desc)
		desc = 'Description';
	return '<details' + (open ? ' open' : '') + '><summary>' + desc + '</summary>' + extdesc_html(file) + '</details>';
}

/* A table of files.  Each has a 'dir' property when from more than one
   directory.  'heading' returns the HTML of a column heading. */
function file_table(list, heading, open)
{
	var show_dir = list.length && list[0].dir !== undefined;

	writeln('<div class="table-container">');
	writeln('<table>');
	writeln('<thead><tr><th></th><th>' + heading("Name") + '</th><th class="num">' + heading("Size")
		+ '</th><th class="num">' + heading("Date") + '</th>'
		+ (show_dir ? '<th>Directory</th>' : '') + '<th>Description</th></tr></thead>');
	writeln('<tbody>');
	for(var i = 0; i < list.length; ++i) {
		var f = list[i];
		var url = f.dir ? url_path(dir_path(f.dir)) : "";
		var name = url_name(f.name);
		var view_icon = viewable_file(f.name);
		writeln('<tr><td class="num">' + link(info_icon, url + "?file=" + name, 'title="Details" rel="nofollow"')
			+ (view_icon ? " " + link(view_icon, url + "?view=" + name, 'title="View" rel="nofollow"') : "") + '</td>'
			+ '<td>' + link(html_text(f.name).bold(), (url || "./") + name, 'title="Download"') + '</td>'
			+ '<td class="num">' + file_size_cell(f) + '</td>'
			+ '<td class="num">' + file_date_cell(f) + '</td>'
			+ (f.dir ? '<td>' + dir_link(f.dir) + '</td>' : '')
			+ '<td>' + file_desc_cell(f, open) + '</td></tr>');
	}
	writeln('</tbody>');
	writeln('</table>');
	writeln('</div>');
}

/* What a listing was made from: it's the same page while this is.  Files
   deleted from (or put back in) the directory itself change its date. */
function listing_tag(dir)
{
	var parts = [user.number, dir.update_time, dir.files, file_date(dir.path)];
	[js.exec_dir + "webfileindex.ssjs", system.ctrl_dir + "file.ini", system.ctrl_dir + "main.ini"
		, system.ctrl_dir + "modopts/webfileindex.ini", file_cfgname(system.ctrl_dir, "modopts.ini")
		, site_file("webfileindex.css"), site_file("webfileindex_header.html"), site_file("webfileindex_footer.html")
	].forEach(function(path) {
		parts.push(path ? file_date(path) : 0);
	});
	return 'W/"' + md5_calc(parts.join(), /* hex: */true) + '"';
}

// Answer a conditional request for a page that has not changed since
function not_modified(tag)
{
	http_reply.header["ETag"] = tag;
	http_reply.header["Cache-Control"] = "private, no-cache";
	var match = http_request.header["if-none-match"];
	if(!match || String(match).indexOf(tag) < 0)
		return false;
	http_reply.status = "304 Not Modified";
	return true;
}

// The sort orders of each column: the first is used unless already in effect
var sort_columns = {
	"Name": [FileBase.SORT.NAME_AI, FileBase.SORT.NAME_DI],
	"Size": [FileBase.SORT.SIZE_D, FileBase.SORT.SIZE_A],
	"Date": [FileBase.SORT.DATE_D, FileBase.SORT.DATE_A]
};

/* Links to the previous and next pages, the first and last, and those around
   the current one.  'url' returns the URL of a page number. */
function page_links(page, pages, url)
{
	function step(text, num, rel)
	{
		if(num < 1 || num > pages)
			return '<span class="off">' + text + '</span>';
		return link(text, url(num), 'rel="' + rel + '"');
	}
	var html = step("&lsaquo; Previous", page - 1, "prev");
	var last = 0;
	for(var i = 1; i <= pages; ++i) {
		if(i > 1 && i < pages && Math.abs(i - page) > 2)
			continue;
		if(i > last + 1)
			html += '<span class="off">&hellip;</span>';
		html += i == page ? '<b aria-current="page">' + i + '</b>' : link(i, url(i));
		last = i;
	}
	return '<nav aria-label="Pages">' + html + step("Next &rsaquo;", page + 1, "next") + '</nav>';
}

// Listing files in a directory
function dir_index(code)
{
	var dir = file_area.dir[code];

	if(not_modified(listing_tag(dir)))
		return;

	var fb = new FileBase(dir.code);
	if(!fb.open()) {
		http_reply.status = "500 Internal Server Error";
		log(LOG_WARNING, "Error " + fb.error + " opening directory: " + dir.code);
		message_page("Error opening this directory.");
		return;
	}
	var sort = parseInt(query("sort"), 10);
	var sorted = false;
	for(var s in FileBase.SORT) {
		if(FileBase.SORT[s] === sort)
			sorted = true;
	}
	if(!sorted)
		sort = dir.sort;
	var list = fb.get_list(FileBase.DETAIL.EXTENDED, true, sort).filter(function(f) { return f.size > 0; });
	fb.close();

	var ext = query("ext") == "1";
	var pages = Math.max(1, Math.ceil(list.length / page_size));
	var page = Math.min(Math.max(parseInt(query("page"), 10) || 1, 1), pages);
	var first = (page - 1) * page_size;

	function url(page, sort, ext)
	{
		var parts = [];
		if(sort !== undefined)
			parts.push("sort=" + sort);
		if(page > 1)
			parts.push("page=" + page);
		if(ext)
			parts.push("ext=1");
		return parts.length ? "?" + parts.join("&amp;") : "./";
	}
	var cur_sort = sorted ? sort : undefined;

	header(dir.description);
	breadcrumbs(dir.lib_name);
	scan_form();
	writeln('<p>' + link(ext ? "Hide extended descriptions" : "Show extended descriptions"
		, url(page, cur_sort, !ext), 'rel="nofollow"') + '</p>');
	var pager = '<div class="pager">' + (pages > 1 ? page_links(page, pages, function(num) { return url(num, cur_sort, ext); })
		+ format("<span>Files %u to %u of %u</span>", first + 1, Math.min(first + page_size, list.length), list.length)
		: '<span>' + list.length + ' files</span>') + '</div>\n';
	if(pages > 1)
		write(pager);
	file_table(list.slice(first, first + page_size), function(name) {
		var order = sort_columns[name];
		var i = order.indexOf(sort);
		return link(name, url(1, order[i == 0 ? 1 : 0], ext), 'rel="nofollow"')
			+ (i < 0 ? "" : (order[i] == FileBase.SORT.NAME_AI || order[i] == FileBase.SORT.SIZE_A
				|| order[i] == FileBase.SORT.DATE_A) ? " &#x25B2;" : " &#x25BC;");
	}, ext);
	write(pager);
}

// The directories below the current path that the visitor can access
function scan_dirs()
{
	var list = [];
	for(var d in file_area.dir) {
		var dir = file_area.dir[d];
		if(http_request.dir !== undefined ? dir.code != http_request.dir
			: http_request.lib !== undefined && dir.lib_name != http_request.lib)
			continue;
		if(can_access(dir))
			list.push(dir);
	}
	return list;
}

/* List the files of the current path that 'match' returns true for,
   newest first */
function scan_index(title, text, since, match)
{
	if(!can_scan()) {
		http_reply.status = "403 Forbidden";
		message_page(link("Log in", login_url(), 'rel="nofollow"') + " to search or list the new files of more than one directory.");
		return;
	}
	var found = [];
	var more = false;
	var dirs = scan_dirs();

	// Keep only the newest files found
	function trim() {
		found.sort(function(a, b) { return b.added - a.added; });
		if(found.length > max_results) {
			more = true;
			found.length = max_results;
		}
	}
	for(var i = 0; i < dirs.length; ++i) {
		if(since && dirs[i].update_time < since)
			continue;
		var fb = new FileBase(dirs[i].code);
		if(!fb.open())
			continue;
		var list = fb.get_list(FileBase.DETAIL.EXTENDED, since, true, FileBase.SORT.DATE_D);
		fb.close();
		for(var j = 0; j < list.length; ++j) {
			if(list[j].size <= 0 || !match(list[j]))
				continue;
			list[j].dir = dirs[i];
			found.push(list[j]);
		}
		if(found.length > max_results * 2)
			trim();
	}
	trim();
	header(title);
	breadcrumbs(http_request.lib, http_request.dir === undefined ? undefined : file_area.dir[http_request.dir]);
	scan_form(text);
	if(found.length)
		file_table(found, function(name) { return name; }, false);
	writeln('<p>' + (more ? 'Only the newest ' + found.length + ' files found are listed'
		: found.length + ' files found') + '</p>');
}

function new_index(days)
{
	days = Math.min(parseInt(days, 10) || new_days, 3650);
	if(days < 1)
		days = new_days;
	scan_index("Files added in the last " + days + " days", "", time() - days * 24 * 60 * 60, function() { return true; });
}

function search_index(text)
{
	// Names and descriptions are usually CP437, while browsers send UTF-8
	var words = [text.toLowerCase()];
	if(str_is_utf8(text))
		words.push(utf8_decode(text).toLowerCase());
	scan_index("Files matching: " + text, text, 0, function(file) {
		var str = [file.name, file.desc || "", file.extdesc || ""].join("\n").toLowerCase();
		return words.some(function(word) { return str.indexOf(word) >= 0; });
	});
}

// Listing the directories of a library
function lib_index(lib)
{
	header(file_area.lib[lib].description);
	breadcrumbs();
	scan_form();
	writeln('<ul class="areas">');
	for(var d in file_area.dir) {
		var dir = file_area.dir[d];
		if(dir.lib_name != lib || !can_access(dir))
			continue;
		writeln('<li>' + dir_icon + " " + link(html_text(dir.name).bold(), url_path(dir_path(dir))) + '</li>');
	}
	writeln('</ul>');
	login_link(lib);
}

function get_dir_desc(vpath)
{
	for(var i in file_area.dir) {
		var dir = file_area.dir[i];
		if((file_area.web_vpath_prefix + dir_path(dir)).toLowerCase() == vpath.toLowerCase())
			return can_access(dir) ? dir.description : null;
	}
	return null;
}

// List configured aliases to directories as shortcuts
function shortcuts()
{
	var dir = {};
	for(var i in file_area.dir) {
		if(file_area.dir[i].vshortcut && can_access(file_area.dir[i]))
			dir['/' + file_area.dir[i].vshortcut + '/'] = file_area.dir[i].description;
	}
	var file = new File(system.ctrl_dir + "web_alias.ini");
	if(file.open("r")) {
		var list = file.iniGetObject();
		file.close();
		for(var i in list) {
			var desc = get_dir_desc(String(list[i]));
			if(desc)
				dir[i] = desc;
		}
	}
	if(!Object.keys(dir).length)
		return;
	writeln('<h2>Directories</h2>');
	writeln('<ul class="areas">');
	for(var i in dir)
		writeln('<li>' + dir_icon + " " + link(html_text(dir[i]).bold(), i.split('/').map(url_name).join('/')) + '</li>');
	writeln('</ul>');
}

// Listing all libraries
function root_index()
{
	header("File Areas");
	scan_form();
	shortcuts();
	writeln('<h2>Libraries</h2>');
	writeln('<ul class="areas">');
	var libs = {};
	for(var d in file_area.dir) {
		if(can_access(file_area.dir[d]))
			libs[file_area.dir[d].lib_name] = true;
	}
	for(var l in file_area.lib_list) {
		var lib = file_area.lib_list[l];
		if(libs[lib.name])
			writeln('<li>' + lib_icon + " " + link(html_text(lib.description).bold(), url_path(lib.vdir + "/")) + '</li>');
	}
	writeln('</ul>');
	login_link();
}

// A page with just a message (HTML)
function message_page(html)
{
	var dir = http_request.dir === undefined ? undefined : file_area.dir[http_request.dir];
	header("File Areas");
	breadcrumbs(http_request.lib, dir);
	writeln('<p>' + html + '</p>');
}

function file_type(filename)
{
	var ext = file_getext(filename);
	if(ext)
		ext = ext.toLowerCase().slice(1);
	return ext;
}

function archive_file(filename)
{
	/* Defer to the library rather than keeping a second list of extensions
	   here.  Some of them ('arc', 'arj', 'zoo') are listed by an external tool
	   rather than libarchive; on a host without one the view reports that
	   rather than rendering a listing. */
	return contents.is_archive(filename);
}

function image_file(filename)
{
	var ext = file_type(filename);
	return ['jpg', 'jpeg', 'png', 'gif'].indexOf(ext) >= 0;
}

function viewable_file(filename)
{
	if(archive_file(filename))
		return archive_icon;
	if(image_file(filename))
		return image_icon;
	return false;
}

/* The viewable files before and after a file in its directory.  The names in
   this list are as indexed: long ones are shortened, but still good to use. */
function nav_file(code, filename)
{
	var ret = {};
	var fb = new FileBase(code);
	if(!fb.open())
		return null;
	var names = fb.get_names();
	fb.close();
	filename = fb.get_name(filename);
	var list = names.filter(viewable_file);
	for(var i = 0; i < list.length; ++i) {
		if(list[i] == filename) {
			if(i)
				ret.prev = list[i - 1];
			if(i + 1 < list.length)
				ret.next = list[i + 1];
			return ret;
		}
	}
	return null;
}

function nav_links(nav)
{
	var left =
		'<svg xmlns="http://www.w3.org/2000/svg" width="15px" height="15px" viewBox="0 0 16 16" fill="none">' +
		'<title>Previous file</title>' +
		'<path d="M8 10L8 14L6 14L-2.62268e-07 8L6 2L8 2L8 6L16 6L16 10L8 10Z" fill="currentColor"/>' +
		'</svg>';
	var right =
		'<svg xmlns="http://www.w3.org/2000/svg" width="15px" height="15px" viewBox="0 0 16 16" fill="none">' +
		'<title>Next file</title>' +
		'<path d="M8 6L8 2L10 2L16 8L10 14L8 14L8 10L-1.74845e-07 10L-3.01991e-07 6L8 6Z" fill="currentColor"/>' +
		'</svg>';
	var result = '';
	if(nav && nav.prev)
		result += link(left, "?view=" + url_name(nav.prev)) + " ";
	if(nav && nav.next)
		result += link(right, "?view=" + url_name(nav.next));
	return result;
}

// The metadata of a file in a directory, or null
function get_file(code, name)
{
	var fb = new FileBase(code);
	if(!fb.open())
		return null;
	// 'anon' is only reliable at the maximum detail (before v3.22)
	var file = fb.get(name, FileBase.DETAIL.MAX);
	fb.close();
	return file;
}

function file_not_found()
{
	http_reply.status = "404 Not Found";
	message_page("No such file in this directory.");
}

// Details of a file
function file_info(filename)
{
	var dir = file_area.dir[http_request.dir];
	var file = get_file(http_request.dir, filename);
	if(!file) {
		file_not_found();
		return;
	}
	header(file.name);
	breadcrumbs(dir.lib_name, dir);

	function row(name, html, cls)
	{
		if(html)
			writeln('<tr><th>' + name + '</th><td' + (cls ? ' class="' + cls + '"' : '') + '>' + html + '</td></tr>');
	}
	writeln('<table>');
	writeln('<tbody>');
	row("Description", html_text(file.desc || ""));
	row("Size", file.size > 0 ? file_size_exact(file.size) : "Not available");
	if(file.cost > 0 && !dir.is_exempt)
		row("Cost", file.cost + " credits");
	if(user.number) // user names aren't for the public (nor crawlers)
		row("Uploaded by", file.anon ? "Anonymous" : html_text(file.from || ""));
	row("Added", file.added ? system.timestr(file.added) : "");
	row("File date", file.time > 0 ? system.timestr(file.time) : "");
	row("Downloaded", (file.times_downloaded || 0) + " times"
		+ (file.last_downloaded ? ", last on " + system.timestr(file.last_downloaded) : ""));
	row("MD5", file.md5, "hash");
	row("SHA-1", file.sha1, "hash");
	writeln('</tbody>');
	writeln('</table>');
	if(file.extdesc)
		writeln(extdesc_html(file));
	writeln('<p>' + (file.size > 0 ? link("Download", "./" + url_name(file.name)) : "")
		+ (file.size > 0 && viewable_file(file.name) ? " " + link("View", "?view=" + url_name(file.name), 'rel="nofollow"') : "") + '</p>');
}

function view_file(filename)
{
	if(filename[0] == '"')
		filename = filename.substring(1, filename.length - 1);
	var dir = file_area.dir[http_request.dir];
	/* Only a file of this directory is viewed: the name is never used as
	   given (nor written back), only as it is in the file base. */
	var file = get_file(dir.code, filename);
	if(!file) {
		file_not_found();
		return;
	}
	filename = file.name;
	header(filename);
	breadcrumbs(dir.lib_name, dir);
	var nav = nav_links(nav_file(dir.code, filename));
	writeln('<p>' + nav + '</p>');
	if(archive_file(filename))
		view_archive(dir.path + filename);
	else if(image_file(filename))
		view_image(dir, file);
	else
		writeln('<p>Non-viewable file type: ' + html_text(filename) + '</p>');
	writeln('<p>' + nav + '</p>');
}

function view_archive(filename)
{
	var rec = contents.list(filename);

	if(rec === null || rec.err !== undefined) {
		var why = (rec === null) ? "Unable to read archive" : rec.err;
		log(LOG_DEBUG, filename + " " + why);
		writeln('<p>' + html_text(file_getname(filename) + ": " + why) + '</p>');
		return;
	}
	var list = contents.entries(rec);

	writeln('<table>');
	for(var i in list) {
		var file = list[i];
		if(file.type != 'file')
			continue;
		writeln('<tr>');
		writeln('<td>' + html_text(file.name).bold() + '</td>');
		writeln('<td class="num">' + file.size + '</td>');
		writeln('<td>' + system.timestr(file.time).slice(4) + '</td>');
		writeln('</tr>');
	}
	writeln('</table>');
}

/* The browser gets the whole file to show it, so viewing an image is a
   download: it's sent by the Web Server as one, with the same access checks,
   cost and accounting.  One that the visitor can't download, or that costs
   credits, is not shown unless asked for. */
function view_image(dir, file)
{
	var url = "./" + url_name(file.name);
	var cost = file.cost > 0 && !dir.is_exempt;

	if(!dir.can_download || cost)
		writeln('<p>' + link("Download this image", url)
			+ (cost ? " (" + file.cost + " credits)" : "") + '</p>');
	else
		writeln('<p><img class="view" src="' + url + '" alt="' + html_text(file.name) + '"></p>');
}

// Crawler guard (stopgap): the per-file ?view= path renders archive listings
// and images and explodes the crawlable URL space (every file x view), while
// the index materializes the entire file_area on each request -- a large
// allocation in the 32-bit mozjs185 JS heap.  Aggressive bots ignore
// robots.txt (webv4 already sends Disallow: /) and walk thousands of these,
// exhausting the heap; mozjs185 then turns the allocation failure into an
// access violation that crashes the whole in-process server (sbbsctrl) rather
// than a catchable JS exception.  Deflect known crawlers from the heavy ?view=
// queries (and from searches, new file listings and file details, which add as
// many URLs again) with a cheap 429 -- they can still index the
// directory/library listings, and real browsers are unaffected.  Remove once
// the SM128/64-bit migration lands (OOM becomes catchable there).
if(["view", "file", "search", "new"].some(function(name) { return query(name) !== undefined; })
	&& /bot|crawl|spider|slurp|scrapy|wget|curl|python-requests|facebookexternalhit|ahrefs|semrush|mj12bot|dotbot|bytespider|gptbot|claudebot|amazonbot|baiduspider|yandex|petalbot/i
		.test("" + (http_request.header["user-agent"] || ""))) {
	http_reply.status = "429 Too Many Requests";
	http_reply.header["Retry-After"] = "86400";
	write("Automated crawling of file views is not permitted.");
	exit();
}

if(http_request.virtual_path[http_request.virtual_path.length - 1] != '/') {
	http_reply.status = "301 Moved";
	http_reply.header.Location = http_request.virtual_path + '/';
	exit();
}

var search = (query("search") || "").trim();
if(search)
	search_index(search);
else if(query("new") !== undefined)
	new_index(query("new"));
else if(http_request.dir !== undefined) {
	if(query("view") !== undefined)
		view_file(query("view"));
	else if(query("file") !== undefined)
		file_info(query("file"));
	else
		dir_index(http_request.dir);
} else if(http_request.lib !== undefined)
	lib_index(http_request.lib);
else
	root_index();

if(parseInt(http_reply.status, 10) != 304)
	footer();
