load('sbbsdefs.js');
load('scrollbox.js');
load('typeahead.js');
require("mouse_getkey.js", "mouse_getkey");
var ansiterm = load({}, 'ansiterm_lib.js');

/* To do
 * - Config file
 * - User and system-wide bookmarks
 * - Include history, user bookmarks, system-wide bookmarks in typeahead suggestions
 * - Add sysop configurable host whitelist for telnet selectors (not the telnet addresses, but the gopher server's hostname)
 * - Improve address input (brighter, autodelete) (typeahead.js)
 * - Improve highlight visibility
 * - Shift-Tab?  Would have to store escaped state in input loop (I think)
 * - m to search for selector in page (typeahead autocomplete)
 * - s to select character encoding?  Apparently some servers now do utf8.
 * - t to toggle TLS (or perhaps have the user specify this with the address, or attempt to connect with TLS first and fall back)
 * - . to display the source
 */

const cache_ttl = 300; // seconds - make configgy
const max_dir_size = 4096000;
const max_file_size = 1073741824;
const max_text_size = 4096000;
const max_line_len = 4096; // longest directory line accepted from a server
const max_json_len = max_line_len * 6 + 256; // worst case: every character escaped as \u00XX
const timeout = 30; // seconds - make configgyable

const type_map = {
    '0': 'File',
    '1': 'Directory',
    '2': 'CSO Phone Book Server',
    '3': 'Error',
    '4': 'BinHexed Macintosh File',
    '5': 'DOS Binary Archive',
    '6': 'UUEncoded Text File',
    '7': 'Index-Search Server',
    '8': 'Telnet',
    '9': 'Binary File',
    '+': 'Redundant Gopher Server',
    'T': 'TN3270',
    'g': 'GIF',
    'I': 'Image',
};

const scrollbox = new ScrollBox({
    y1: 2,
    y2: console.screen_rows - 1,
    scrollbar: true,
    putmsg_mode: P_NOATCODES|P_NOXATTRS
});

const state = {
    doc: [],
    item: -1,
    item_type: '1',
    history: [],
    history_idx: -1,
    host: 'gopher.floodgap.com',
    port: 70,
    selector: '',
    fn: ''
};

function mouse_enable(enable) {
	if (!console.term_supports(USER_ANSI)) return;
	ansiterm.send('mouse', enable ? 'set' : 'clear', 'normal_tracking');
}

function is_link(str) {
    return str.search(/[0-9\+gIT]/) > -1;
}

function item_color(str) {
    var ret = '\0010\001n\001w';
    switch (str) {
        case '0': // Text files
        case '6':
            ret = '\001h\001y';
            break;
        case '1': // Directory
            ret = '\001h\001c';
            break;
        case '2': // Unsupported
        case '8':
        case 'T':
            ret = '\001h\001b';
            break;
        case '4': // Downloads
        case '5':
        case '9':
        case 'g':
        case 'I':
            ret = '\001h\001g';
            break;
        case '3': // Error
            ret = '\001h\001r';
            break;
        case '7':
            ret = '\001h\001m';
            break;
        default:
            break;
    }
    return ret;
}

function get_address() {
    const typeahead = new Typeahead({
        x: 1,
        y: 1,
        prompt: '\0014\001h\001wAddress: ',
        text: 'gopher.floodgap.com:70',
        autoDelete: true,
    });
    const str = truncsp(typeahead.getstr());
    typeahead.close();
    if (!str) return null;
    // host[:port], optionally pasted as gopher://host[:port]/
    const match = str.match(/^\s*(?:gopher:\/\/)?([^:\/\s]+)(?::(\d+))?\/?$/i);
    const port = match && match[2] ? parseInt(match[2], 10) : 70;
    if (!match || port < 1 || port > 65535) {
        set_status('Invalid address: ' + str);
        return null;
    }
    return {
        host: match[1],
        port: port,
        selector: '',
        type: 1
    };
}

function get_query() {
    const typeahead = new Typeahead({
        x: 1,
        y: 1,
        prompt: '\0014\001h\001wQuery: ',
        text: ''
    });
    const ret = typeahead.getstr().split(':');
    typeahead.close();
    return ret;
}

function parse_line(line) {
    line = line.split(/\t/);
    return {
        type: line[0].substr(0, 1),
        text: line[0].substr(1),
        selector: line[1] || '',
        host: line[2],
        port: parseInt(line[3], 10)
    };
}

function get_cache_fn(host, port, selector) {
    return format('%sgopher_%s-%s-%s', system.temp_dir, host, port, selector.replace(/[^a-zA-Z0-9\\.\\-]/g, '_'));
}

function go_cache(host, port, selector) {
    set_status('Checking cache ...');
    const fn = get_cache_fn(host, port, selector);
    if (!file_exists(fn) || time() - file_date(fn) > cache_ttl) return false;
    set_status(format('%s:%s %s found in cache', host, port, selector));
    return fn;
}

// Returns the name of a file to display in place of the requested document,
// or null if the request was for a binary file (don't send an error as a download)
function error_page(host, port, selector, type, msg) {
    set_status(msg);
    if (['0', '1', '6', '7'].indexOf(String(type)) < 0) return null;
    const f = new File(get_cache_fn(host, port, selector + '_error'));
    if (!f.open('w')) return null;
    if (type == '1' || type == '7') {
        f.writeln(JSON.stringify(parse_line('i' + msg + '\t\tnull\t0')));
    } else {
        f.writeln(msg);
    }
    f.close();
    return f.name;
}

function go_fetch(host, port, selector, type, query) {

    set_status('Connecting to ' + host + ':' + port);

    const socket = new Socket();
    if (!socket.connect(host, port)) {
        console.aborted = false;
        return error_page(host, port, selector, type, format('Failed to connect to %s:%s', host, port));
    }

    const fn = get_cache_fn(host, port, selector);
    const f = new File(fn);

    set_status(format('Requesting %s:%s %s ...', host, port, selector));
    if (type != '7') {
        socket.sendline(selector);
    } else {
        socket.sendline(selector + '\t' + query);
    }

    set_status(format('Downloading %s:%s %s ...', host, port, selector));

    var line;
    var fs = 0;
    if (type == '1' || type == '7') { // this is a gopher directory
        var parsed;
        f.open('w');
        while (!js.terminated && !console.aborted && socket.is_connected && fs <= max_dir_size && (line = socket.recvline(max_line_len)) != '.') {
            if (line !== null) {
                last_dl = time();
                parsed = JSON.stringify(parse_line(line));
                f.writeln(parsed);
                fs += parsed.length;
            }
        }
        f.close();
    } else if (type == '0' || type == '6') { // this is a text file
        f.open('w');
        while (!js.terminated && !console.aborted && socket.is_connected && fs <= max_text_size) {
            line = socket.recvline();
            if (line !== null) {
                f.writeln(line);
                last_dl = time();
                fs += line.length;
            }
        }
        f.close();
    } else if (['4', '5', '9', 'g', 'I'].indexOf(type) >  -1) { // this is a binary file
        f.open('wb');
        while (!js.terminated && !console.aborted && socket.is_connected && fs <= max_file_size) {
            f.writeBin(socket.recvBin(1), 1);
            last_dl = time();
            fs++;
        }
        f.close();
    }

    if (console.aborted) {
        console.aborted = false;
        f.remove();
        return error_page(host, port, selector, type, format('Aborted download of %s:%s %s.', host, port, selector));
    }

    set_status(format('Downloaded %s:%s %s', host, port, selector));
    return fn;

}

function go_for(host, port, selector, type, skip_cache, query) {
    set_status(format('Loading %s:%s %s ...', host, port, selector));
    state.doc = [];
    state.item = -1;
    state.item_type = type;
    state.query = query;
    var fn;
    if (host == 'go-for' && port == 0) {
        fn = js.exec_dir + selector;
    } else {
        fn = skip_cache ? false : go_cache(host, port, selector);
        if (!fn) fn = go_fetch(host, port, selector, type, query);
    }
    state.host = host;
    state.port = port;
    state.selector = selector;
    set_address();
    return fn;
}

function scroll_to_item() {
    if (state.item > -1) scrollbox.scroll_into_view(state.item); // there may be no links
}

function go_history() {
    const loc = state.history[state.history_idx];
    state.fn = go_for(loc.host, loc.port, loc.selector, loc.type, false, loc.query);
    print_document(false);
    if (loc.type != '1' && loc.type != '7') return;
    lowlight(state.doc[state.item], state.item);
    if (loc.item < 0) {
        next_link();
    } else {
        state.item = loc.item;
        state.history[state.history_idx].item = loc.item;
    }
    highlight(state.doc[state.item], state.item);
    scroll_to_item();
}

function go_back() {
    if (state.history_idx <= 0) return;
    state.history_idx--;
    go_history();
}

function go_forward() {
    if (state.history_idx >= state.history.length - 1) return;
    state.history_idx++;
    go_history();
}

function go_get(host, port, selector, type, skip_history, skip_cache, query) {
    if (!skip_history) {
        state.history_idx++;
        state.history.splice(state.history_idx);
        state.history[state.history_idx] = {
            host: host,
            port: port,
            selector: selector,
            type: type,
            query: query,
            item: -1
        };
    }
    state.fn = go_for(host, port, selector, type, skip_cache, query); // For now, always skip cache on searches.
    print_document(true);
}

function next_link() {
    for (var n = state.item + 1; n < state.doc.length; n++) {
        if (!is_link(state.doc[n].type)) continue;
        state.item = n;
        state.history[state.history_idx].item = n;
        break;
    }
}

function previous_link() {
    for (var n = state.item - 1; n >= 0; n--) {
        if (!is_link(state.doc[n].type)) continue;
        state.item = n;
        state.history[state.history_idx].item = n;
        break;
    }
}

function lowlight(e, i) {
    if (!e || !is_link(e.type)) return;
    scrollbox.transform(i, function (str) {
        return truncsp(word_wrap(str, scrollbox.width)).split(/\r*\n/).map(function (ee) {
            return item_color(e.type) + ee.replace(/^(\x01.)*/g, '');
        }).join(' ');
    });
}

function highlight(e, i) {
    if (!e || !is_link(e.type)) return;
    scrollbox.transform(i, function (str) {
        return truncsp(word_wrap(str, scrollbox.width)).split(/\r*\n/).map(function (e) {
            return '\0014\001h\001w' + e;
        }).join(' ');
    });
    set_status(format('%s %s:%s %s', type_map[e.type], e.host, e.port, e.selector));
}

function set_address() {
    const a = console.attributes;
    console.home();
    console.putmsg(format('\0014\001h\001w%s:%s %s', state.host, state.port, state.selector));
    console.cleartoeol(BG_BLUE|WHITE);
    console.attributes = a;
}

function set_status(msg) {
    if (typeof msg == 'string') state.status_msg = msg;
    const a = console.attributes;
    console.gotoxy(1, console.screen_rows);
    console.putmsg('\0014\001h\001w' + state.status_msg);
    console.cleartoeol(BG_BLUE|WHITE);
    console.gotoxy(console.screen_columns - 5, console.screen_rows);
    console.putmsg('\0014\001h\001wH)elp');
    console.attributes = a;
}

function reset_display() {
    set_address();
    scrollbox.reset();
    set_status('');
}

function print_document(auto_highlight) {
    if (!state.fn) { // binary file request failed
        const msg = state.status_msg;
        go_back();
        set_status(msg);
        return;
    }
    if (state.item_type == '1' || state.item_type == '7') {
        var item;
        var line;
        reset_display();
        const f = new File(state.fn);
        var arr = [];
        if (!f.open('r')) log(LOG_WARNING, 'go-for: error ' + f.error + ' opening ' + f.name);
        while (!f.eof) {
            line = f.readln(max_json_len);
            try {
                item = JSON.parse(line);
            } catch (err) {
                log(LOG_WARNING, format('go-for: skipping bad line from %s:%s %s: %s', state.host, state.port, state.selector, err));
                continue;
            }
            if (!item) continue;
            arr.push(item_color(item.type) + item.text);
            state.doc.push({
                host: item.host,
                port: item.port,
                selector: item.selector,
                type: item.type
            });
        }
        f.close();
        scrollbox.load(arr);
        if (auto_highlight) {
            next_link();
            highlight(state.doc[state.item], state.item);
        }
    } else if (state.item_type == '0' || state.item_type == '6') {
        scrollbox.load(state.fn);
    } else if (['4', '5', '9', 'g', 'I'].indexOf(state.item_type) > -1) {
        console.clear(BG_BLACK|LIGHTGRAY);
        bbs.send_file(state.fn);
        file_remove(state.fn);
        reset_display();
        go_back();
    }
}

function main() {
    js.on_exit('mouse_enable(false);');
    js.on_exit('bbs.sys_status = ' + bbs.sys_status + ';');
    js.on_exit('console.attributes = ' + console.attributes + ';');
    scrollbox.init();
    reset_display();
    mouse_enable(true);
    go_get(state.host, state.port, state.selector, state.item_type);
    console.gotoxy(console.screen_columns, console.screen_rows);
    var actioned = true;
    do {
        state.input = mouse_getkey(K_NONE, undefined, true);
        if (!state.input) continue;
        if (state.input.mouse && state.input.mouse.press) {
            var mret = scrollbox.getcmd(state.input);
            if (typeof mret != 'object') {
                console.gotoxy(console.screen_columns, console.screen_rows);
                continue;
            }
            if (mret.line < state.doc.length && is_link(state.doc[mret.line].type)) {
                lowlight(state.doc[state.item], state.item);
                state.item = mret.line;
                state.history[state.history_idx].item = mret.line;
                highlight(state.doc[state.item], state.item);
                state.input.key = '\r';
            }
        }
        if (state.input.key != 'R') state.input.key = state.input.key.toLowerCase(); // 'R' and 'r' differ
        switch (state.input.key) {
            // Highlight next link
            case 's':
            case '\t':
                if (state.item_type == '1' || state.item_type == '7') {
                    lowlight(state.doc[state.item], state.item);
                    next_link();
                    highlight(state.doc[state.item], state.item);
                    scroll_to_item();
                }
                break;
            // Highlight previous link
            case 'w':
            case '`':
                if (state.item_type == '1' || state.item_type == '7') {
                    lowlight(state.doc[state.item], state.item);
                    previous_link();
                    highlight(state.doc[state.item], state.item);
                    scroll_to_item();
                }
                break;
            // Select current item
            case '\r':
                if (!state.doc[state.item]) break; // nothing selected
                // Fetch a potentially-cached text file or directory listing
                if ((state.item_type == '1' || state.item_type == '7') && ['0', '1', '6'].indexOf(state.doc[state.item].type) > -1) {
                    go_get(state.doc[state.item].host, state.doc[state.item].port, state.doc[state.item].selector, state.doc[state.item].type);
                // Fetch a downloadable type, don't bother checking the cache
                } else if ((state.item_type == '1' || state.item_type == '7') && ['4', '5', '9', 'g', 'I'].indexOf(state.doc[state.item].type) > -1) {
                    go_get(state.doc[state.item].host, state.doc[state.item].port, state.doc[state.item].selector, state.doc[state.item].type, false, true);
                // Prompt for a query and then submit it to this index-search selector
                } else if (state.item_type == '1' && state.doc[state.item].type == '7') {
                    var query = get_query();
                    if (query && query.length) {
                        go_get(state.doc[state.item].host, state.doc[state.item].port, state.doc[state.item].selector, '7', false, true, query);
                    }
                }
                break;
            // Go (enter an address)
            case 'g':
                var addr = get_address();
                if (addr && addr.host && addr.host != 'go-for' && addr.port != 0) go_get(addr.host, addr.port, addr.selector, addr.type);
                else set_address();
                break;
            // Get root directory of current server
            case 'o':
                if (state.host === 'go-for') {
                    go_back();
                } else {
                    go_get(state.host, state.port, '', '1');
                }
                break;
            // Go back (history)
            case 'u':
            case KEY_LEFT:
                go_back();
                break;
            // Reload / redraw current document (from cache if available)
            case 'r':
                go_get(state.host, state.port, state.selector, state.item_type, true, false, state.query);
                break;
            // Reload current document and skip cache
            case 'R':
                go_get(state.host, state.port, state.selector, state.item_type, true, true, state.query);
                break;
            // Go forward (history)
            case KEY_RIGHT:
                go_forward();
                break;
            case 'j': // Scroll up
            case KEY_UP:
                scrollbox.getcmd(state.input);
                set_status(); // SyncTERM fix
                break;
            case 'k': // Scroll down
            case KEY_DOWN: // Scroll down
            case KEY_PAGEUP:
            case KEY_PAGEDN:
            case KEY_HOME:
            case KEY_END:
                scrollbox.getcmd(state.input);
                break;                
            case 'h':
                go_get('go-for', 0, 'help.txt', '0');
                break;
            case 'd':
                if (state.item_type == '0' || state.item_type == '6') {
                    console.clear(BG_BLACK|LIGHTGRAY);
                    bbs.send_file(state.fn);
                    reset_display();
                    go_get(state.host, state.port, state.selector, state.item_type, true, false);
                }
                break;
            case 'q':
                if (state.host === 'go-for') {
                    state.input.key = '';
                    go_back();
                }
                break;
            default:
                actioned = false;
                break;
        }
        if (actioned) console.gotoxy(console.screen_columns, console.screen_rows);
    } while (state.input.key != 'q');
    scrollbox.close();
}

main();