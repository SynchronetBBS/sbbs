# Synchronet JavaScript Object Model Reference

Generated for **Synchronet v3.22a**, master/fd70ff301d (Dec 21 2026 03:03)

- Property and method version numbers (when available) indicate the Synchronet version when the item was added or modified.
- Optional method arguments are specified in `[brackets]` in the usage.
- Method argument *types* (e.g. bool, string, number, object), when significant, are specified in the usage before the argument name.
- Methods documented as returning 'void' will always return `undefined`.
- Methods documented as returning 'undefined' may return one of multiple value types.

## global

Since v3.10.

Top-level functions and properties (common to all servers, services, and *JSexec*)

### Properties

- `errno` (number, read-only, v3.10h): Last system error number
- `errno_str` (string, read-only, v3.10h): Description of last system error
- `socket_errno` (number, read-only, v3.13): Last socket-related error number (same as *errno* on Unix platforms)
- `socket_errno_str` (string, read-only, v3.18): Description of last socket-related error (same as *errno_str* on Unix platforms)
- `user` (object, read-only, v3.10): Instance of the [User class](#user) representing the current user 'online'
- `argc` (number, read-only, v3.10j): Count of arguments passed to the script
- `argv` (array, read-only, v3.10j): Array of argument strings (argv.length == argc)

### Methods

#### `exit([number exit_code=0])`

Returns `void`. Since v3.11.

Stop script execution, optionally setting the global property `exit_code` to the specified numeric value

#### `load([bool background] string filename [,args] or [object scope] string filename [,args])`

Returns `undefined`. Since v3.12.

Load and execute a JavaScript module (*filename*), optionally specifying a target *scope* object (default: *this*) and a list of arguments to pass to the module (as *argv*).\
Returns the result (last executed statement) of the executed script or a newly created *Queue* object if *background* is `true`).\
\
**Background**:\
When the *background* parameter is `true`, the loaded script runs in the background (in a child thread) but may communicate with the parent script/thread by reading from and/or writing to the *parent_queue* (an automatically created *Queue* object). The result (last executed statement) of the executed script (or the optional *exit_code* passed to the *exit()* function) will be automatically written to the *parent_queue* which may be read later by the parent script (using *load_result.read()*, for example).

#### `require([object scope] string filename, propname [,args])`

Returns `undefined`. Since v3.17.

Load and execute a JavaScript module (*filename*), optionally specifying a target *scope* object (default: *this*) and a list of arguments to pass to the module (as *argv*) IF AND ONLY IF the property named *propname* is not defined in the target scope (a defined symbol with a value of undefined will not cause the script to be loaded).\
Returns the result (last executed statement) of the executed script or null if the script is not executed. 

#### `mswait([milliseconds=1])`

Returns `number`. Since v3.13. Also `sleep()`.

Pause execution for the specified number of milliseconds (AKA sleep), returns elapsed duration, in seconds

#### `yield([forced=true])`

Returns `void`. Since v3.11.

Release current thread time-slice, a *forced* yield will yield to all other pending tasks (lowering CPU utilization), a non-*forced* yield will yield only to pending tasks of equal or higher priority. *forced* defaults to `true`

#### `random([max_number=100])`

Returns `number`. Since v3.10.

Return random integer between `0` and *max_number*-1

#### `time()`

Returns `number`. Since v3.10.

Return current time and date in Unix (time_t) format (number of seconds since January 1st, 1970 UTC)

#### `beep([frequency=500] [,duration=500])`

Returns `void`. Since v3.10.

Produce a tone on the local speaker at specified frequency for specified duration (in milliseconds)

#### `sound([filename])`

Returns `boolean`. Since v3.10.

Play a waveform (.wav) sound file (currently, on Windows platforms only)

#### `ctrl(number|string value)`

Returns `string`. Since v3.11.

Return ASCII control character representing character value passed - Example: `ctrl('C')` returns string containing the single character string: `'\3'`

#### `ascii([string text] or [number value])`

Returns `undefined`. Since v3.10.

Convert single character to numeric ASCII value or vice-versa, returns number OR string, or `null` or `undefined` if passed those values

#### `ascii_str(text)`

Returns `string`. Since v3.10.

Convert extended-ASCII (CP437) characters in text string to plain US-ASCII equivalent, returns modified string or `null` or `undefined` if passed those values

#### `strip_ctrl(text)`

Returns `string`. Since v3.10.

Strip all control characters and Ctrl-A (attribute) sequences from string, returns modified string or `null` or `undefined` if passed those values

#### `strip_ctrl_a(text)`

Returns `string`. Since v3.20.

Strip all Ctrl-A (attribute) sequences from string, returns modified string or `null` or `undefined` if passed those values

#### `strip_ansi(text)`

Returns `string`. Since v3.18c.

Strip all ANSI terminal control sequences from string, returns modified string or `null` or `undefined` if passed those values

#### `strip_exascii(text)`

Returns `string`. Since v3.10.

Strip all extended-ASCII characters from string, returns modified string or `null` or `undefined` if passed those values

#### `skipsp(text)`

Returns `string`. Since v3.15.

Skip (trim) white-space characters off **beginning** of string, returns modified string or `null` or `undefined` if passed those values

#### `truncsp(text)`

Returns `string`. Since v3.10.

Truncate (trim) white-space characters off **end** of string, returns modified string or `null` or `undefined` if passed those values

#### `truncstr(text, charset)`

Returns `string`. Since v3.10.

Truncate (trim) string at first char in *charset*, returns modified string or `null` or `undefined` if passed those values

#### `lfexpand(text)`

Returns `string`. Since v3.10.

Expand sole line-feeds (LF) to carriage-return/line-feed sequences (CRLF), returns modified string or `null` or `undefined` if passed those values

#### `wildmatch([bool case_sensitive=false] filename [,pattern='*'] [,path=false])`

Returns `boolean`. Since v3.14.

Return `true` if the *filename* matches the wildcard *pattern* (wildcard characters supported are '\*' and '?'), if *path* is `true`, '\*' will not match path delimiter characters (e.g. '/')

#### `bool_search(expression [,text] [,...])`

Returns `boolean`. Since v3.22.

Return `true` if the boolean search *expression* matches any of the *text* strings (a term of the expression may be found in any one of them). The expression syntax is that of the BBS's text searches: case-insensitive terms combined with `AND` or `&`, `OR` or `|`, `NOT` or `!`, and parentheses; consecutive words are one phrase term and a double-quoted term matches whole words only. An invalid expression throws an exception whose message describes the syntax error, so an expression may be validated by calling this function with no *text*.

#### `backslash(path)`

Returns `string`. Since v3.12.

Return directory path with trailing (platform-specific) path delimiter (i.e. "slash" or "backslash")

#### `fullpath(path)`

Returns `string`. Since v3.15.

Create and return an absolute or full path name for the specified relative path name.

#### `file_getname(path/filename)`

Returns `string`. Since v3.11.

Return filename portion of passed path string

#### `file_getext(path/filename)`

Returns `string`. Since v3.11.

Return file extension portion of passed path/filename string (including '.') or `undefined` if no extension is found

#### `file_getcase(path/filename)`

Returns `string`. Since v3.11.

Return correct case of filename (long version of filename on Windows) or `undefined` if the file doesn't exist

#### `file_cfgname(path, filename)`

Returns `string`. Since v3.12.

Return completed configuration filename from supplied *path* and *filename*, preferring the most specific variation that exists: `path/file.`*`host`*`.`*`domain`*`.ext`, `path/file.`*`host`*`.ext`, `path/file.`*`platform`*`.ext`, then `path/file.local.ext` - the last naming this installation rather than a machine, for a sysop's own version of a file that Synchronet distributes. Falls back to `path/file.ext`

#### `file_getdosname(path/filename)`

Returns `string`. Since v3.15.

Return DOS-compatible (Micros~1 shortened) version of specified *path/filename*(on Windows only)\
return unmodified *path/filename* on other platforms

#### `file_exists(path/filename)`

Returns `boolean`. Since v3.10.

Verify a file's existence

#### `file_remove(path/filename)`

Returns `boolean`. Since v3.10.

Delete a file

#### `file_removecase(path/filename)`

Returns `boolean`. Since v3.14.

Delete files case insensitively

#### `file_rename(path/oldname, path/newname)`

Returns `boolean`. Since v3.11.

Rename a file, possibly moving it to another directory in the process

#### `file_copy(path/source, path/destination)`

Returns `boolean`. Since v3.11.

Copy a file from one directory or filename to another

#### `file_backup(path/filename [,level=5] [,rename=false])`

Returns `boolean`. Since v3.11.

Back up the specified *filename* as `filename.`*`number`*`.extension` where *number* is the backup number 0 through *level*-1 (default backup *level* is 5), if *rename* is `true`, the original file is renamed instead of copied (default is `false`)

#### `file_isdir(path/filename)`

Returns `boolean`. Since v3.10.

Check if specified *filename* is a directory

#### `file_islink(path/filename)`

Returns `boolean`. Since v3.22.

Check if specified *path/filename* is itself a symbolic link (the link is not followed). Returns `false` if the path does not exist. On Windows, returns `true` for any reparse point (symbolic link or junction).

#### `file_realpath(path/filename)`

Returns `string`. Since v3.22.

Resolve all symbolic links and relative components of the specified path and return the canonical absolute path, or `null` if the path does not exist. Unlike `fullpath()`, links are resolved, so the result can be compared with a directory path to confirm a file has not escaped it.

#### `file_attrib(path/filename)`

Returns `number`. Since v3.10.

Get a file's attributes (same as *file_mode()* on \*nix). On Windows, the return value corresponds with `_finddata_t.attrib` (includes DOS/Windows file system-specific attributes, like *hidden*, and *archive*). Returns `-1` if the *path/filename* does not exist.

#### `file_mode(path/filename)`

Returns `number`. Since v3.17c.

Get a file's type and mode flags (e.g. read/write/execute permissions). The return value corresponds with `struct stat.st_mode`. Returns `-1` if the *path/filename* does not exist.

#### `file_chmod(path/filename, number mode)`

Returns `boolean`. Since v3.17c.

Set a file's permissions flags. The supported *mode* bit values are system-dependent (e.g. Windows only supports setting or clearing the user-write/0x80 mode flag). Returns `true` if the requested change was successful.

#### `file_date(path/filename)`

Returns `number`. Since v3.10.

Get a file's last modified date/time (in time_t format). Returns `-1` if the *path/filename* does not exist.

#### `file_cdate(path/filename)`

Returns `number`. Since v3.17.

Get a file's creation date/time (in time_t format). Returns `-1` if the *path/filename* does not exist.

#### `file_size(path/filename)`

Returns `number`. Since v3.10.

Get a file's length (in bytes). Returns `-1` if the *path/filename* does not exist.

#### `file_utime(path/filename [,access_time=*current*] [,mod_time=*current*])`

Returns `boolean`. Since v3.11.

Change a file's last accessed and modification date/time (in time_t format), or change to current time

#### `file_touch(path/filename)`

Returns `boolean`. Since v3.11.

Update a file's last modification date/time to current time, creating an empty file if it doesn't already exist

#### `file_mutex(path/filename [,string text=*local_hostname*] [,number max_age=0])`

Returns `boolean`. Since v3.12.

Attempt to create an mutual-exclusion (e.g. lock) file, optionally with the contents of *text*. If a non-zero *max_age* is specified and the lock file exists, but is older than this value (in seconds), it is presumed stale and removed/over-written

#### `file_compare(path/file1, path/file2)`

Returns `boolean`. Since v3.14.

Compare 2 files, returning `true` if they are identical, `false` otherwise

#### `directory(path/pattern [,flags=GLOB_MARK])`

Returns `array`. Since v3.10.

Return an array of directory entries, *pattern* is the path and filename or wildcards to search for (e.g. '/subdir/\*.txt'), *flags* is a set of optional `glob` bit-flags (default is `GLOB_MARK`)

#### `dir_freespace(directory [,unit_size=1])`

Returns `number`. Since v3.11.

Return the amount of available disk space in the specified *directory* using the specified *unit_size* in bytes (default: 1), specify a *unit_size* of `1000` to return the available space in *kilobytes* or `1024` for *kibibytes*.

#### `disk_size(directory [,unit_size=1])`

Returns `number`. Since v3.14.

Return the total disk size of the specified *directory* using the specified *unit_size* in bytes (default: 1), specify a *unit_size* of `1000` to return the total disk size in *kilobytes* or `1024` for *kibibytes*.

#### `socket_select([array sockets] [,number timeout=0] [,bool write=false])`

Returns `array`. Since v3.11.

Check an array of socket objects or descriptors for read or write ability (default is *read*), default timeout value is 0.0 seconds (immediate timeout), returns an array of 0-based index values into the socket array, representing the sockets that were ready for reading or writing, or `null` on error. If multiple arrays of sockets are passed, they are presumed to be in the order of read, write, and except.  In this case, the *write* parameter is ignored and an object is returned instead with up to three properties "read", "write", and "except", corresponding to the passed arrays.  Empty passed arrays will not have a corresponding property in the returned object.

#### `socket_strerror(error)`

Returns `string`. Since v3.18c.

Get the description(string representation) of a numeric socket error value (e.g. `socket_errno`)

#### `strerror(error)`

Returns `string`. Since v3.18c.

Get the description(string representation) of a numeric system error value (e.g. `errno`)

#### `mkdir(path/directory)`

Returns `boolean`. Since v3.10.

Make a directory on a local file system

#### `mkpath(path/directory)`

Returns `boolean`. Since v3.15.

Make a path to a directory (creating all necessary sub-directories). Returns `true` if the directory already exists.

#### `rmdir(path/directory)`

Returns `boolean`. Since v3.10.

Remove a directory

#### `rmfiles(path/directory [,file-spec='*'] [,files-to-keep=0])`

Returns `boolean`. Since v3.20.

Remove all files and sub-directories in the specified directory, recursively - **use with caution!**

#### `strftime(format [,time=*current*])`

Returns `string`. Since v3.10.

Return a formatted time string (ala the standard C `strftime` function)

#### `format(format [,args])`

Returns `string`. Since v3.10.

Return a C-style formatted string (ala the standard C `sprintf` function)

#### `html_encode(text [,bool ex_ascii=true] [,bool white_space=true] [,bool ansi=true] [,bool ctrl_a=true] [,object state])`

Returns `string`. Since v3.11.

Return an HTML-encoded text string (using standard HTML character entities), escaping IBM extended-ASCII (CP437), white-space characters, ANSI codes, and CTRL-A codes by default.Optionally storing the current ANSI state in *state* object

#### `html_decode(html)`

Returns `string`. Since v3.11.

Return a decoded HTML-encoded text string, translating HTML character entities into CP437 character equivalents

#### `word_wrap(text [,line_length=79] [,orig_line_length=79] [,bool handle_quotes=true] [,number pmode=0] [,number indent=0])`

Returns `string`. Since v3.11.

Return a word-wrapped version of the *text* string argument optionally handing quotes magically, *line_length* defaults to *79*, *orig_line_length* defaults to `79`, *handle_quotes* defaults to `true`, *pmode* defaults to `0`, `P_UTF8` and `P_RENEGADE` *pmode* bit-flags are supported and may be optionally specified as a set of *bool* values. *indent* is the number of columns each paragraph's wrapped (continuation) lines are indented, after any quote prefix.

Note: if the original text does not contain any carriage-return (CR) characters, lines are wrapped with sole line-feed (LF) characters.

#### `quote_msg(text [,line_length=79] [,prefix=" > "])`

Returns `string`. Since v3.11.

Return a quoted version of the message *text* string argument, *line_length* defaults to `79`, *prefix* defaults to `" > "`

#### `rot13_translate(text)`

Returns `string`. Since v3.11.

Return ROT13-translated version of text string (will encode or decode text)

#### `base64_encode(text)`

Returns `string`. Since v3.11.

Return base64-encoded version of text string or `null` on error

#### `base64_decode(text)`

Returns `string`. Since v3.11.

Return base64-decoded text string or `null` on error

#### `crc16_calc(text)`

Returns `number`. Since v3.11.

Calculate and return 16-bit CRC of text string

#### `crc32_calc(text)`

Returns `number`. Since v3.11.

Calculate and return 32-bit CRC of text string

#### `chksum_calc(text)`

Returns `number`. Since v3.11.

Calculate and return 32-bit checksum of text string

#### `md5_calc(text [,bool hex=false])`

Returns `string`. Since v3.11.

Calculate and return 128-bit MD5 digest of text string, result encoded in base64 (default) or hexadecimal (32 hex digits)

#### `sha1_calc(text [,bool hex=false])`

Returns `string`. Since v3.19.

Calculate and return 160-bit SHA-1 digest of text string, result encoded in base64 (default) or hexadecimal (40 hex digits)

#### `sha256_calc(text [,bool hex=false])`

Returns `string`. Since v3.22.

Calculate and return 256-bit SHA-256 digest of text string, result encoded in base64 (default) or hexadecimal (64 hex digits)

#### `resolve_ip(string hostname [,bool array=false])`

Returns `string`. Since v3.11. Also `gethostbyname()`.

Resolve IP address of specified hostname (AKA gethostbyname).  If *array* is `true`, will return an array of all addresses rather than just the first one (upon success).  Returns `null` if unable to resolve address.

#### `resolve_host(ip_address)`

Returns `string`. Since v3.11. Also `gethostbyaddr()`.

Resolve hostname of specified IP address (AKA gethostbyaddr).  Returns `null` if unable to resolve address.

#### `netaddr_type(email_address)`

Returns `number`. Since v3.12.

Return the proper message *net_type* for the specified *email_address*, (e.g. `NET_INTERNET` for Internet e-mail or `NET_NONE` for local e-mail)

#### `list_named_queues()`

Returns `array`. Since v3.12.

Return an array of *named queues* (created with the *Queue* constructor)

#### `flags_str(string|number value)`

Returns `undefined`. Since v3.13.

Convert a string of security flags (letters) into their numeric value or vice-versa, returns number OR string

#### `utf8_encode([string CP437] or [string UTF16] or [number codepoint])`

Returns `string`. Since v3.17c.

Return UTF-8 encoded version of the specified CP437 text string, UTF-16 encoded text string, or a single Unicode *codepoint*

#### `utf8_decode(text)`

Returns `string`. Since v3.17c.

Return CP437 representation of UTF-8 encoded text string or `null` on error (invalid UTF-8)

#### `utf8_get_width(text)`

Returns `number`. Since v3.17c.

Return the fixed printed-width of the specified string of UTF-8 encoded characters

#### `str_is_utf8(text)`

Returns `boolean`. Since v3.17c.

Return `true` if the specified string contains only valid UTF-8 encoded and US-ASCII characters

#### `str_is_utf16(text)`

Returns `boolean`. Since v3.17c.

Return `true` if the specified string contains one or more UTF-16 encoded characters

#### `str_is_ascii(text)`

Returns `boolean`. Since v3.17c.

Return `true` if the specified string contains only US-ASCII (no CP437 or UTF-8) characters

#### `str_has_ctrl(text)`

Returns `boolean`. Since v3.17c.

Return `true` if the specified string contains any control characters (ASCII 0x01 - 0x1F)

#### `log([number level=LOG_INFO] value [,value])`

Returns `string`. Since v3.11.

Add a line of text to the server and/or system log.\
*values* are typically string constants or variables (each logged as a separate log message),\
*level* is the severity of the message to be logged, one of the globally-defined values, in decreasing severity:\
`LOG_EMERG, LOG_ALERT, LOG_CRIT, LOG_ERR, LOG_WARNING, LOG_NOTICE, LOG_INFO, and LOG_DEBUG` (default: `LOG_INFO`)

#### `read([count=128])`

Returns `string`. Since v3.11.

Read up to `count` characters from input stream and return as a string or `undefined` upon error

#### `readln([count=128])`

Returns `string`. Since v3.11.

Read a single line, up to `count` characters, from input stream and return as a string or `undefined` upon error

#### `write(value [,value])`

Returns `void`. Since v3.11.

Send one or more values (typically strings) to the output stream

#### `write_raw(value [,value])`

Returns `void`. Since v3.14.

Send a stream of bytes (possibly containing NUL or special control code sequences) to the output stream

#### `writeln(value [,value])`

Returns `void`. Since v3.11.

Send a line of text to the output stream with automatic line termination (CRLF), *values* are typically string constants or variables (AKA print)

#### `printf(string format [,value] [,value])`

Returns `string`. Since v3.10.

Send a C-style formatted string of text to the output stream.  See also the `format()` function.

#### `alert(value)`

Returns `void`. Since v3.10.

Send an alert message (ala client-side JS) to the output stream

#### `prompt([string text] [,string value] [,number k_mode=K_EDIT])`

Returns `string`. Since v3.10.

Display a prompt (`text`) and return a string of user input (ala client-side JS) or `null` upon no-input\
`value` is an optional default string to be edited (used with the `k_mode K_EDIT` flag)\
See `sbbsdefs.js` for all valid `K_` (keyboard-input) mode flags.

#### `confirm(value)`

Returns `boolean`. Since v3.10.

Display a Yes/No prompt and return `true` or `false` based on user's confirmation (ala client-side JS, `true` = yes)\
see also `console.yesno()`

#### `deny(value)`

Returns `boolean`. Since v3.15b.

Display a No/Yes prompt and returns `true` or `false` based on user's denial (`true` = no)\
see also `console.noyes()`

### Constants

#### Error numbers

System error numbers, the values of `errno` (the numbers are platform-dependent)

`EPERM`, `ENOENT`, `ESRCH`, `EIO`, `ENXIO`, `E2BIG`, `ENOEXEC`, `EBADF`, `ECHILD`, `EAGAIN`, `ENOMEM`, `EACCES`, `EFAULT`, `EBUSY`, `EEXIST`, `EXDEV`, `ENODEV`, `ENOTDIR`, `EISDIR`, `EINVAL`, `ENFILE`, `EMFILE`, `ENOTTY`, `EFBIG`, `ENOSPC`, `ESPIPE`, `EROFS`, `EMLINK`, `EPIPE`, `EDOM`, `ERANGE`, `EDEADLOCK`, `ENAMETOOLONG`, `ENOTEMPTY`, `EINTR`

#### Socket error numbers

Socket-related error numbers, the values of `socket_errno` (the numbers are platform-dependent)

`ENOTSOCK`, `EMSGSIZE`, `EWOULDBLOCK`, `EPROTOTYPE`, `ENOPROTOOPT`, `EPROTONOSUPPORT`, `ESOCKTNOSUPPORT`, `EOPNOTSUPP`, `EPFNOSUPPORT`, `EAFNOSUPPORT`, `EADDRINUSE`, `EADDRNOTAVAIL`, `ECONNABORTED`, `ECONNRESET`, `ENOBUFS`, `EISCONN`, `ENOTCONN`, `ESHUTDOWN`, `ETIMEDOUT`, `ECONNREFUSED`, `EINPROGRESS`

#### Log levels

Severity values for `log()`, most severe first

`LOG_EMERG`, `LOG_ALERT`, `LOG_CRIT`, `LOG_ERR`, `LOG_ERROR`, `LOG_WARNING`, `LOG_NOTICE`, `LOG_INFO`, `LOG_DEBUG`

#### Other

Other global constants

`INVALID_SOCKET`

## js

Since v3.11.

JavaScript engine internal control object

### Properties

- `version` (string, read-only, v3.11): JavaScript engine version information (AKA system.js_version)
- `auto_terminate` (boolean, v3.11): Set to *false* to disable the automatic termination of the script upon external request or user disconnection
- `terminate_on_disconnect` (boolean, v3.22): Set to *false* to disable the automatic termination of the script when its client disconnects (default: *true* in the Terminal, Web, and Services servers; not applicable elsewhere)
- `terminated` (boolean, v3.11): Termination has been requested (stop execution as soon as possible)
- `branch_counter` (number, v3.11): alias
- `counter` (number, v3.16): Number of operation callbacks performed in this runtime
- `branch_limit` (number, v3.11): alias
- `time_limit` (number, v3.16): Maximum number of operation callbacks, used for infinite-loop detection (0=disabled)
- `yield_interval` (number, v3.11): Interval of periodic time-slice yields (lower number=higher frequency, 0=disabled)
- `gc_interval` (number, v3.11): Interval of periodic garbage collection attempts (lower number=higher frequency, 0=disabled)
- `gc_attempts` (number, read-only, v3.11): Number of garbage collections attempted in this runtime
- `global` (object, read-only, v3.14): Global (top level) object
- `options` (number, read-only, v3.18c): Option flags
- `do_callbacks` (boolean, v3.19): Do callbacks after script finishes running
- `load_path_list` (array, read-only, v3.15): `load()` search path array.\
  For relative load paths (e.g. not beginning with '/' or '\\'), the path is assumed to be a sub-directory of the (configurable) mods or exec directories and is searched accordingly.\
  So, by default, `load("somefile.js")` will search in this order:
  
  - mods/load/somefile.js
  - exec/load/somefile.js
  - mods/somefile.js
  - exec/somefile.js
- `exec_path` (string, read-only, v3.15): Full path and filename of JS file executed
- `exec_file` (string, read-only, v3.15): JS filename executed (with no path)
- `exec_dir` (string, read-only, v3.15): Directory of executed JS file
- `startup_dir` (string, read-only, v3.15): Either the configured startup directory in SCFG (for externals) or the CWD when jsexec was started
- `scope` (object, read-only, v3.16): Global scope for this script

### Methods

#### `eval(script)`

Returns `undefined`. Since v3.11.

Evaluate a JavaScript string in its own (secure) context, returning the result

#### `gc(forced=true)`

Returns `void`. Since v3.11.

Perform a garbage collection operation (freeing memory for unused allocated objects), if *forced* is `true` (the default) a garbage collection is always performed, otherwise it is only performed if deemed appropriate by the JavaScript engine

#### `on_exit(to_eval)`

Returns `void`. Since v3.13.

Add a string to evaluate/execute (LIFO stack) upon script's termination (e.g. call of `exit()`)

#### `report_error(error [,fatal=false])`

Returns `void`. Since v3.13.

Report an error using the standard JavaScript error reporting mechanism (including script filename and line number), if *fatal* is `true`, immediately terminates script

#### `flatten_string(string value)`

Returns `void`. Since v3.16.

Flatten a string, optimizing allocated memory used for concatenated strings

#### `exec(string filename [,string startup_dir] object scope [,...])`

Returns `number`. Since v3.17c.

Execute a script within the specified *scope*.  The main difference between this method and `load()` is that scripts invoked in this way can call `exit()` without terminating the caller.  If it does, any `on_exit()` handlers will be evaluated in the script's scope when the script exits. \
NOTE: to get a child of the current scope, you need to create an object in the current scope. An anonymous object can be created using '`new function(){}`'. \
TIP: Use `js.exec.apply()` if you need to pass a variable number of arguments to the executed script.

#### `setTimeout(callback, time [,thisObj])`

Returns `number`. Since v3.19.

Install a timeout timer.  `callback()` will be called `time` (milliseconds) after this function is called. Returns an id which can be passed to `clearTimeout()`

#### `setInterval(callback, period [,thisObj])`

Returns `number`. Since v3.19.

Install an interval timer.  `callback()` will be called every `period` (milliseconds) after `setInterval()` is called. Returns an id which can be passed to `clearInterval()`

#### `clearTimeout(id)`

Returns `void`. Since v3.19.

Remove a timeout timer

#### `clearInterval(id)`

Returns `void`. Since v3.19.

Remove an interval timer

#### `addEventListener(eventName, callback)`

Returns `number`. Since v3.19.

Add a listener that is ran after `js.dispatchEvent(eventName)` is called.  Returns an id to be passed to `js.removeEventListener()`

#### `removeEventListener(id)`

Returns `void`. Since v3.19.

Remove listeners added with `js.addEventListener()`.  `id` can be a string or an id returned by `addEventListener()`.  This does not remove already triggered callbacks from the run queue.

#### `dispatchEvent(eventName [,object thisObj])`

Returns `void`. Since v3.19.

Add all listeners of eventName to the end of the run queue.  If `thisObj` is passed, specifies `this` in the callback (the `js` object is used otherwise).

#### `setImmediate(callback [,thisObj])`

Returns `void`. Since v3.19.

Add `callback` to the end of the run queue. Queued callbacks, ready sockets and due timers take turns

## system

Since v3.10.

Global system-related properties and methods

### Properties

- `name` (string, read-only, v3.10): BBS name
- `operator` (string, read-only, v3.10): Operator name
- `operator_available` (boolean, v3.18b): Operator is available for chat
- `guru` (string, read-only, v3.20): Default Guru (AI) name
- `qwk_id` (string, read-only, v3.10): System QWK-ID (for QWK packets)
- `settings` (number, v3.10): Settings bit-flags (see `SYS_*` in `sbbsdefs.js` for bit definitions)
- `login_settings` (number, v3.20): Login control settings bit-flags (see `LOGIN_*` in `sbbsdefs.js` for bit definitions)
- `inet_addr` (string, read-only, v3.11, also `inetaddr`): Internet address (host or domain name)
- `location` (string, read-only, v3.10): Location (city, state)
- `timezone` (number, read-only, v3.10): Local timezone in SMB format (use *system.zonestr()* to get string representation)
- `tz_offset` (number, read-only, v3.20): Local timezone offset, in minutes, from UTC (negative values represent zones *west* of UTC, positive values represent zones *east* of UTC)
- `date_format` (number, read-only, v3.20c): Date representation (0=Month first, 1=Day first, 2=Year first)
- `date_separator` (string, read-only, v3.20c): Short (8 character) date field-separator
- `date_verbal` (boolean, read-only, v3.20c): Short date month-name displayed verbally instead of numerically
- `birthdate_format` (string, read-only, v3.20c): User birth date input and display format (MM=Month number, DD=Day of month, YYYY=Year)
- `birthdate_template` (string, read-only, v3.20c): User birth date input template
- `phonenumber_template` (string, read-only, v3.21): User phone number input template
- `pwdays` (number, read-only, v3.10): Days between forced user password changes (`0`=*never*)
- `min_password_length` (number, read-only, v3.17c): Minimum number of characters in user passwords
- `max_password_length` (number, read-only, v3.17c): Maximum number of characters in user passwords
- `max_trash_age` (number, read-only, v3.22): Days that messages in a user's mailbox Trash folder are kept (`0`=*never purge*)
- `mailbox_quota` (number, read-only, v3.22): Maximum size of a user's mail, in bytes: the Inbox (spam included) plus the folders, Sent copies and Trash kept by the mailbox library (`0`=*unlimited*), see `User.mailbox_full()`
- `max_msgs_waiting` (number, read-only, v3.22): Maximum number of messages in a user's Inbox before new mail for that user is refused (`0`=*unlimited*), see `User.mailbox_full()`
- `deldays` (number, read-only, v3.10): Days to preserve deleted user records, record will not be reused/overwritten during this period
- `autodel` (number, read-only, v3.17c): Days of user inactivity before auto-deletion (`0`=*disabled*), N/A to P-exempt users
- `last_user` (number, read-only, v3.11, also `lastuser`): Last user record number in user database (includes deleted and inactive user records)
- `last_useron` (string, read-only, v3.10, also `lastuseron`): Name of last user to logoff
- `freediskspace` (number, read-only, v3.10): Amount of free disk space (in bytes)
- `freediskspacek` (number, read-only, v3.10): Amount of free disk space (in kibibytes)
- `nodes` (number, read-only, v3.10): Total number of Terminal Server nodes
- `last_node` (number, read-only, v3.10, also `lastnode`): Last displayable node number
- `mqtt_enabled` (boolean, read-only, v3.20): MQTT support (connection to MQTT broker) is enabled
- `lightbar_sounds` (boolean, read-only, v3.22): Lightbars play the `Lightbar*Sound` text strings' sounds
- `newuser_password` (string, read-only, v3.10): New user password (NUP, optional)
- `newuser_magic_word` (string, read-only, v3.10): New user magic word (optional)
- `newuser_level` (number, read-only, v3.10): New user security level
- `newuser_flags1` (number, read-only, v3.10): New user flag set #1
- `newuser_flags2` (number, read-only, v3.10): New user flag set #2
- `newuser_flags3` (number, read-only, v3.10): New user flag set #3
- `newuser_flags4` (number, read-only, v3.10): New user flag set #4
- `newuser_restrictions` (number, read-only, v3.10): New user restriction flags
- `newuser_exemptions` (number, read-only, v3.10): New user exemption flags
- `newuser_credits` (number, read-only, v3.10): New user credits
- `newuser_minutes` (number, read-only, v3.10): New user extra minutes
- `newuser_command_shell` (string, read-only, v3.10): New user default command shell
- `newuser_editor` (string, read-only, v3.10): New user default external editor
- `newuser_settings` (number, read-only, v3.10): New user default settings
- `newuser_download_protocol` (string, read-only, v3.10): New user default file transfer protocol (command key)
- `newuser_expiration_days` (number, read-only, v3.10): New user expiration days
- `newuser_questions` (number, read-only, v3.10): New user questions/prompts (see `UQ_*` in `sbbsdefs.js` for bit definitions)
- `newuser_questions_optional` (number, read-only, v3.22): New user questions that may be left unanswered, by their `UQ_*` bits (`UQ_NONETMAIL` for the e-mail address)
- `newuser_gender_options` (string, read-only, v3.22): Gender choices offered to users, one character each (e.g. `MFX`)
- `expired_level` (number, read-only, v3.10): Expired user security level
- `expired_flags1` (number, read-only, v3.10): Expired user flag set #1
- `expired_flags2` (number, read-only, v3.10): Expired user flag set #2
- `expired_flags3` (number, read-only, v3.10): Expired user flag set #3
- `expired_flags4` (number, read-only, v3.10): Expired user flag set #4
- `expired_restrictions` (number, read-only, v3.10): Expired user restriction flags
- `expired_exemptions` (number, read-only, v3.10): Expired user exemption flags
- `node_dir` (string, read-only, v3.10): Current node directory
- `ctrl_dir` (string, read-only, v3.10): Control file directory
- `data_dir` (string, read-only, v3.10): Data file directory
- `text_dir` (string, read-only, v3.10): Text file directory
- `temp_dir` (string, read-only, v3.10): Temporary file directory
- `exec_dir` (string, read-only, v3.10): Executable file directory
- `mods_dir` (string, read-only, v3.10): Modified modules directory (optional)
- `logs_dir` (string, read-only, v3.10): Log file directory
- `devnull` (string, read-only, v3.11): Platform-specific "null" device filename
- `temp_path` (string, read-only, v3.12): Platform-specific temporary file directory
- `cmd_shell` (string, read-only, v3.14): Platform-specific command processor/shell
- `clock_ticks` (number, read-only, v3.11): Amount of elapsed time in clock 'ticks'
- `clock_ticks_per_second` (number, read-only, v3.11): Number of clock ticks per second
- `timer` (number, read-only, v3.14): High-resolution timer, in seconds (fractional seconds supported)
- `stats_interval` (number, v3.21): System statistics interval (cache duration) in seconds
- `local_host_name` (string, read-only, v3.11): Private host name that uniquely identifies this system on the local network
- `name_servers` (array, read-only, v3.18c): Array of nameservers in use by the system
- `host_name` (string, read-only, v3.10h): Public host name that uniquely identifies this system on the Internet (usually the same as *system.inet_addr*)
- `socket_lib` (string, read-only, v3.10): Socket library version information
- `uptime` (number, read-only, v3.10f): Time/date system was brought online (in time_t format)
- `full_version` (string, read-only, v3.10): Synchronet full version information (e.g. '3.10k Beta Debug')
- `git_branch` (string, read-only, v3.18c): Synchronet Git repository branch name
- `git_hash` (string, read-only, v3.18c): Synchronet Git repository commit hash
- `git_date` (string, read-only, v3.20): Synchronet Git repository commit date/time
- `compiled_when` (string, read-only, v3.10): Date and time compiled
- `version` (string, read-only, v3.10): Synchronet version number (e.g. '3.10')
- `revision` (string, read-only, v3.10): Synchronet revision letter (e.g. 'k')
- `beta_version` (string, read-only, v3.11): Synchronet alpha/beta designation (e.g. ' beta')
- `version_notice` (string, read-only, v3.10): Synchronet version notice (includes version and platform)
- `version_num` (number, read-only, v3.13b): Synchronet version number in decimal (e.g. 31301 for v3.13b)
- `version_hex` (number, read-only, v3.13b): Synchronet version number in hexadecimal (e.g. 0x31301 for v3.13b)
- `git_time` (number, read-only, v3.20): Synchronet Git repository commit date/time (seconds since Unix epoch)
- `platform` (string, read-only, v3.10): Platform description (e.g. 'Win32', 'Linux', 'FreeBSD')
- `architecture` (string, read-only, v3.15): Architecture description (e.g. 'i386', 'i686', 'x86_64')
- `msgbase_lib` (string, read-only, v3.10): Message base library version information
- `compiled_with` (string, read-only, v3.10): Compiler used to build Synchronet
- `copyright` (string, read-only, v3.10): Synchronet copyright display
- `js_version` (string, read-only, v3.10): JavaScript engine version information
- `os_version` (string, read-only, v3.10): Operating system version information
- `fido_addr_list` (array, read-only, v3.12): Array of FidoNet Technology Network (FTN) addresses associated with this system
- `inet_domain_list` (array, read-only, v3.22): Array of this system's Internet domain names and patterns (read-only): the first element is the system's primary Internet address (*inet_addr*), followed by the configured additional domains in order; use `system.findstr(system.inet_domain_list, host)` to check whether a host name is one of this system's domains, and `User.can_send_from_domain()` to check whether a user may send from a domain
- `shell` (object, read-only, v3.22): Associative array of the configured command shells (read-only), using the internal code (as in `user.command_shell`) as index; the same objects as the elements of *shell_list*
- `shell_list` (array, read-only, v3.22): Array of the configured command shells (read-only), in configuration order; the same objects as the properties of *shell*

### Methods

#### `username(user_number [,empty_if_deleted=false])`

Returns `string`. Since v3.11.

Return name of user in specified user record *number*, or empty string if not found. A deleted user's record returns `DELETED USER`, or an empty string if *empty_if_deleted* is `true` (*empty_if_deleted* argument added in v3.22)

#### `alias(alias)`

Returns `string`. Since v3.10.

Return name of user that matches alias (if found in `ctrl/alias.cfg`)

#### `find_login_id(user-id)`

Returns `number`. Since v3.20.

Find a user's login ID (alias, real name, or number), returns matching user record number or 0 if not found

#### `matchuser(username [,sysop_alias=true])`

Returns `number`. Since v3.10.

Exact user name matching, returns number of user whose name/alias matches *username*  or 0 if not found, matches well-known sysop aliases by default

#### `matchuserdata(field, data [,bool match_del=false] [,number usernumber] [,bool match_next=false])`

Returns `number`. Since v3.10.

Search user database for data in a specific field (see `U_*` in `sbbsdefs.js`).\
If *match_del* is `true`, deleted user records are searched, returns first matching user record number, optional *usernumber* specifies user record to skip, or record at which to begin searching if optional *match_next* is `true`.

#### `trashcan(basename, find_string)`

Returns `boolean`. Since v3.10.

Search `text/`*`basename`*`.can` for pseudo-regexp

#### `findstr(string|array path/filename_or_lines, find_string)`

Returns `boolean`. Since v3.10.

Search any trashcan/filter file or array of pattern strings (in `*.can` format) for *find_string*

#### `zonestr([timezone=*local*])`

Returns `string`. Since v3.10.

Convert time zone integer to string, defaults to system timezone if *timezone* not specified

#### `timestr([time=*current*])`

Returns `string`. Since v3.10.

Convert time_t integer into a time string, defaults to current time if *time* not specified

#### `datestr([time=*current*])`

Returns `string`. Since v3.10.

Convert time_t integer into a short (8 character) date string, in either numeric or verbal format (depending on system preference), defaults to current date if *time* not specified. If *time* is a string in numeric date format, returns the parsed time_t value as a number.

#### `secondstr(seconds [,bool verbose=true])`

Returns `string`. Since v3.10.

Convert a duration in seconds into a string in `hh:mm:ss` format

#### `minutestr(minutes [,bool estimate=false] [,bool words=false])`

Returns `string`. Since v3.21.

Convert a duration in minutes into a string in `'DDd HHh MMm'`, `'X.Yh'` or `'X.h hours'` format

#### `spamlog([protocol] [,action] [,reason] [,host] [,ip] [,to] [,from])`

Returns `boolean`. Since v3.10.

Log a suspected SPAM attempt

#### `hacklog([protocol] [,user] [,text] [,host] [,ip] [,port])`

Returns `boolean`. Since v3.10.

Log a suspected hack attempt

#### `filter_ip([protocol] [,reason] [,host] [,ip] [,username] [,filename] [,number duration-in-seconds])`

Returns `boolean`. Since v3.11.

Add an IP address (with comment) to an IP filter file. If filename is not specified, the ip.can file is used

#### `get_node(node_number)`

Returns `object`. Since v3.17c.

Read a node data record all at once (and leaving the record unlocked) returning an object matching the elements of `system.node_list`

#### `get_node_message(node_number)`

Returns `string`. Since v3.11.

Read any messages waiting for the specified node and return in a single string or *null* if none are waiting

#### `put_node_message(node_number, message_text)`

Returns `boolean`. Since v3.10.

Send a node a short text message, delivered immediately

#### `get_telegram(user_number)`

Returns `string`. Since v3.11.

Return any short text messages waiting for the specified user or *null* if none are waiting

#### `put_telegram(user_number, message_text)`

Returns `boolean`. Since v3.10.

Send a user a short text message, delivered immediately or during next logon

#### `notify(user_number, subject [,message_text] [,reply_to_address])`

Returns `boolean`. Since v3.18b.

Notify a user or operator via both email and a short text message about an important event

#### `qwk_pack(number|string user_number_or_hub_id)`

Returns `object`. Since v3.22.

Create a QWK packet of new messages for the specified (off-line) user in `data/file/`, or a REP packet for the specified QWKnet hub (`data/`*`HUBID`*`.REP`, merged into an unsent one), returns an object with `result` (`"ok"`, `"empty"`, `"busy"`, `"throttled"`, `"user_online"`, `"bad_user"`, `"bad_hub"` or `"failed"`), `msgs` (number of messages packed) and, upon success, `path` (the packet file created)

#### `qwk_unpack(number|string user_number_or_hub_id, path)`

Returns `object`. Since v3.22.

Import a QWK reply (REP) packet from the specified user, or a QWK packet from the specified QWKnet hub, returns an object with `result` (see `qwk_pack()`); the packet file is removed upon success or kept as a `.bad` file (in `data/file/` for a user, `data/` for a hub) upon failure

#### `new_user(name/alias [,client object])`

Returns `object`. Since v3.10. Also `newuser()`.

Create a new user record, returns a new [User object](#user) representing the new user account, on success.\
returns a numeric error code on failure.\
The user's chat handle defaults to their *name/alias* (truncated to 8 characters).

#### `del_user(user_number)`

Returns `boolean`. Since v3.16.

Delete the specified user account

#### `undel_user(user_number)`

Returns `boolean`. Since v3.21.

Un-delete the specified user account

#### `exec(command-line)`

Returns `number`. Since v3.11.

Execute a native system/shell command-line, returns *0* on success

#### `popen(command-line)`

Returns `array`. Since v3.11.

Execute a native system/shell command-line, returns array of captured output lines (standard output only) on success

#### `check_syspass(password)`

Returns `boolean`. Since v3.11.

Compare the supplied *password* against the system password and returns `true` if it matches

#### `check_name(name/alias [,bool unique=true])`

Returns `boolean`. Since v3.15.

Check that the provided name/alias string is suitable for a new user account, returns `true` if it is valid and (optionally) if it is unique

#### `check_realname(name)`

Returns `boolean`. Since v3.21.

Check that the provided real user name string is suitable for a new user account, returns `true` if it is valid

#### `check_password(password)`

Returns `boolean`. Since v3.21.

Check that the provided string is suitable for a new user password, returns `true` if it meets the system criteria for a user password.\
Does **not** check the `password.can` file.

#### `random_password([length=8] [,user object])`

Returns `string`. Since v3.22.

Generate a password of the kind given to new users: letters and digits, leaving out those easily mistaken for others (0, O, 1, I and L). The *length* defaults to 8, but the password is at least the minimum and at most the maximum password length.\
The password meets the system's password rules and, with a [User object](#user), is one that user could choose (e.g. not containing their name, alias or handle). A longer one is generated when needed (e.g. for high quality passwords with a high minimum length). Returns `null` if no acceptable password can be generated.

#### `check_netmail_addr(address)`

Returns `boolean`. Since v3.21.

Check if the specified *address* is in a supported NetMail address format, returns `true` if it is supported

#### `check_birthdate(string)`

Returns `boolean`. Since v3.21.

Check if the specified *string* is a valid birth date, returns `true` if it is valid

#### `check_filename(filename)`

Returns `boolean`. Since v3.19c.

Verify that the specified *filename* string is legal and allowed for upload by users (based on system configuration and filter files), returns `true` if the filename is allowed

#### `allowed_filename(filename)`

Returns `boolean`. Since v3.19c.

Verify that the specified *filename* string is allowed for upload by users (based on system configuration), returns `true` if the filename is allowed

#### `safest_filename(filename)`

Returns `boolean`. Since v3.19c.

Verify that the specified *filename* string contains only the safest subset of characters

#### `illegal_filename(filename)`

Returns `boolean`. Since v3.19c.

Check if the specified *filename* string contains illegal characters or sequences, returns `true` if it is an illegal filename

#### `check_pid(process-ID)`

Returns `boolean`. Since v3.15.

Check that the provided process ID is a valid executing process on the system, returns `true` if it is valid

#### `terminate_pid(process-ID)`

Returns `boolean`. Since v3.15.

Terminate executing process on the system with the specified process ID, returns `true` on success

#### `text(number|string index_or_id)`

Returns `string`. Since v3.18c.

Return specified text string (see `bbs.text()` for details) or `null` if invalid *index* or *id* specified.\
The *string id* support was added in v3.20.

## system.stats

Since v3.10.

System statistics

### Properties

- `total_logons` (number, read-only, v3.10): Total logons
- `logons_today` (number, read-only, v3.10): Logons today
- `total_timeon` (number, read-only, v3.10): Total time used
- `timeon_today` (number, read-only, v3.10): Time used today
- `total_files` (number, read-only, v3.10): Total files in file bases
- `files_uploaded_today` (number, read-only, v3.10): Files uploaded today
- `bytes_uploaded_today` (number, read-only, v3.10): Bytes uploaded today
- `files_downloaded_today` (number, read-only, v3.10): Files downloaded today
- `bytes_downloaded_today` (number, read-only, v3.10): Bytes downloaded today
- `total_messages` (number, read-only, v3.10): Total messages in message bases
- `messages_posted_today` (number, read-only, v3.10): Messages posted today
- `total_email` (number, read-only, v3.10): Total messages in mail base
- `email_sent_today` (number, read-only, v3.10): Email sent today
- `total_feedback` (number, read-only, v3.10): Total feedback messages waiting
- `feedback_sent_today` (number, read-only, v3.10): Feedback sent today
- `total_users` (number, read-only, v3.10): Total user records (does not include deleted or inactive user records)
- `new_users_today` (number, read-only, v3.10): New users today
- `node_gets` (number, read-only, v3.17c)

## system.node_list

Since v3.10.

Terminal Server node listing

### Properties

- `status` (number, v3.10): Status (see `nodedefs.js` for valid values)
- `vstatus` (string, read-only, v3.20): Verbal status
- `errors` (number, v3.10): Error counter
- `action` (number, v3.10): Current user action (see `nodedefs.js`)
- `activity` (string, read-only, v3.20): Current user activity
- `useron` (number, v3.10): Current user number
- `connection` (number, v3.10): Connection speed (`0xffff` = Telnet or RLogin)
- `misc` (number, v3.10): Miscellaneous bit-flags (see `nodedefs.js`)
- `aux` (number, v3.10): Auxiliary value
- `extaux` (number, v3.10): Extended auxiliary value
- `dir` (string, read-only, v3.15): Node directory

## system.shell

Since v3.22.

Associative array of the configured command shells (use internal code as index)

### Properties

- `code` (string, read-only, v3.22): Internal code, as in `user.command_shell`
- `name` (string, read-only, v3.22): Name
- `ars` (string, read-only, v3.22): Access requirements (see `User.compare_ars()`)
- `settings` (number, read-only, v3.22): Toggle options (bit-flags)

## system.shell_list

Since v3.22.

Array of the configured command shells

### Properties

- `code` (string, read-only, v3.22): Internal code, as in `user.command_shell`
- `name` (string, read-only, v3.22): Name
- `ars` (string, read-only, v3.22): Access requirements (see `User.compare_ars()`)
- `settings` (number, read-only, v3.22): Toggle options (bit-flags)

## server

Since v3.10.

Server-specific properties

### Properties

- `version` (string, read-only, v3.10): Server name and version number
- `version_detail` (string, read-only, v3.10): Detailed version/build information
- `interface_ip_address` (string, read-only, v3.11): First bound IPv4 address (`0.0.0.0` = *ANY*) (obsolete since 3.17, see interface_ip_addr_list)
- `options` (number, v3.11): Bit-field of server-specific startup options
- `clients` (number, read-only, v3.11): Number of active clients (if available)
- `max_inactivity` (number, read-only, v3.22): Maximum client inactivity, in seconds, before the server disconnects the client (Terminal Server: the session limit, *MaxSessionInactivity*, see `console.max_socket_inactivity` for the limit in force at the moment; `0` = the server has no single inactivity limit)
- `interface_ip_addr_list` (array, read-only, v3.17): Array of IP addresses of bound network interface (`0.0.0.0` = *ANY*)

## client

Since v3.10.

Represents a TCP/IP client session

### Properties

- `ip_address` (string, read-only, v3.10): Client's IPv4 or IPv6 address
- `host_name` (string, read-only, v3.10): Client's host name (up to 64 characters)
- `port` (number, read-only, v3.10): Client's TCP or UDP port number
- `connect_time` (number, read-only, v3.10): Date/time of initial connection (in time_t format)
- `protocol` (string, read-only, v3.10): Protocol/service name (e.g. 'Telnet', 'FTP', etc.)
- `user_name` (string, read-only, v3.10): User's name/alias
- `user_number` (number, read-only, v3.17c): User's number (non-zero if logged in)
- `socket` (object, read-only, v3.10): Instance of [Socket class](#socket) representing client's TCP/IP connection

## bbs

Since v3.10.

Controls the Terminal Server (traditional BBS) experience

### Properties

- `sys_status` (number, v3.10): System status bit-flags (see `SS_*` in `sbbsdefs.js` for bit definitions)
- `startup_options` (number, v3.10): Startup options bit-flags (see `BBS_OPT_*` in `sbbsdefs.js` for bit definitions)
- `answer_time` (number, v3.10): Answer time, in *time_t* format
- `logon_time` (number, v3.10): Logon time, in *time_t* format
- `logon_number` (number, read-only, v3.22): System logon number of the current user's logon, or 0 if the logon was not counted in the system statistics
- `start_time` (number, v3.14): Time from which user's time left is calculated, in *time_t* format
- `new_file_time` (number, v3.10): Current file new-scan time, in *time_t* format
- `last_new_file_time` (number, v3.10): Previous file new-scan time, in *time_t* format
- `online` (number, v3.10): Online (see `ON_*` in `sbbsdefs.js` for valid values)
- `time_left` (number, read-only, v3.11, also `timeleft`): Time left (in seconds)
- `event_time` (number, read-only, v3.11): Time of next exclusive event (in *time_t* format), or 0 if none
- `event_code` (string, read-only, v3.11): Internal code of next exclusive event
- `first_node` (number, read-only, v3.20): First node number (of this instance of Synchronet)
- `last_node` (number, read-only, v3.20): Last node number (of this instance of Synchronet)
- `node_num` (number, read-only, v3.10): Current node number
- `node_settings` (number, v3.10): Current node settings bit-flags (see `NM_*` in `sbbsdefs.js` for bit definitions)
- `node_status` (number, read-only, v3.17): Current node status value (see `nodedefs.js` for valid values)
- `node_errors` (number, read-only, v3.17): Current node error counter
- `node_action` (number, v3.10): Current node action (see `nodedefs.js` for valid values)
- `node_useron` (number, read-only, v3.17): Current node user number (*useron* value)
- `node_connection` (number, read-only, v3.17): Current node connection type (see `nodedefs.js` for valid values)
- `node_misc` (number, read-only, v3.17): Current node misc value (see `nodedefs.js` for valid values)
- `node_aux` (number, read-only, v3.17): Current node aux value
- `node_extaux` (number, read-only, v3.17): Current node extended aux (*extaux*) value
- `node_val_user` (number, v3.10): Validation feedback user for this node (or 0 for no validation feedback required)
- `logon_ulb` (number, v3.10): Bytes uploaded during this session
- `logon_dlb` (number, v3.10): Bytes downloaded during this session
- `logon_uls` (number, v3.10): Files uploaded during this session
- `logon_dls` (number, v3.10): Files downloaded during this session
- `logon_posts` (number, v3.10): Messages posted during this session
- `logon_emails` (number, v3.10): E-mails sent during this session
- `logon_fbacks` (number, v3.10): Feedback messages sent during this session
- `posts_read` (number, v3.10): Messages read during this session
- `menu_dir` (string, v3.10): Menu subdirectory (overrides default)
- `menu_file` (string, v3.10): Menu file (overrides default)
- `main_cmds` (number, v3.10): Total main menu commands received from user during this session
- `file_cmds` (number, v3.10): Total file menu commands received from user during this session
- `curgrp` (number, v3.10): Current message group
- `cursub` (number, v3.10): Current message sub-board
- `cursub_code` (string, v3.14): Current message sub-board internal code
- `curlib` (number, v3.10): Current file library
- `curdir` (number, v3.10): Current file directory
- `curdir_code` (string, v3.14): Current file directory internal code
- `connection` (string, read-only, v3.10): Remote connection type
- `rlogin_name` (string, v3.10): Login name given during RLogin negotiation
- `rlogin_password` (string, v3.15): Password specified during RLogin negotiation
- `rlogin_terminal` (string, v3.16): Terminal specified during RLogin negotiation
- `client_name` (string, v3.10): Client name
- `errorlevel` (number, read-only, v3.12): Error level returned from last executed external program
- `smb_group` (string, read-only, v3.10): Message group name of message being read
- `smb_group_desc` (string, read-only, v3.10): Message group description of message being read
- `smb_group_number` (number, read-only, v3.10): Message group number of message being read
- `smb_sub` (string, read-only, v3.10): Sub-board name of message being read
- `smb_sub_desc` (string, read-only, v3.10): Sub-board description of message being read
- `smb_sub_code` (string, read-only, v3.10): Sub-board internal code of message being read
- `smb_sub_number` (number, read-only, v3.10): Sub-board number of message being read
- `smb_attr` (number, read-only, v3.10): Message base attributes
- `smb_last_msg` (number, read-only, v3.10): Highest message number in message base
- `smb_total_msgs` (number, read-only, v3.10): Total number of messages in message base
- `smb_msgs` (number, read-only, v3.10): Number of messages loaded from message base
- `smb_curmsg` (number, v3.10): Current message number in message base
- `msg_to` (string, read-only, v3.10): Message recipient name
- `msg_to_ext` (string, read-only, v3.10): Message recipient extension
- `msg_to_net` (string, read-only, v3.10): Message recipient network address
- `msg_to_agent` (number, read-only, v3.10): Message recipient agent type
- `msg_from` (string, read-only, v3.10): Message sender name
- `msg_from_ext` (string, read-only, v3.10): Message sender extension
- `msg_from_net` (string, read-only, v3.10): Message sender network address
- `msg_from_bbsid` (string, read-only, v3.18c): Message sender BBS ID
- `msg_from_agent` (number, read-only, v3.10): Message sender agent type
- `msg_replyto` (string, read-only, v3.10): Message reply-to name
- `msg_replyto_ext` (string, read-only, v3.10): Message reply-to extension
- `msg_replyto_net` (string, read-only, v3.10): Message reply-to network address
- `msg_replyto_agent` (number, read-only, v3.10): Message reply-to agent type
- `msg_subject` (string, read-only, v3.10): Message subject
- `msg_date` (number, read-only, v3.10): Message date/time
- `msg_timezone` (number, read-only, v3.10): Message time zone
- `msg_date_imported` (number, read-only, v3.10): Message date/time imported
- `msg_attr` (number, read-only, v3.10): Message attributes
- `msg_auxattr` (number, read-only, v3.10): Message auxiliary attributes
- `msg_netattr` (number, read-only, v3.10): Message network attributes
- `msg_offset` (number, read-only, v3.10): Message header offset
- `msg_number` (number, v3.10): Message number (unique, monotonically incrementing)
- `msg_expiration` (number, read-only, v3.10): Message expiration
- `msg_forwarded` (number, read-only, v3.10): Message forwarded
- `msg_thread_id` (number, read-only, v3.16, also `msg_thread_orig`): Message thread identifier (0 if unknown)
- `msg_thread_back` (number, read-only, v3.12): Message thread, back message number
- `msg_thread_next` (number, read-only, v3.10): Message thread, next message number
- `msg_thread_first` (number, read-only, v3.10): Message thread, message number of first reply to this message
- `msg_id` (string, read-only, v3.10): Message identifier
- `msg_reply_id` (string, read-only, v3.10): Message replied-to identifier
- `msg_delivery_attempts` (number, read-only, v3.10): Message delivery attempt counter
- `msghdr_top_of_screen` (number, read-only, v3.17c): Message header displayed at top-of-screen
- `file_name` (string, read-only, v3.17): File name
- `file_description` (string, read-only, v3.17): File description
- `file_dir_number` (number, read-only, v3.17): File directory (number)
- `file_attr` (number, read-only, v3.17): File attribute flags
- `file_date` (number, read-only, v3.17): File date
- `file_size` (number, read-only, v3.17): File size (in bytes)
- `file_credits` (number, read-only, v3.17): File credit value
- `file_uploader` (string, read-only, v3.17): File uploader (user name)
- `file_upload_date` (number, read-only, v3.17): File upload date
- `file_download_date` (number, read-only, v3.17): File last-download date
- `file_download_count` (number, read-only, v3.17): File download count
- `download_cps` (number, read-only, v3.20): Most recent file download rate (in characters/bytes per second)
- `batch_upload_total` (number, read-only, v3.10): Number of files in batch upload queue
- `batch_dnload_total` (number, read-only, v3.10): Number of files in batch download queue
- `batch_dnload_bytes` (number, read-only, v3.21): Number of bytes in batch download queue
- `batch_dnload_cost` (number, read-only, v3.21): Cost (in credits) to download all files in batch download queue
- `batch_dnload_time` (number, read-only, v3.21): Estimated time (in seconds) to download all files in batch download queue
- `command_str` (string, v3.14): Current command shell/module *command string* value (see `STR` @-code)
- `optext` (string, v3.21): Optional text string to be displayed to user in a menu/text file (see `OPTEXT` @-code)

### Methods

#### `atcode(code_string)`

Returns `string`. Since v3.10.

Return @-code value, specified *code* string does not include @ character delimiters.

#### `expand_atcodes(string text [,object msg_header] [,bool measure=false] or string text, object file, string dir_code [,bool measure=false])`

Returns `string`. Since v3.20.

Return string with @-code expanded values (some formatting and @-codes are not supported), using optional `msg_header` for `MSG_*` codes, or a FileBase `file` metadata object in the directory with internal code `dir_code` for `FILE_*` codes. With *measure* `true`, @-codes that act rather than print text (e.g. `CLS`, `PAUSE`, `HOT`, `EXEC:`) are skipped, returning only the text the string would print, e.g. to measure its width (*measure* argument added in v3.22)

#### `text(number|string index_or_id [,bool default_text=false])`

Returns `string`. Since v3.10.

Return current text string (specified via 1-based string index number or identifier string) from `text.dat`, `text.ini` or replacement text or *null* upon error

*New in v3.20:*\
Passing *string* identifier (`id`) for fast/cached look-up of text string by ID.\
Use `bbs.text.`*`ID`*`` to obtain a text string index number from its corresponding ID (name).\
The `default_text` argument can be used to get a *default* language (i.e. `text.dat` file) string value.

#### `replace_text(number|string index_or_id, text)`

Returns `boolean`. Since v3.10.

Replace specified `text.dat` or `text.ini` string in memory.

#### `revert_text([number|string index_or_id])`

Returns `boolean`. Since v3.10.

Revert specified text string to original `text.dat` or `text.ini` string; if *index* and *id* are unspecified, reverts all text strings.

#### `load_text(filename)`

Returns `boolean`. Since v3.10.

Load alternate text strings (in `text.dat` or `text.ini` format) from a file in the ctrl directory.A `.dat` extension is automatically added to the filename if no extension was specified.\
Note: `text.ini` support added to this method in v3.20c.

#### `load_user_text()`

Returns `boolean`. Since v3.20.

Load text strings from the user's selected language (`ctrl/text.*.ini`) file.

#### `newuser()`

Returns `void`. Since v3.10.

Initiate interactive new user registration procedure.

#### `login(user_name [,password_prompt] [,user_password] [,system_password])`

Returns `boolean`. Since v3.10.

Login with *user_name*, displaying *password_prompt* for user's password (if required), optionally supplying the user's password and the system password as arguments so as to not be prompted.

#### `logon()`

Returns `boolean`. Since v3.10.

Initiate interactive user-logon procedure.

#### `logoff([prompt=true])`

Returns `boolean`. Since v3.15.

Initiate interactive user-logoff procedure, pass `false` for *prompt* argument to avoid yes/no prompt, returns `false` if denied logoff, hangs-up (disconnects) upon completion of logoff.

#### `logout()`

Returns `void`. Since v3.10.

Initiate non-interactive user-logout procedure, invoked implicitly upon user-disconnect. Only invoke this method to force a logout without a disconnect.

#### `hangup()`

Returns `void`. Since v3.10.

Hang-up (disconnect) the connected user/client immediately.

#### `nodesync([clear-line=false])`

Returns `void`. Since v3.10. Also `node_sync()`.

Synchronize with node database, checks for messages, interruption, etc. (AKA node_sync), clears the current console line if there's a message to print when *clear-line* is `true`.

#### `auto_msg()`

Returns `void`. Since v3.10.

Read/create system's auto-message.

#### `time_bank()`

Returns `void`. Since v3.10.

Enter the time banking system.

#### `email_sec()`

Returns `void`. Since v3.21.

Enter the E-Mail section.

#### `qwk_sec()`

Returns `void`. Since v3.10.

Enter the QWK message packet upload/download/config section.

#### `qwk_download()`

Returns `boolean`. Since v3.22.

Pack and send a QWK packet of new messages to the user. Message scan pointers are advanced only if the packet is sent successfully. The node's temporary directory is cleared afterwards.\
Returns `true` if the packet was sent.

#### `qwk_upload()`

Returns `boolean`. Since v3.22.

Receive and import a QWK reply (REP) packet from the user.\
Returns `true` if a REP packet was received and imported.

#### `get_archive_formats()`

Returns `array`. Since v3.22.

Returns an array of the archive formats (file extensions) the current user may choose for QWK packets.

#### `text_sec()`

Returns `void`. Since v3.10.

Enter the text files section.

#### `xtrn_sec([section])`

Returns `void`. Since v3.10.

Enter the external programs section (or go directly to the specified *section*).

#### `chat_sec()`

Returns `void`. Since v3.20.

Enter the chat section/menu.

#### `xfer_policy()`

Returns `void`. Since v3.10.

Display the file transfer policy.

#### `xfer_prot_menu([bool upload=false] [,bool batch=false])`

Returns `string`. Since v3.20.

Display file transfer protocol menu, returns protocol command keys.

#### `batch_menu()`

Returns `void`. Since v3.10.

Enter the batch file transfer menu.

#### `batch_download()`

Returns `boolean`. Since v3.10.

Start a batch download.

#### `batch_add_list(list_filename)`

Returns `void`. Since v3.10.

Add file list to batch download queue.

#### `batch_add_file(dir_code, filename)`

Returns `boolean`. Since v3.22.

Add a file, in the directory with internal code `dir_code`, to the batch download queue, displaying the reason when it can't be added. Returns `false` if it wasn't added or there's no such file.

#### `view_file_info(dir_code, filename [,extended=true] [,search])`

Returns `number`. Since v3.22.

Display a file's extended information (or, when `extended` is `false`, its contents) and prompt for an action, as the built-in file lister does. When *search* (a search expression) is specified, an Extended File Info module may highlight what it found. Returns -1 if the file was added to the batch download queue, 1 for next (also returned when there's no such file), -2 for previous, or 0 for quit.

#### `remove_file(dir_code, filename [,delete_file=false] [,remove_credits=false])`

Returns `boolean`. Since v3.22.

Remove a file from a file base directory (and optionally delete it from disk and remove the uploader's credits for it), if the current user may remove files from that directory.

#### `move_file(dir_code, filename, dest_dir_code)`

Returns `boolean`. Since v3.22.

Move a file to another file base directory, if the current user may remove files from the directory it's in and may access the destination directory.

#### `can_view_file(dir_code, filename)`

Returns `boolean`. Since v3.22.

Whether the current user may view the file's contents (a file viewer is configured for it that the user may use)

#### `batch_dnload_list()`

Returns `array`. Since v3.22.

Get the files in the current user's batch download queue: an array of objects with `name` (the filename) and `dir` (the directory's internal code, when the directory still exists) properties

#### `batch_sort([upload_queue=false])`

Returns `boolean`. Since v3.20.

Sort the batch download or batch upload queue.

#### `batch_clear([upload_queue=false])`

Returns `boolean`. Since v3.20.

Clear the batch download or batch upload queue.

#### `batch_remove(bool upload_queue, string filename_or_pattern or bool upload_queue, number index)`

Returns `number`. Since v3.20.

Remove one or more files from the batch download or batch upload queue.

#### `view_file(filename)`

Returns `boolean`. Since v3.19.

List contents of specified filename (complete path).

#### `send_file(filename [,protocol] [,description] [,autohang=true])`

Returns `boolean`. Since v3.14.

Send specified filename (complete path) to user via user-prompted (or optionally specified) protocol.\
The optional *description* string is used for logging purposes.\
When *autohang* is `true`, disconnect after transfer based on user's default setting.

#### `receive_file(filename [,protocol] [,autohang=true])`

Returns `boolean`. Since v3.14.

Received specified filename (complete path) from user via user-prompted (or optionally specified) protocol.\
When *autohang* is `true`, disconnect after transfer based on user's default setting.

#### `temp_xfer()`

Returns `void`. Since v3.10.

Enter the temporary file tranfer menu.

#### `user_sync()`

Returns `void`. Since v3.10.

Read the current user data from the database.

#### `user_config()`

Returns `void`. Since v3.10.

Enter the user settings configuration menu.

#### `sys_info()`

Returns `void`. Since v3.10.

Display system information.

#### `sub_info([sub-board=*current*])`

Returns `void`. Since v3.10.

Display message sub-board information (current *sub-board*, if unspecified).

#### `dir_info([directory=*current*])`

Returns `void`. Since v3.10.

Display file directory information (current *directory*, if unspecified).

#### `user_info()`

Returns `void`. Since v3.10.

Display current user information.

#### `ver([number p_mode=P_CENTER | P_80COLS] [,bool verbose=true])`

Returns `void`. Since v3.10.

Display BBS software version information.

#### `sys_stats()`

Returns `void`. Since v3.10.

Display system statistics.

#### `node_stats([number node=*current*])`

Returns `void`. Since v3.10.

Display current (or specified) node statistics.

#### `list_users([mode=UL_ALL])`

Returns `void`. Since v3.10.

Display user list(see `UL_*` in `sbbsdefs.js` for valid *mode* values).

#### `edit_user([number user=*current*])`

Returns `void`. Since v3.10.

Enter the user editor.

#### `change_user([string|number username_or_number])`

Returns `boolean`. Since v3.10.

Change to a different user.\
Will prompt for user name or number when none is passed.

#### `matchuserdata(field, data [,bool match_del=false] [,number usernumber] [,bool match_next=false])`

Returns `number`. Since v3.21.

Search user database for data in a specific field, with progress indication. See `system.matchuserdata()` for more details on usage.

#### `list_logons([arguments])`

Returns `void`. Since v3.10.

Display the logon list (optionally passing arguments to the logon list module).

#### `read_mail([number which=MAIL_YOUR] [,number user=*current*] [,number loadmail_mode=0] [,bool listmsgs=true])`

Returns `number`. Since v3.10.

Read private e-mail(see `MAIL_*` in `sbbsdefs.js` for valid *which* values), returns user-modified loadmail_mode value.

#### `email(number to_user [,number mode=WM_EMAIL] [,string top=none] [,string subject=none] [,object reply_header])`

Returns `boolean`. Since v3.10.

Send private e-mail to a local user.

#### `netmail([string|array address_or_addresses] [,number mode=WM_NONE] [,string subject=none] [,object reply_header])`

Returns `boolean`. Since v3.10.

Send private netmail.

#### `bulk_mail([ars])`

Returns `void`. Since v3.10.

Send bulk private e-mail, if *ars* not specified, prompt for destination users.

#### `upload_file([directory=*current*] [,string filename=undefined])`

Returns `boolean`. Since v3.10.

Upload file to file directory specified by number or internal code.\
Will prompt for filename when none is passed.

#### `batch_upload()`

Returns `boolean`. Since v3.20.

Start a batch upload of one or more files.\
The user's batch upload queue must have one or more files or an 'Uploads' directory must be configured (`file_area.upload_dir` is not `undefined`).\
Returns `true` if one or more blind-uploads were received and all files in the batch upload queue (if any) were received successfully.

#### `bulk_upload([directory=*current*])`

Returns `boolean`. Since v3.10.

Add files (already in local storage path) to file directory specified by number or internal code.

#### `export_filelist(filename [,number mode=FL_NONE])`

Returns `number`. Since v3.19.

Export list of files to a text file, optionally specifying a file list mode (e.g. `FL_ULTIME`), returning the number of files listed.

#### `list_files([directory=*current*] [,string filespec="*.*"] [,number mode=FL_NONE])`

Returns `number`. Since v3.10.

List files in the specified file directory, optionally specifying a file specification (wildcards) or a description search string, and *mode* (bit-flags).

#### `list_file_info([directory=*current*] [,string filespec="*.*"] [,number mode=FI_INFO])`

Returns `number`. Since v3.10.

List extended file information for files in the specified file directory.

#### `post_msg([sub-board=*current*] [,number mode=WM_NONE] [,object reply_header])`

Returns `boolean`. Since v3.13.

Post a message in the specified message sub-board (number or internal code) with optional *mode* (bit-flags)\
If *reply_header* is specified (a header object returned from *MsgBase.get_msg_header()*), that header will be used for the in-reply-to header fields.

#### `forward_msg(object header, string to [,string subject] [,string comment])`

Returns `boolean`. Since v3.18c.

Forward a message.

#### `edit_msg(object header)`

Returns `boolean`. Since v3.18c.

Edit a message.

#### `show_msg(object header [,number mode=P_NONE])`

Returns `boolean`. Since v3.17c.

Show a message's header and body (text) with optional print *mode* (bit-flags)\
*header* must be a header object returned from *MsgBase.get_msg_header()*).

#### `show_msg_header(object header [,string subject] [,string from] [,string to])`

Returns `void`. Since v3.17c.

Show a message's header (only)\
*header* must be a header object returned from *MsgBase.get_msg_header()*).

#### `download_msg_attachments(object header)`

Returns `void`. Since v3.17c.

Prompt the user to download each of the message's file attachments (if there are any)\
*header* must be a header object returned from *MsgBase.get_msg_header()*).

#### `change_msg_attr(object header)`

Returns `number`. Since v3.17c.

Prompt the user to modify the specified message header attributes.

#### `cfg_msg_scan([number type=SCAN_CFG_NEW])`

Returns `void`. Since v3.10.

Configure message scan (*type* is either `SCAN_CFG_NEW` or `SCAN_CFG_TOYOU`).

#### `cfg_msg_ptrs()`

Returns `void`. Since v3.10.

Change message scan pointer values.

#### `reinit_msg_ptrs()`

Returns `void`. Since v3.10.

Re-initialize new message scan pointers to values at logon.

#### `save_msg_scan()`

Returns `void`. Since v3.20.

Save message scan configuration and pointers to userbase.

#### `reload_msg_scan()`

Returns `void`. Since v3.20.

Re-load message scan configuration and pointers from userbase.

#### `scan_subs([number mode=SCAN_NEW] [,bool all=false])`

Returns `void`. Since v3.10.

Scan sub-boards for messages.

#### `scan_dirs([number mode=FL_NONE] [,bool all=false])`

Returns `void`. Since v3.10.

Scan directories for files.

#### `scan_msgs([sub-board=*current*] [,number mode=SCAN_READ] [,string find])`

Returns `boolean`. Since v3.10. Also `scan_posts()`.

Scan messages in the specified message sub-board (number or internal code), optionally search for 'find' string (AKA scan_posts).

#### `list_msgs([sub-board=*current*] [,number mode=SCAN_INDEX] [,number message_number=0] [,string find])`

Returns `number`. Since v3.14.

List messages in the specified message sub-board (number or internal code), optionally search for 'find' string, returns number of messages listed.

#### `menu(base_filename [,number mode=P_NONE] [,object scope])`

Returns `boolean`. Since v3.10.

Display a menu file from the text/menu directory.\
See `P_*` in `sbbsdefs.js` for *mode* flags.\
When *scope* is specified, `@JS:property@` codes will expand the referenced property names.\
To display a randomly-chosen menu file, including wild-card (\* or ?) characters in the `base_filename`.

#### `menu_exists(base_filename)`

Returns `boolean`. Since v3.17.

Return `true` if the referenced menu file exists (i.e. in the text/menu directory).

#### `log_key(key [,comma=false])`

Returns `boolean`. Since v3.10.

Log key to `node.log` file (comma optional).

#### `log_str(text)`

Returns `boolean`. Since v3.10.

Log string to `node.log` file.

#### `logline([level=LOG_INFO] code, text)`

Returns `boolean`. Since v3.21.

Log string with a 1-2 character search code/prefix to `node.log` file, optionally specifying a priority level.

#### `finduser(username_or_number)`

Returns `number`. Since v3.10.

Find user name (partial name support), interactive.

#### `trashcan(base_filename, search_string)`

Returns `boolean`. Since v3.10.

Search file for pseudo-regexp (search string) in trashcan file (`text/`*`base_filename`*`.can`).

#### `exec(cmdline [,number mode=EX_NONE] [,string startup_dir])`

Returns `number`. Since v3.10.

Execute a program, optionally changing current directory to *startup_dir* (see `EX_*` in `sbbsdefs.js` for valid *mode* flags.)

#### `exec_mod(module_key [,string args])`

Returns `number`. Since v3.22.

Execute a loadable module by its `main.ini` `[module]` key (e.g. `"msgavatar"`), passing optional command-line *args*, returns the module's result or `false` if no module was executed (unknown key, none configured, user does not meet its access requirements, or already executing).

#### `exec_xtrn(xtrn_number_or_code)`

Returns `boolean`. Since v3.10.

Execute external program by number or internal code.

#### `user_event(event_type)`

Returns `boolean`. Since v3.10.

Execute user event by event type (see `EVENT_*` in `sbbsdefs.js` for valid values).

#### `telnet_gate(string address [,number mode=TG_NONE] [,number timeout=10] [,array send_strings])`

Returns `boolean`. Since v3.10.

External Telnet gateway to *address*, optionally with a port number (`address:port`) (see `TG_*` in `sbbsdefs.js` for valid *mode* flags).

#### `rlogin_gate(string address [,string client-user-name=*user.alias*] [,string server-user-name=*user.name*] [,string terminal=*console.terminal*] [,number mode=TG_NONE] [,number timeout=10] [,array send_strings])`

Returns `boolean`. Since v3.16.

External RLogin gateway to *address*, optionally with a port number (`address:port`) (see `TG_*` in `sbbsdefs.js` for valid *mode* flags).  The *client-user-name*, *server-user-name* and *terminal* arguments are given together.

#### `check_filename(filename)`

Returns `boolean`. Since v3.19c.

Verify that the specified *filename* string is legal and allowed for upload (based on system configuration), returns `true` if the filename is allowed.\
Note: Will display `text/badfile.msg` for matching filenames, if it exists.

#### `check_syspass([sys_pw])`

Returns `boolean`. Since v3.10.

Verify system password, prompting for the password if not passed as an argument.

#### `check_password(password [,forced_unique=false])`

Returns `boolean`. Since v3.10. Also `good_password()`.

Check if requested user password meets minimum password requirements (length, uniqueness, etc.) (AKA good_password). Also checks the `password.can` filter file.\
When *forced_unique* is `true`, the password must be substantially different from the user's current password.

#### `check_name(name/alias [,unique=true])`

Returns `boolean`. Since v3.22.

Check that the provided name/alias is suitable for a new user account and, optionally, unique. Displays the reason when it is not.

#### `check_realname(name)`

Returns `boolean`. Since v3.22.

Check that the provided real name is suitable for a new user account. Displays the reason when it is not.

#### `page_sysop()`

Returns `boolean`. Since v3.10.

Page the sysop for chat, returns `false` if the sysop could not be paged.

#### `page_guru()`

Returns `boolean`. Since v3.10.

Page the guru for chat.

#### `multinode_chat([number channel=1])`

Returns `void`. Since v3.10.

Enter multi-node chat.

#### `private_message()`

Returns `void`. Since v3.10.

Use the private inter-node message prompt.

#### `private_chat([local=false])`

Returns `void`. Since v3.10.

Enter private inter-node chat, or local sysop chat (if *local*=`true`).

#### `get_node_message([bool clear-line=false])`

Returns `void`. Since v3.10.

Receive and display an inter-node message.

#### `put_node_message([number node_number] [,text])`

Returns `boolean`. Since v3.17.

Send an inter-node message (specify a *node_number* value of `-1` for 'all active nodes').

#### `get_telegram([number user_number=*current*] [,bool clear-line=false])`

Returns `void`. Since v3.10.

Receive and display waiting telegrams for specified (or current) user.

#### `put_telegram([number user_number] [,text])`

Returns `boolean`. Since v3.17.

Send a telegram (short multi-line stored message) to a useri.

#### `list_nodes()`

Returns `void`. Since v3.10.

List all nodes.

#### `whos_online()`

Returns `void`. Since v3.10.

List active nodes only (who's online).

#### `spy(number node)`

Returns `void`. Since v3.10.

Spy on a node.

#### `cmdstr(command_string [,string fpath=""] [,string fspec=""])`

Returns `string`. Since v3.10.

Return expanded command string using Synchronet command-line specifiers.

#### `get_filespec()`

Returns `string`. Since v3.10.

Return a file specification input by the user (optionally with wildcards).

#### `get_newscantime([number time=*current*])`

Returns `number`. Since v3.10.

Confirm or change a new-scan time, returns the new new-scan time value (*time_t* format).

#### `select_shell([User user=*current*])`

Returns `boolean`. Since v3.10.

Prompt user to select a new command shell.

#### `select_editor([User user=*current*])`

Returns `boolean`. Since v3.10.

Prompt user to select a new external message editor.

#### `get_time_left()`

Returns `number`. Since v3.14b.

Check the user's available remaining time online and return the value, in seconds.\
This method will inform (and disconnect) the user when they are out of time.

#### `compare_ars(requirements)`

Returns `boolean`. Since v3.15.

Verify and return `true` if the current user online meets the specified access *requirements* string.\
Always returns `true` when passed `null`, `undefined`, or an empty string.

#### `select_node(bool all_is_an_option=false)`

Returns `number`. Since v3.17.

Choose an active node to interact with.\
Returns the selected node number, 0 (for none) or -1 for 'All'.

#### `select_user()`

Returns `number`. Since v3.17.

Choose a user to interact with.

## bbs.mods

Since v3.12.

Global parent for stock or 3rd party persistently-stored load libraries and their data

## console

Since v3.10.

Controls the remote terminal

### Properties

- `status` (number, v3.10): Status bit-field (see `CON_*` in `sbbsdefs.js` for bit definitions)
- `mouse_mode` (number, v3.18): Mouse mode bit-field (see `MOUSE_MODE_*` in `sbbsdefs.js` for bit definitions, set to `true` for default enabled mode, `false` to disable)
- `line_counter` (number, v3.10): Current 0-based line counter (used for automatic screen pause)
- `current_row` (number, v3.18): Current 0-based row position, set to move cursor
- `current_column` (number, v3.15): Current 0-based column position, set to move cursor
- `last_line_length` (number, v3.17): Column the cursor was on when last CR was sent to terminal or the line wrapped
- `line_delay` (number, v3.20): Duration of delay (in milliseconds) before each line-feed character is sent to the terminal
- `attributes` (number, v3.10): Current display attributes (set with number or string value)
- `top_of_screen` (number, read-only, v3.10): `true` if the terminal cursor is already at the top of the screen
- `screen_rows` (number, v3.10): Number of remote terminal screen rows (in lines)
- `screen_columns` (number, v3.11): Number of remote terminal screen columns (in character cells)
- `tabstop` (number, v3.17): Current tab stop interval (tab size), in columns
- `autoterm` (number, v3.10): Bit-field of automatically detected terminal settings (see `USER_*` in `sbbsdefs.js` for bit definitions)
- `terminal` (string, v3.11): Terminal type description, possibly supplied by client (e.g. 'ANSI')
- `type` (string, read-only, v3.17c): Terminal type (i.e. 'ANSI', 'RIP', 'PETSCII', or 'DUMB')
- `charset` (string, read-only, v3.17c): Terminal character set (i.e. 'UTF-8', 'CP437', 'CBM-ASCII', or 'US-ASCII')
- `unicode_zerowidth` (number, v3.20): Detected width of 'ZERO-WIDTH' UNICODE characters, in columns (either 0 or 1)
- `cterm_version` (number, v3.17): Detected CTerm (SyncTERM) version as an integer > 1000 where major version is cterm_version / 1000 and minor version is cterm_version % 1000 (for a forked CTerm, this is the version of CTerm it was forked from; see `cterm_fork`)
- `cterm_fork` (number, v3.22): Detected CTerm fork revision: the third component of a forked CTerm's version report (e.g. 4 for a reported version of 1.332.4), or 0 if the terminal is not a CTerm fork
- `audio_files` (boolean, read-only, v3.22): Terminal can decode audio files (libsndfile present in the client)
- `key_clicked` (boolean, read-only, v3.22): The last key read was input by a mouse click on a hot-spot (which played the `LightbarChooseSound` text string's sound)
- `colors` (number, read-only, v3.22): Number of colors the terminal was detected, during logon terminal detection, to support: `16` (the default, not detected), `256` (SGR `38;5` and `48;5`) or `16777216` (24-bit color: SGR `38;2` and `48;2` too)
- `palette` (boolean, read-only, v3.22): The terminal's palette of 16 colors can be changed, for `fade_in()` and `fade_out()`
- `screen_colors` (number, read-only, v3.22): The colors on the screen: bit *N* is set when attribute color *N* (0-15, e.g. `YELLOW`) has been displayed, as a foreground or background color, on a row that hasn't since been cleared or scrolled off the screen
- `mouse_detected` (number, read-only, v3.22): Terminal's reply, during logon terminal detection, to a query of its mouse tracking mode support: `1` (supported), `0` (not supported) or `-1` (no reply). With auto-detection, mouse reporting is used only if the user allows it (`USER_MOUSE`) and this isn't `0`
- `sixel` (boolean, read-only, v3.22): Terminal reported Sixel graphics support (attribute 4 in its device attributes or CTerm device attributes reply) during logon terminal detection
- `ppm` (boolean, read-only, v3.22): Terminal can display PPM images using SyncTERM's APC commands (CTerm 1.316 or later with pixel operations)
- `jxl` (boolean, read-only, v3.22): Terminal can display JPEG XL images using SyncTERM's APC commands, as reported during logon terminal detection
- `midi` (boolean, read-only, v3.22): Terminal can play MIDI files using SyncTERM's APC audio commands (a MIDI backend is selected in the terminal). The terminal (CTerm 1.333 or later) is asked the first time this is read, or the `MIDI` ARS keyword is checked, in a session
- `max_getkey_inactivity` (number, v3.20, also `inactivity_hangup`): Number of seconds before disconnection due to user/keyboard inactivity (in getkey/getstr)
- `getkey_inactivity_warning` (number, read-only, v3.20c, also `inactivity_warning`): Number of seconds before warning the user of pending disconnection due to user/keyboard inactivity (or 0 if disabled)
- `last_getkey_activity` (number, v3.20, also `timeout`): User/keyboard inactivity timeout reference value (time_t format)
- `max_socket_inactivity` (number, v3.20): Number of seconds before disconnection due to socket inactivity (in input_thread)
- `timeleft_warning` (number, v3.10): Number of low time-left (5 or fewer minutes remaining) warnings displayed to user
- `aborted` (boolean, v3.10): Input/output has been aborted
- `abortable` (boolean, v3.10): Remote output can be asynchronously aborted with Ctrl-C
- `telnet_mode` (number, v3.10): Current Telnet mode bit-field (see `TELNET_MODE_*` in `sbbsdefs.js` for bit definitions)
- `wordwrap` (string, read-only, v3.10): Word-wrap buffer (used by getstr)
- `question` (string, v3.10): Current yes/no question (set by yesno and noyes)
- `getstr_offset` (number, v3.11): Cursor position offset for use with `getstr(K_USEOFFSET)`
- `ctrlkey_passthru` (number, v3.10): Control key pass-through bit-mask, set bits represent control key combinations *not* handled by `inkey()` method.\
   This may optionally be specified as a string of characters. The format of this string is [+-][@-_].\
  If neither plus nor minus is the first character, the value will be replaced by one constructed from the string.\
  A + indicates that characters following will be added to the set, and a - indicates they should be removed.\
  ex: `console.ctrlkey_passthru="-UP+AB"` will clear CTRL-U and CTRL-P and set CTRL-A and CTRL-B.
- `optimize_gotoxy` (number, v3.21): Set to `true` to avoid sending redundant cursor position changes to the terminal
- `uselect_title` (string, v3.21): Title to display in user selection prompts (via `uselect()`)
- `uselect_count` (number, v3.21): Number of items currently enqueued for a user selection prompt (via `uselect()`) - Can be decreased only
- `input_buffer_level` (number, read-only, v3.12): Number of bytes currently in the input buffer (from the remote client)
- `input_buffer_space` (number, read-only, v3.12): Number of bytes available in the input buffer
- `output_buffer_level` (number, read-only, v3.12): Number of bytes currently in the output buffer (from the local server)
- `output_buffer_space` (number, read-only, v3.12): Number of bytes available in the output buffer
- `output_rate` (number, v3.17c): Emulated serial data output rate, in bits-per-second (0 = unlimited)
- `keyboard_buffer_level` (number, read-only, v3.18): Number of characters currently in the keyboard input buffer (from `ungetkeys`)
- `keyboard_buffer_space` (number, read-only, v3.18): Number of character spaces available in the keyboard input buffer
- `yes_key` (string, read-only, v3.20): Key associated with a positive acknowledgment (e.g. 'Y')
- `no_key` (string, read-only, v3.20): Key associated with a negative acknowledgment (e.g. 'N')
- `quit_key` (string, read-only, v3.20): Key associated with a exiting a menu (e.g. 'Q', or an empty string when `cmd_keys` leaves none)
- `all_key` (string, read-only, v3.20): Key associated with selecting all available options (e.g. 'A')
- `list_key` (string, read-only, v3.20): Key associated with listing all available options (e.g. 'L')
- `next_key` (string, read-only, v3.20): Key associated with selecting next available option (e.g. 'N')
- `prev_key` (string, read-only, v3.20): Key associated with selecting previous available option (e.g. 'P')
- `upload_key` (string, read-only, v3.22): Key associated with uploading (e.g. 'U')
- `download_key` (string, read-only, v3.22): Key associated with downloading (e.g. 'D')
- `configure_key` (string, read-only, v3.22): Key associated with configuring (e.g. 'C')
- `select_key` (string, read-only, v3.22): Key associated with selecting (e.g. 'S')
- `pointers_key` (string, read-only, v3.22): Key associated with (message) pointers (e.g. 'P')
- `cmd_keys` (string, v3.22): Command keys of the current prompt or menu: while set, `quit_key` (and the `QUITCHAR` @-code and `~@Quit@` mnemonic) is the first letter of the Quit text unless that is one of these keys, then 'Q', then an empty string when 'Q' is also one. Set to an empty string when done.
- `bar_attr` (number, read-only, v3.22): Attribute for the selected lightbar, as set by an `@BARATTR@` code in the last-displayed file (0 = not specified)
- `bar_hot_attr` (number, read-only, v3.22): Attribute (foreground) for the command key of each lightbar, as set by an `@BARATTR:attr:key-attr@` code in the last-displayed file (0 = not specified)
- `bar_default` (string, read-only, v3.22): Command of the lightbar to select first, as set by an `@BARDEFAULT:cmd@` code in the last-displayed file (empty = not specified)
- `glint_attr` (number, read-only, v3.22): Color of the glint on a selected lightbar, the `glint` value in `attr.ini` (0 = no glint on lightbars)
- `color_list` (array, read-only, v3.10l): Array of text colors (in IBM CGA attribute format), as configured in the `attr.ini` file
- `uselect_items` (array, read-only, v3.21b): Array of items (each with a `name` and `num` property) enqueued via the `uselect()` method for user selection
- `bars` (array, read-only, v3.22): Array of lightbar regions marked with `@BAR:cmd@` ... `@BAR@` codes in the displayed file(s), each with `cmd`, `x`, `y` (1-based), `width`, `attr` and `text` properties, and a `hint` property when the command has a hint; emptied when the screen is cleared
- `hints` (object, read-only, v3.22): Object of lightbar hints, by command, set by `@HINT:cmd@text` lines in the displayed file(s) or `add_hint()` (raw text: Ctrl-A and @-codes not expanded); emptied when the screen is cleared
- `hint_field` (object, read-only, v3.22): Where lightbar hints are drawn, as set by an `@HINTHERE@` code in the displayed file(s): an object with `x`, `y` (1-based), `width`, `align` and `attr` properties, or *undefined* (none, or the terminal can't move the cursor); cleared when the screen is cleared

### Methods

#### `inkey([k_mode=K_NONE] [,timeout=0])`

Returns `string`. Since v3.11.

Get a single key with optional *timeout* in milliseconds (defaults to 0, for no wait).\
Returns an empty string (or `null` when the `K_NUL` *k_mode* flag is used) if there is no input (e.g. timeout occurs).\
See `K_*` in `sbbsdefs.js` for *k_mode* flags.

#### `getkey([k_mode=K_NONE])`

Returns `string`. Since v3.10.

Get a single key, with wait.\
See `K_*` in `sbbsdefs.js` for *k_mode* flags.

#### `getstr([string default_value] [,number maxlen=128] [,number k_mode=K_NONE] [,array history])`

Returns `string`. Since v3.10.

Get a text string from the user.\
See `K_*` in `sbbsdefs.js` for *k_mode* flags.\
*history[]* allows a command history (array of strings) to be recalled using the up/down arrow keys.

#### `getnum([number maxnum] [,number default] [,bool navkeys=false])`

Returns `number`. Since v3.10.

Get a number between 1 and *maxnum* from the user with a default value of *default*, returns `-1` if the user hit the quit key or Ctrl-C. When *navkeys* is `true`, a navigation key (`KEY_UP`, `KEY_DOWN`, `KEY_HOME`, `KEY_END`, `KEY_PAGEUP` or `KEY_PAGEDN`) hit before any digits is returned as a *string* (*navkeys* argument added in v3.22)

#### `getkeys([string keys] [,number maxnum] [,number k_mode=K_UPPER])`

Returns `number`. Since v3.10.

Get one key from of a list of valid command *keys* (any key, if not specified), or a number between 1 and *maxnum*

#### `gettemplate(string format [,string default_value] [,number k_mode=K_NONE])`

Returns `string`. Since v3.10.

Get an input string based on specified template

#### `ungetstr(characters)`

Returns `boolean`. Since v3.10.

Append characters into the receive input buffer

#### `ungetkeys(characters [,bool insert=false])`

Returns `boolean`. Since v3.20.

Insert or append characters (i.e. keys) into the remote keyboard input buffer

#### `yesno(question [,number p_mode=P_NONE])`

Returns `boolean`. Since v3.10.

YES/no question - returns `true` if 'yes' is selected

#### `noyes(question [,number p_mode=P_NONE])`

Returns `boolean`. Since v3.10.

NO/yes question - returns `true` if 'no' is selected

#### `mnemonics(text [,number p_mode=P_NONE])`

Returns `void`. Since v3.10.

Print a mnemonics string, command keys highlighted with tilde (~) characters

#### `clear([string|number attribute] [,bool autopause=true])`

Returns `void`. Since v3.10.

Clear screen and home cursor, optionally setting current attribute first

#### `home()`

Returns `void`. Since v3.11.

Send cursor to home position (x,y:1,1)

#### `clearline([attribute])`

Returns `void`. Since v3.10.

Clear current line, optionally setting current attribute first

#### `cleartoeol([attribute])`

Returns `void`. Since v3.11.

Clear to end-of-line, optionally setting current attribute first

#### `cleartoeos([attribute])`

Returns `void`. Since v3.20c.

Clear to end-of-screen, optionally setting current attribute first

#### `newline([count=1])`

Returns `void`. Since v3.10. Also `crlf()`.

Output *count* number of new-line sequences (e.g. carriage-return/line-feed pairs), AKA `crlf() does perform pause`

#### `cond_newline()`

Returns `void`. Since v3.20.

Output a new-line sequence only if the current cursor position is beyond left-most column of the terminal screen

#### `cond_blankline()`

Returns `void`. Since v3.20.

Output a new-line sequence followed by a second new-line sequence only if necessary to create a visible blank link

#### `cond_contline()`

Returns `void`. Since v3.20.

Output a text continuation line (i.e. the *LongLineContinuationPrefix* text string) only if the current cursor position is beyond left-most column of a narrow (< 80 column) terminal screen

#### `pause([bool set_abort=true])`

Returns `boolean`. Since v3.10.

Display pause prompt and wait for key hit, returns `false` if user responded with Quit/Abort key.\
Passing `false` for the *set_abort* argument will prevent the ''console.aborted'' flag from being set by this method.

#### `beep([count=1])`

Returns `void`. Since v3.11.

Beep for *count* number of times (default count is 1)

#### `fade_out([milliseconds=500])`

Returns `boolean`. Since v3.22.

Fade the terminal's 16 colors to black, by changing its palette (see `palette`). Draw the next screen and then call `fade_in()`; the colors are also restored before waiting for a key.\
Returns `false` if the terminal's palette cannot be changed, or the user has turned Animation off.

#### `fade_in([milliseconds=500])`

Returns `boolean`. Since v3.22.

Fade the terminal's 16 colors in from black (after `fade_out()`), to the colors the user's terminal had at logon (at once if the user has turned Animation off).\
Returns `false` if the terminal's palette cannot be changed.

#### `pulse([color] [,milliseconds=1500])`

Returns `boolean`. Since v3.22.

Pulse one of the terminal's 16 colors (see `palette`) while waiting for a key, from full brightness to about a third and back, once every *milliseconds*. *color* is a foreground color as an attribute string, as in `ctrl/attr.ini` (e.g. `"HM"` for bright magenta), or a number (0-15). Every character on screen in that color pulses. A clear screen stops the pulse, as does `pulse(false)`.\
Without a *color* (or with `true`), pulses the text that follows in the current color, as `@PULSE@` does, without pulsing anything else on the screen, and returns the color (attribute number), or `false` if it can't. On a 256-color terminal, the text is drawn in a spare palette entry that looks like the current color; otherwise the text switches to the first color in `ctrl/attr.ini`'s `pulse` list that isn't on the screen (bright colors first). With `"unused"`, uses a color from that list (as `@PULSE:UNUSED@` does); with `"next"`, does the same but starts after the color it picked last time, as `@PULSE:NEXT@` does, so successive calls rotate through them. Nothing pulses if the user has turned Animation off.\
Returns `false` if the terminal's palette cannot be changed.

#### `marquee(text [,width] [,milliseconds=150] [,hold=1000] [,bounce=false | style])`

Returns `boolean`. Since v3.22.

Display *text* (which may contain Ctrl-A attribute codes) in a field *width* columns wide at the cursor (default: to the end of the line), scrolling it right to left, one column every *milliseconds*, while waiting for a key, as the `@MARQ@` @-code does. Each time the start of the text is at the left of the field, it stays there for *hold* milliseconds. With *bounce* `true` (or *style* `"bounce"`), the text slides back and forth between its start and its end instead, staying at each for *hold* milliseconds, as the `@BOUNCE@` @-code does. With *style* `"ticker"`, the text scrolls out of the field before it comes back in at the right, as the `@TICKER@` @-code does. *bounce* or *style* can be given in any position after *text* (e.g. `marquee(text, true)` or `marquee(text, 40, "ticker")`). Text shorter than the field scrolls through it the same way, followed by blanks to the field's width, or when bouncing, slides back and forth between the field's edges, staying at each for *hold* milliseconds. Text exactly as wide as the field never moves. A clear screen ends the scrolling, as does scrolling the field off the screen, printing over it, or `marquee(false)`.\
Returns `true` if the text moves: it is not exactly as wide as the field, and the terminal can move its cursor (ANSI or PETSCII) at 9600 bps or faster, and the user hasn't turned Animation off.

#### `glint_start()`

Returns `boolean`. Since v3.22.

Start recording the characters printed at the cursor, to glint them with `glint_end()`, as the `@GLINT@` @-code does.\
Returns `false` if a recording is already under way.

#### `glint_end([milliseconds=60] [,hold=3000] [,attr])`

Returns `boolean`. Since v3.22.

End the recording `glint_start()` began: while waiting for a key, a highlight in color *attr* (a number, or attribute letters as in `attr.ini`, e.g. `"YH"`; default: `glint_attr`, or bright white) then moves across the characters printed, one every *milliseconds*, every *hold* milliseconds. The glint ends as a marquee does.\
Returns `true` if the characters glint: they were printed on one row, a column each, and the terminal can move its cursor (ANSI or PETSCII) at 9600 bps or faster, and the user hasn't turned Animation off.

#### `play_sound(filename [,volume=100])`

Returns `boolean`. Since v3.22.

Play a sound effect file (a bare filename in the `text/sound` directory, or a path) on the user's terminal, uploading it to the terminal's audio file cache first, if necessary. *volume* is a percentage or a string with a `dB` suffix (e.g. `"-6dB"`).\
Returns `false` if the terminal cannot play audio files, the user has disabled sound, or the file is unusable.

#### `play_music(filename [,volume=100])`

Returns `boolean`. Since v3.22.

Play a music file (a bare filename in the `text/sound` directory, or a path) as looping background music on the user's terminal, replacing any other music playing (music already playing the same file is not restarted; only its volume is set). Arguments and return value as for `play_sound()`

#### `cache_sound(filename)`

Returns `boolean`. Since v3.22.

Upload a sound or music file (a bare filename in the `text/sound` directory, or a path) to the user's terminal audio file cache without playing it, so a later `play_sound()` or `play_music()` of a large file starts without delay

#### `music_volume(volume)`

Returns `void`. Since v3.22.

Change the volume of the background music currently playing (a percentage or a string with a `dB` suffix)

#### `stop_music([fade_ms=0])`

Returns `void`. Since v3.22.

Stop the background music, optionally fading it out over *fade_ms* milliseconds

#### `stop_sound()`

Returns `void`. Since v3.22.

Stop all sound effects and background music

#### `print([value...] or [string text] [,number p_mode=P_NONE])`

Returns `void`. Since v3.10.

Display one or more values as strings (supports Ctrl-A codes, Telnet-escaping, auto-screen pausing, etc.).\
Supports a limited set of `P_*` flags, e.g. `P_PETSCII` and `P_UTF8`.

#### `write(value [,value])`

Returns `void`. Since v3.10.

Display one or more values as raw strings (may include NULs)

#### `writeln(value [,value])`

Returns `void`. Since v3.15.

Display one or more values as raw strings followed by a single carriage-return/line-feed pair (new-line)

#### `putmsg(text [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope])`

Returns `void`. Since v3.10.

Display message text (Ctrl-A codes, @-codes, pipe codes, etc.).\
 See `P_*` in `sbbsdefs.js` for *p_mode* flags.\
When `P_WORDWRAP` p_mode flag is specified, *orig_columns* specifies the original text column width, if known.\
When *scope* is specified, `@JS:property@` codes will expand the referenced property names.

#### `putmsg_boxed(text [,string style="SINGLE"] [,number padding=1] [,number p_mode=P_NONE] [,string alignment="CENTER"] [,string text_alignment="LEFT"])`

Returns `boolean`. Since v3.22.

Display message text (as `putmsg()` does) in a box, as the `@BOX@` code draws it: *style* is a `@BOX:style@` name (e.g. `"DOUBLE"`, `"ORNATE"` or `"RANDOM"`) and *padding* the columns between each side and the text.\
*alignment* (`"LEFT"`, `"CENTER"` or `"RIGHT"`) places the box, and *text_alignment* (`"LEFT"`, `"CENTER"`, `"RIGHT"` or `"JUSTIFY"`) aligns the text in it.\
The border is drawn in the current attribute, the inside in the one set by any Ctrl-A attribute codes at the start of *text*.\
Returns `false` if there was no room for the box (the text is then displayed without one).

#### `center(text [,width])`

Returns `void`. Since v3.10.

Display a string centered on the screen, with an optionally-specified screen width (in columns)

#### `wide(text)`

Returns `void`. Since v3.17c.

Display a string double-wide on the screen (sending "fullwidth" Unicode characters when possible)

#### `progress(text, count, total [,interval=500])`

Returns `void`. Since v3.19c.

Display a progress indication bar, updated every *interval* milliseconds

#### `strlen(text [,p_mode=P_NONE])`

Returns `number`. Since v3.10.

Returns the printed-length (number of columns) of the specified *text*, accounting for Ctrl-A codes and UNICODE zero/half/full-width characters

#### `printfile(filename [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope])`

Returns `boolean`. Since v3.10.

Print a message text file with optional print mode.\
When `P_WORDWRAP` p_mode flag is specified, *orig_columns* specifies the original text column width, if known.\
When *scope* is specified, `@JS:property@` codes will expand the referenced property names.

#### `printtail(filename, number lines [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope])`

Returns `boolean`. Since v3.10.

Print the last *n* lines of file with optional print mode, original column width, and scope.

#### `editfile(filename [,number maxlines=10000] [,number mode=WM_NONE] [,string to] [,string from] [,string subject] [,string msg_area] [,bool clean_quotes=true])`

Returns `boolean`. Since v3.10.

Edit/create a text file using the user's preferred message editor with optional override values for the drop file created to communicate metadata to an external editor.\
See `sbbsdefs.js` for possible `WM_*` mode flags.

#### `uselect([number index] [,string title] [,string item] [,string ars])`

Returns `number`. Since v3.12.

User selection menu: first call for each item, then finally with no arguments (or just the default item index number) to display a numbered-item selection menu/prompt.\
Returns the index of the selected item or a negative number (e.g. when aborted).  See also the `uselect_count`, `uselect_title`, and `uselect_items` properties (new in v3.21).

#### `saveline()`

Returns `boolean`. Since v3.10.

Push the current console line of text and attributes to a (local) LIFO list of *saved lines*

#### `restoreline()`

Returns `boolean`. Since v3.10.

Pop the most recently *saved line* of text and attributes and display it on the remote console

#### `attrstr(attribute [,current_attribute])`

Returns `string`. Since v3.22. Also `ansi()`.

Returns the control sequence (e.g. ANSI or PETSCII) required to generate the specified terminal *attribute* (e.g. `YELLOW|HIGH|BG_BLUE`) on the user's terminal (an empty string if the terminal does not support attributes), if *current_attribute* is specified, an optimized sequence may be returned

#### `pushxy()`

Returns `boolean`. Since v3.11. Also `ansi_save()`, `ansi_pushxy()`.

Save the current cursor position (x and y coordinates) in the remote terminal

#### `popxy()`

Returns `boolean`. Since v3.11. Also `ansi_restore()`, `ansi_popxy()`.

Restore a saved cursor position to the remote terminal (requires terminal support, e.g. ANSI)

#### `gotoxy([number x] [,number y] or [object position])`

Returns `boolean`. Since v3.11. Also `ansi_gotoxy()`.

Move cursor to a specific screen coordinate (ANSI or PETSCII, 1-based values), arguments can be separate x and y coordinates or an object with x and y properties (like that returned from `console.getxy()`)

#### `up([rows=1])`

Returns `void`. Since v3.11. Also `ansi_up()`.

Move cursor up one or more rows

#### `down([rows=1])`

Returns `void`. Since v3.11. Also `ansi_down()`.

Move cursor down one or more rows

#### `right([columns=1])`

Returns `void`. Since v3.11. Also `ansi_right()`.

Move cursor right one or more columns

#### `left([columns=1])`

Returns `void`. Since v3.11. Also `ansi_left()`.

Move cursor left one or more columns

#### `ansi_getdims()`

Returns `boolean`. Since v3.20. Also `ansi_getlines()`.

Query the dimensions (rows and columns) of the remote ANSI terminal

#### `getdimensions()`

Returns `void`. Since v3.20. Also `getlines()`.

Get the dimensions of user's terminal, querying the remote terminal if possible/appropriate

#### `getxy()`

Returns `object`. Since v3.11. Also `ansi_getxy()`.

Query the current cursor position on the remote (ANSI) terminal and returns the coordinates as an object (with `x` and `y` properties) or `false` on failure

#### `lock_input([lock=true])`

Returns `void`. Since v3.10.

Lock the user input thread (allowing direct client socket access)

#### `telnet_cmd(command [,option=0] [,timeout=0])`

Returns `boolean`. Since v3.17.

Send Telnet command (with optional command option) to remote client, if the optional timeout is specified (in milliseconds), then an acknowledgment will be expected and the return value will indicate whether or not one was received

#### `handle_ctrlkey(key [,k_mode=K_NONE])`

Returns `boolean`. Since v3.11.

Call internal control key handler for specified control key, returns `true` if handled

#### `term_supports([terminal_flags])`

Returns `boolean`. Since v3.14.

Either returns *bool*, indicating whether or not the current user/client supports all the specified *terminal_flags*, or returns the current user/client's *terminal_flags* (numeric bit-field) if no *terminal_flags* were specified

#### `simulate_type(string text [,bool with_typos=true] [,number speed_factor=1.0])`

Returns `void`. Since v3.22.

Output *text* with per-character typing delays and optional fat-finger and transposition typo simulation. *speed_factor* multiplies the typing speed (1.0 = legacy guru speed, 2.0 = 2x faster, 0 = instant). Used by chat_llm.js for token-by-token streaming output of LLM responses.

#### `term_updated()`

Returns `boolean`. Since v3.18c.

Update the node's `terminal.ini` file to match the current terminal settings

#### `backspace([count=1])`

Returns `void`. Since v3.15.

Send a destructive backspace sequence

#### `creturn()`

Returns `void`. Since v3.17.

Send carriage-return (or equivalent) character(s) - moving the cursor to the left-most screen column

#### `linefeed([count=1])`

Returns `void`. Since v3.20.

Send line-feed (or equivalent) character(s) - moving the cursor down one or more screen rows, does not cause a pause

#### `clearkeybuffer()`

Returns `void`. Since v3.15.

Clear keyboard input buffer

#### `getbyte([timeout=0])`

Returns `number`. Since v3.17.

Returns an unprocessed input byte from the remote terminal with optional *timeout* in milliseconds (defaults to 0, for no wait), returns *null* on failure (timeout)

#### `putbyte(value)`

Returns `boolean`. Since v3.17.

Sends an unprocessed byte value to the remote terminal

#### `add_hotspot(cmd [,bool hungry=true] [,min_x] [,max_x] [,y])`

Returns `void`. Since v3.18.

Adds a mouse hot-spot (a click-able screen area that generates keyboard input)

#### `add_hint(cmd, text)`

Returns `boolean`. Since v3.22.

Sets the hint of the lightbar with the command *cmd*, as an `@HINT:cmd@text` line in a displayed file does: *text* may contain Ctrl-A and @-codes, expanded when it is drawn. Returns *false* (and sets nothing) when the terminal can't move the cursor

#### `get_hover([bool peek=false])`

Returns `string`. Since v3.22.

Returns (and, unless *peek* is `true`, clears) the command of the mouse hot-spot (or command word of a mnemonics prompt) the pointer last moved onto, reported as the input key `KEY_HOVER` (Ctrl-_) while any-event mouse tracking (`MOUSE_MODE_ANY` in `mouse_mode`) is enabled; an empty string when there is none (e.g. Ctrl-_ was typed)

#### `show_hint(cmd [,object field])`

Returns `boolean`. Since v3.22.

Draws the hint of the lightbar with the command *cmd* in the hint *field* (an object with `x`, `y` (1-based), `width` and optional `align` (`"left"`, `"right"` or `"center"`) and `attr` properties; default: `hint_field`), padded to its width, leaving the cursor and attributes as they were. A command with no hint blanks the field. Returns *false* (and draws nothing) with no field or when the terminal can't move the cursor

#### `clear_hotspots()`

Returns `void`. Since v3.18.

Clear all current mouse hot-spots

#### `scroll_hotspots([rows=1])`

Returns `void`. Since v3.18.

Scroll all current mouse hot-spots by the specific number of rows

#### `on(type, callback)`

Returns `number`. Since v3.19.

Calls callback whenever the condition type specifies is possible.  Currently, only 'read' is supported for type.  Returns an id suitable for use with clearOn

#### `once(type, callback)`

Returns `number`. Since v3.19.

Calls callback the first time the condition type specifies is possible.  Currently, only 'read' is supported for type.  Returns an id suitable for use with clearOnce

#### `clearOn(type, id)`

Returns `void`. Since v3.19.

Removes a callback installed by on

#### `clearOnce(type, id)`

Returns `void`. Since v3.19.

Removes a callback installed by once

#### `flush()`

Returns `void`. Since v3.19c.

Flushes the output buffer

## msg_area

Since v3.10.

Message Areas

### Properties

- `settings` (number, v3.10g): Message area settings (bit-flags) - see `MM_*` in `sbbsdefs.js` for details
- `fido_netmail_settings` (number, v3.17): FidoNet NetMail settings (bit-flags) - see `NMAIL_*` in `sbbsdefs.js` for details
- `inet_netmail_settings` (number, v3.17): Internet NetMail settings (bit-flags) - see `NMAIL_*` in `sbbsdefs.js` for details
- `fido_netmail_cost` (number, v3.22): Credits charged per recipient to send a FidoNet NetMail message
- `inet_netmail_cost` (number, v3.22): Credits charged per recipient to send an Internet NetMail message

## msg_area.grp

Since v3.12.

Associative array of all groups (use name as index)

## msg_area.sub

Since v3.11.

Associative array of all sub-boards (use internal code as index)

## msg_area.grp_list

Since v3.10.

Message Groups (current user has access to)

### Properties

- `index` (number, v3.12): Index into grp_list array (or -1 if not in array)
- `number` (number, v3.10g): Unique (zero-based) number for this message group
- `name` (string, v3.10f): Group name
- `description` (string, v3.10f): Group description
- `ars` (string, v3.11): Group access requirements
- `can_access` (boolean, v3.18): User has sufficient access to list this group's sub-boards
- `code_prefix` (string, v3.18c): Internal code prefix (for sub-boards)

## msg_area.grp_list.sub_list

Since v3.10.

Message Sub-boards (current user has access to)(all properties are READ ONLY except for *scan_ptr*, *scan_cfg*, and *last_read*)

### Properties

- `index` (number, read-only, v3.12): Index into sub_list array (or -1 if not in array)
- `grp_index` (number, read-only, v3.12): Group's index into grp_list array
- `number` (number, read-only, v3.10g): Unique (zero-based) number for this sub-board
- `grp_number` (number, read-only, v3.10m): Group number
- `grp_name` (string, read-only, v3.12): Group name
- `code` (string, read-only, v3.10f): Sub-board internal code
- `name` (string, read-only, v3.10f): Sub-board name
- `description` (string, read-only, v3.10f): Sub-board description
- `qwk_name` (string, read-only, v3.10g): QWK conference name
- `area_tag` (string, read-only, v3.19): Area tag for FidoNet-style echoes, a.k.a. EchoTag
- `newsgroup` (string, read-only, v3.10f): Newsgroup name (as configured or dynamically generated)
- `ars` (string, read-only, v3.11): Sub-board access requirements
- `read_ars` (string, read-only, v3.11): Sub-board reading requirements
- `post_ars` (string, read-only, v3.11): Sub-board posting requirements
- `operator_ars` (string, read-only, v3.11): Sub-board operator requirements
- `moderated_ars` (string, read-only, v3.11): Sub-board moderated-user requirements (if non-blank)
- `data_dir` (string, read-only, v3.10g): Sub-board data storage location
- `fidonet_addr` (string, read-only, v3.20): FidoNet node address
- `fidonet_origin` (string, read-only, v3.10g): FidoNet origin line
- `qwknet_tagline` (string, read-only, v3.10g): QWK Network tagline
- `settings` (number, read-only, v3.10g): Toggle options (bit-flags) - see `SUB_*` in `sbbsdefs.js` for details
- `ptridx` (number, read-only, v3.10g): Index into message scan configuration/pointer file
- `qwk_conf` (number, read-only, v3.10g): QWK conference number
- `max_crcs` (number, read-only, v3.10g): Configured maximum number of message CRCs to store (for dupe checking)
- `max_msgs` (number, read-only, v3.10g): Configured maximum number of messages before purging
- `max_age` (number, read-only, v3.10g): Configured maximum age (in days) of messages before expiration
- `print_mode` (number, read-only, v3.17c): Additional print mode flags to use when printing messages - see `P_*` in `sbbsdefs.js` for details
- `print_mode_neg` (number, read-only, v3.17c): Print mode flags to *negate* when printing messages - see `P_*` in `sbbsdefs.js` for details
- `can_access` (boolean, read-only, v3.18): User has sufficient access to see this sub-board
- `can_read` (boolean, read-only, v3.10f): User has sufficient access to read messages in this sub-board
- `can_post` (boolean, read-only, v3.10f): User has sufficient access to post messages in this sub-board
- `is_operator` (boolean, read-only, v3.10g): User has operator access to this sub-board
- `is_moderated` (boolean, read-only, v3.10g): User's posts are moderated
- `scan_ptr` (number, v3.10g): User's current new message scan pointer (highest-read message number)
- `scan_cfg` (number, v3.10g): User's message scan configuration (bit-flags) - see `SCAN_CFG_*` in `sbbsdefs.js` for details
- `last_read` (number, v3.10g): User's last-read message number
- `posts` (number, read-only, v3.18c): Number of messages currently posted to this sub-board

## file_area

Since v3.10.

File Transfer Areas

### Properties

- `min_diskspace` (number, v3.10k): Minimum amount of available disk space (in bytes) required for user uploads to be allowed
- `max_filename_length` (number, v3.20): Maximum allowed length of filenames (in characters) uploaded by users
- `settings` (number, v3.10g): File area settings (bit-flags) - see `FM_*` in `sbbsdefs.js` for details
- `web_vpath_prefix` (string, v3.19c): Web file virtual path prefix

## file_area.protocol_list

Since v3.22.

File Transfer Protocols (all configured)

### Properties

- `key` (string, v3.22): Key (letter) used to select this protocol
- `name` (string, v3.22): Name
- `ars` (string, v3.22): Access requirements
- `upload_cmd` (string, v3.22): Upload command line
- `download_cmd` (string, v3.22): Download command line
- `batch_upload_cmd` (string, v3.22): Batch upload command line
- `batch_download_cmd` (string, v3.22): Batch download command line
- `settings` (number, v3.22): Settings (bit-flags) - see `PROT_*` in `sbbsdefs.js` for details

## file_area.compressor_list

Since v3.22.

Compressible File Types (all configured)

### Properties

- `extension` (string, v3.22): File extension (type) created
- `cmd` (string, v3.22): Command line
- `ars` (string, v3.22): Access requirements
- `settings` (number, v3.22): Execution options (bit-flags) - see `EX_*` in `sbbsdefs.js` for details

## file_area.lib

Since v3.12.

Associative array of all libraries (use name as index)

## file_area.dir

Since v3.11.

Associative array of all directories (use internal code as index)

## file_area.lib_list

Since v3.10.

File Transfer Libraries (current user has access to)

### Properties

- `index` (number, v3.12): Index into lib_list array (or -1 if not in array)
- `number` (number, v3.10g): Unique (zero-based) number for this library
- `name` (string, v3.10): Name
- `description` (string, v3.10): Description
- `ars` (string, v3.11): Access requirements
- `vdir` (string, v3.19c): Virtual directory name (for FTP or Web access)
- `can_access` (boolean, v3.18): User has sufficient access to this library's directories
- `code_prefix` (string, v3.18c): Internal code prefix (for directories)

## file_area.lib_list.dir_list

Since v3.10.

File Transfer Directories  (current user has access to)

### Properties

- `index` (number, v3.12): Index into dir_list array (or -1 if not in array)
- `number` (number, v3.10g): Unique (zero-based) number for this directory
- `lib_index` (number, v3.12): Library index
- `lib_number` (number, v3.10m): Library number
- `lib_name` (string, v3.12): Library name
- `code` (string, v3.10): Directory internal code
- `name` (string, v3.10): Directory name
- `description` (string, v3.10): Directory description
- `area_tag` (string, v3.19): Directory area tag for file echoes
- `path` (string, v3.10g): Directory file storage location
- `ars` (string, v3.11): Directory access requirements
- `upload_ars` (string, v3.11): Directory upload requirements
- `download_ars` (string, v3.11): Directory download requirements
- `exempt_ars` (string, v3.11): Directory exemption requirements
- `operator_ars` (string, v3.11): Directory operator requirements
- `extensions` (string, v3.10g): Allowed file extensions (comma delimited)
- `upload_sem` (string, v3.10g): Upload semaphore file
- `data_dir` (string, v3.10g): Directory data storage location
- `settings` (number, v3.10g): Toggle options (bit-flags)
- `seqdev` (number, v3.10g): Sequential (slow storage) device number
- `sort` (number, v3.10g): Sort order (see `FileBase.SORT` for valid values)
- `max_files` (number, v3.10g): Configured maximum number of files
- `max_age` (number, v3.10g): Configured maximum age (in days) of files before expiration
- `upload_credit_pct` (number, v3.10g): Percent of file size awarded uploader in credits upon file upload
- `download_credit_pct` (number, v3.10g): Percent of file size awarded uploader in credits upon subsequent downloads
- `vdir` (string, v3.19c): Virtual directory name (for FTP or Web access)
- `vpath` (string, v3.19c): Virtual path (for FTP or Web access), with trailing slash
- `files` (number, v3.18c): Number of files currently in this directory
- `update_time` (number, v3.19): Time-stamp of file base index of this directory
- `can_access` (boolean, v3.18): User has sufficient access to view this directory (e.g. list files)
- `can_upload` (boolean, v3.10g): User has sufficient access to upload files to this directory
- `can_download` (boolean, v3.10g): User has sufficient access to download files from this directory
- `is_exempt` (boolean, v3.10g): User is exempt from download credit costs (or the directory is configured for free downloads)
- `is_operator` (boolean, v3.10g): User has operator access to this directory
- `vshortcut` (string, v3.20c): Virtual shortcut (for FTP or Web access), optional
- `is_offline` (boolean, v3.14): Directory is for off-line storage
- `is_upload` (boolean, v3.14): Directory is for uploads only
- `is_sysop` (boolean, v3.14): Directory is for uploads to sysop only

## xtrn_area

Since v3.10.

External Program Areas

## xtrn_area.sec

Since v3.12.

Associative array of all external program sections (use internal code as index)

## xtrn_area.prog

Since v3.11.

Associative array of all external programs (use internal code as index)

## xtrn_area.sec_list

Since v3.10.

Online Program (door) Sections (current user has access to)

### Properties

- `index` (number, v3.12): Index into sec_list array (or -1 if not in index)
- `number` (number, v3.10j): Unique number for this external program section
- `code` (string, v3.10j): External program section internal code
- `name` (string, v3.10j): External program section name
- `ars` (string, v3.11): External program section access requirements
- `can_access` (boolean, v3.15): User has sufficient access to enter this section

## xtrn_area.sec_list.prog_list

Since v3.10.

Online External Programs (doors) (current user has access to)

### Properties

- `index` (number, v3.12): Index into prog_list array (or -1 if not in index)
- `number` (number, v3.10j): Program number
- `sec_index` (number, v3.12): Program section index
- `sec_number` (number, v3.10m): Program section number
- `sec_code` (string, v3.12): Program section internal code
- `code` (string, v3.10j): Internal code
- `name` (string, v3.10j): Name
- `cmd` (string, v3.10j): Command-line
- `clean_cmd` (string, v3.10j): Clean-up command-line
- `startup_dir` (string, v3.10j): Startup directory
- `ars` (string, v3.11): Access requirements
- `execution_ars` (string, v3.11): Execution requirements
- `settings` (number, v3.10j): Toggle options (bit-flags)
- `type` (number, v3.10j): Drop file type
- `event` (number, v3.10j): Event type (0=none)
- `textra` (number, v3.10j): Extra time given to users running this program
- `max_time` (number, v3.10j): Maximum time allowed in program
- `cost` (number, v3.10j): Execution cost (credits to run this program)
- `can_access` (boolean, v3.15): User has sufficient access to see this program
- `can_run` (boolean, v3.10j): User has sufficient access to run this program

## xtrn_area.event

Since v3.11.

Associative array of all timed events (use internal code as index)

### Properties

- `cmd` (string, read-only, v3.11): Command-line
- `startup_dir` (string, read-only, v3.11): Startup directory
- `node_num` (number, read-only, v3.11): Node number
- `time` (number, read-only, v3.11): Time to execute (minutes since midnight)
- `freq` (number, read-only, v3.11): Frequency to execute
- `days` (number, read-only, v3.11): Days of week to execute (bit-flags)
- `mdays` (number, read-only, v3.11): Days of month to execute (bit-flags)
- `months` (number, read-only, v3.11): Months of year to execute (bit-flags)
- `last_run` (number, read-only, v3.11): Date/time of last run (in time_t format)
- `next_run` (number, read-only, v3.18c): Date/time of next run (in time_t format)
- `error_level` (number, read-only, v3.18c): Error log level
- `settings` (number, read-only, v3.11): Toggle options (bit-flags)

## xtrn_area.editor

Since v3.11.

Associative array of all external editors (use internal code as index)

### Properties

- `name` (string, v3.11): Name
- `cmd` (string, v3.11): Command-line
- `ars` (string, v3.11): Access requirements
- `settings` (number, v3.11): Toggle options (bit-flags)
- `type` (number, v3.11): Drop file type

## User

Since v3.10.

Class used to represent a user of the system.  See also the [global `user` object](#global), representing current user online.

To create a new user object: `var u = new User;` or: `var u = new User(`*`number`*`);`

### Properties

- `number` (number, v3.10): Record number (1-based)
- `alias` (string, v3.10): Alias/name
- `name` (string, v3.10): Real name
- `handle` (string, v3.10): Chat handle
- `lang` (string, v3.20): Language code (blank, if default, e.g. English)
- `note` (string, v3.10): Sysop note
- `ip_address` (string, v3.10): IP address last logged-in from
- `host_name` (string, v3.10, also `computer`): Host name last logged-in from (AKA `computer`)
- `comment` (string, v3.10): Sysop's comment
- `netmail` (string, v3.10): External e-mail address
- `email` (string, v3.10): Local Internet e-mail address	- READ ONLY
- `address` (string, v3.10): Street address
- `location` (string, v3.10): Location (e.g. city, state)
- `zipcode` (string, v3.10): Zip/postal code
- `phone` (string, v3.10): Phone number
- `birthdate` (string, v3.10): Birth date in 'YYYYMMDD' format or legacy format: 'MM/DD/YY' or 'DD/MM/YY', depending on system configuration
- `birthyear` (number, v3.18c): Birth year
- `birthmonth` (number, v3.18c): Birth month (1-12)
- `birthday` (number, v3.18c): Birth day of month (1-31)
- `age` (number, v3.10): Calculated age in years - READ ONLY
- `connection` (string, v3.10, also `modem`): Connection type (protocol, AKA `modem`)
- `screen_rows` (number, v3.10): Terminal rows (0 = auto-detect)
- `screen_columns` (number, v3.18c): Terminal columns (0 = auto-detect)
- `gender` (string, v3.10): Gender type (e.g. M or F or any single-character)
- `cursub` (string, v3.10): Current/last message sub-board (internal code)
- `curdir` (string, v3.10): Current/last file directory (internal code)
- `curxtrn` (string, v3.10): Current/last external program (internal code) run
- `editor` (string, v3.10): External message editor (internal code) or *blank* if none
- `command_shell` (string, v3.10): Command shell (internal code)
- `settings` (number, v3.10): Settings bit-flags - see `USER_*` in `sbbsdefs.js` for bit definitions
- `qwk_settings` (number, v3.10): QWK packet settings bit-flags - see `QWK_*` in `sbbsdefs.js` for bit definitions
- `chat_settings` (number, v3.10): Chat settings bit-flags - see `CHAT_*` in `sbbsdefs.js` for bit definitions
- `mail_settings` (number, v3.20): Mail settings bit-flags - see `MAIL_*` in `sbbsdefs.js` for bit definitions
- `temp_file_ext` (string, v3.10): Temporary file type (extension)
- `new_file_time` (number, v3.11, also `newscan_date`): New file scan date/time (time_t format)
- `download_protocol` (string, v3.10): File transfer protocol (command key)
- `logontime` (number, v3.10): Logon time (time_t format)
- `cached` (boolean, v3.14): Record is currently cached in memory
- `is_sysop` (boolean, v3.15): User has a System Operator's security level
- `is_guest` (boolean, v3.21): User has the 'Guest' restriction or is not logged-in (user number 0)
- `is_active` (boolean, v3.21): User account is active, not deleted or marked inactive
- `batch_upload_list` (string, v3.20): Batch upload list file path/name
- `batch_download_list` (string, v3.20): Batch download list file path/name

### Methods

#### `compare_ars(requirements)`

Returns `boolean`. Since v3.10.

Verify and return `true` if user meets the specified access requirements string.\
Always returns `true` when passed `nullptr`, `undefined`, or an empty string.\
Note: For the current user of the terminal server, use `bbs.compare_ars()` instead.

#### `adjust_credits(count)`

Returns `boolean`. Since v3.14.

Adjust user's credits by *count* (negative to subtract).

#### `adjust_minutes(count)`

Returns `boolean`. Since v3.14.

Adjust user's extra minutes *count* (negative to subtract).

#### `posted_message([count])`

Returns `boolean`. Since v3.14.

Adjust user's posted-messages statistics by *count* (default: 1) (negative to subtract).

#### `sent_email([count] [,bool feedback])`

Returns `boolean`. Since v3.14.

Adjust user's email/feedback-sent statistics by *count* (default: 1) (negative to subtract).

#### `uploaded_file([bytes] [,files])`

Returns `boolean`. Since v3.14.

Adjust user's files/bytes-uploaded statistics.

#### `downloaded_file([dir-code] [,string path_or_name] [,number bytes] [,file-count])`

Returns `boolean`. Since v3.18.

Handle the full or partial successful download of a file.\
Adjust user's files/bytes-downloaded statistics and credits, file's stats, system's stats, and uploader's stats and credits.

#### `get_time_left(start_time)`

Returns `number`. Since v3.14b.

Return the user's available remaining time online, in seconds, based on the passed *start_time* value (in time_t format).\
Note: this method does not account for pending forced timed events.\
Note: for the pre-defined user object on the BBS, you almost certainly want bbs.get_time_left() instead.

#### `can_send_mail(number net_type [,number to_usernum=0] [,number count=1])`

Returns `boolean`. Since v3.22.

Return `true` if the user is currently allowed to send mail of the specified type (`NET_NONE` for local e-mail, `NET_FIDO` or `NET_INTERNET` for netmail), applying the same rules the terminal server does: the user's restriction flags, whether FidoNet or Internet mail is allowed at all, and the e-mail-per-day limit (unless the user is exempt from it).\
Sysops are exempt from the per-day limit and from the netmail-allowed settings, but FidoNet netmail needs a configured FidoNet address, for sysops too.\
*to_usernum* is the recipient's user number for local e-mail: the `E` restriction applies when that user is not a sysop (by security level) and the `S` restriction when it is, except for a first message to the new user validation user.\
*count* is the number of recipients (default: 1, minimum: 1); the per-day limit is checked against the user's e-mails sent today plus *count*.

#### `mailbox_full([bool system_sender=false])`

Returns `number`. Since v3.22.

Return non-zero if new mail for the user is to be refused, as the mail server and the terminal server decide it: `1` when the user's Inbox holds more than `system.max_msgs_waiting` messages (`User.stats.mail_waiting`, spam included); else `2` when the user's mail (the Inbox, spam included, plus the folders, Sent copies and Trash kept by the mailbox library) has reached `system.mailbox_quota` bytes; `0` otherwise, and always for a user with the `W` exemption (other non-zero values are reserved for other reasons).\
Mail from the system itself (*system_sender* = `true`) is never refused.\
`MsgBase.save_msg()` does not make this check: a script that delivers a user's mail calls this first.

#### `mailbox_bytes()`

Returns `number`. Since v3.22.

Return the size, in bytes, of the user's mail as counted against `system.mailbox_quota`: the Inbox (spam included) plus the folders, Sent copies and Trash kept by the mailbox library (files attached to Inbox mail are not counted).\
This reads a message header for every message in the user's Inbox, so it is much slower than `User.stats.mail_waiting`: avoid calling it for many users in a loop.

#### `can_send_from_domain(string domain)`

Returns `boolean`. Since v3.22.

Return `true` if the user may send e-mail from an address in *domain*. The user must be an active, non-guest account allowed to send Internet e-mail. The system's own Internet address (`system.inet_addr`) is then always allowed; any other domain must be one of the additional Internet domains (see `system.inet_domain_list`) whose entry is a plain host name with *send_from* enabled and whose *send_ars* the user meets (blank = any such user).

#### `can_access_sub(string|number sub_code_or_num [,string access])`

Returns `boolean`. Since v3.21.

Return `true` if the user has the specified access to the specified message sub-board. If no *access* string (second argument) is specified, *any access* is checked. Valid *access* values are `'read'`, `'post'` and `'operator'`.

#### `can_access_dir(string|number dir_code_or_num [,string access])`

Returns `boolean`. Since v3.21.

Return `true` if the user has the specified access to the specified file directory. If no *access* string (second argument) is specified, *any access* is checked. Valid *access* values are `'download'`, `'upload'` and `'operator'`.

#### `close()`

Returns `void`. Since v3.22.

Does nothing; retained for backward compatibility. As of v3.22, the `user.tab` file is no longer held open by a User object, so there is nothing to close.

## User.stats

Since v3.10.

User statistics (all READ ONLY)

### Properties

- `laston_date` (number, v3.10): Date of previous logon (time_t format)
- `firston_date` (number, v3.10): Date of first logon (time_t format)
- `total_logons` (number, v3.10): Total number of logons
- `logons_today` (number, v3.10): Total logons today
- `total_timeon` (number, v3.10): Total time used (in minutes)
- `timeon_today` (number, v3.10): Time used today (in minutes)
- `timeon_last_logon` (number, v3.10): Time used last session (in minutes)
- `total_posts` (number, v3.10): Total messages posted
- `total_emails` (number, v3.10): Total e-mails sent
- `total_feedbacks` (number, v3.10): Total feedback messages sent
- `email_today` (number, v3.10): E-mail sent today
- `posts_today` (number, v3.10): Messages posted today
- `bytes_downloaded_today` (number, v3.21): Bytes downloaded today
- `files_downloaded_today` (number, v3.21): Files downloaded today
- `bytes_uploaded` (number, v3.10): Total bytes uploaded
- `files_uploaded` (number, v3.10): Total files uploaded
- `bytes_downloaded` (number, v3.10): Total bytes downloaded
- `files_downloaded` (number, v3.10): Total files downloaded
- `download_cps` (number, v3.20): Latest average download rate, in characters (bytes) per second
- `leech_attempts` (number, v3.10): Suspected leech downloads
- `mail_waiting` (number, v3.12): Total number of e-mail messages currently waiting in inbox
- `read_mail_waiting` (number, v3.18c): Number of read e-mail messages currently waiting in inbox
- `unread_mail_waiting` (number, v3.18c): Number of unread e-mail messages currently waiting in inbox
- `spam_waiting` (number, v3.18c): Number of SPAM e-mail messages currently waiting in inbox
- `mail_pending` (number, v3.12): Number of e-mail messages sent, currently pending deletion

## User.security

Since v3.10.

User security settings

### Properties

- `password` (string, v3.10): Password
- `password_date` (number, v3.10): Date password last modified (time_t format)
- `level` (number, v3.10): Security level (0-99)
- `flags1` (number, v3.10): Flag set #1 (bit-flags) can use +/-[A-?] notation
- `flags2` (number, v3.10): Flag set #2 (bit-flags) can use +/-[A-?] notation
- `flags3` (number, v3.10): Flag set #3 (bit-flags) can use +/-[A-?] notation
- `flags4` (number, v3.10): Flag set #4 (bit-flags) can use +/-[A-?] notation
- `exemptions` (number, v3.10): Exemption flags (bit-flags) can use +/-[A-?] notation
- `restrictions` (number, v3.10): Restriction flags (bit-flags) can use +/-[A-?] notation
- `credits` (number, v3.10): Credits
- `free_credits` (number, v3.10): Free credits (for today only)
- `minutes` (number, v3.10): Extra minutes (time bank)
- `extra_time` (number, v3.10): Extra minutes (for today only)
- `expiration_date` (number, v3.10): Expiration date/time (time_t format)
- `deletion_date` (number, v3.20c): Deletion date/time (time_t format) - READ ONLY

## User.limits

Since v3.11.

User limitations based on security level (all READ ONLY)

### Properties

- `time_per_logon` (number, v3.11): Time (in minutes) per logon
- `time_per_day` (number, v3.11): Time (in minutes) per day
- `logons_per_day` (number, v3.11): Logons per day
- `lines_per_message` (number, v3.11): Lines per message (post or email)
- `email_per_day` (number, v3.11): Email sent per day
- `posts_per_day` (number, v3.11): Messages posted per day
- `free_credits_per_day` (number, v3.11): Free credits given per day
- `file_downloads_per_day` (number, v3.21): File downloads per day (0=Unlimited)

## MsgBase

Since v3.10.

Class used for accessing message bases

To create a new MsgBase object: `var msgbase = new MsgBase(`*`string`*` code_or_path, [`*`bool`*` is_path=false], [`*`bool`*` is_email=false])`\
where *code_or_path* is a sub-board internal code, or `'mail'` for the e-mail message base.\
When *is_path* is `true`, the string parameter specifies the path to a message base (not an internal code) - new behavior in v3.21.\
When *is_path* and *is_email* are both `true`, `open()` creates a new message base as an e-mail base (index records hold user numbers, duplicate messages are allowed) and fails if an existing message base is not an e-mail base - new behavior in v3.22.

The MsgBase retrieval methods that accept a `by_offset` argument as their optional first boolean argument will interpret the following *number* argument as either a 1-based unique message number (by_offset=`false`) or a 0-based message index-offset (by_offset=`true`). Retrieving messages by offset is faster than by number or message-id (string). Passing an existing message *header object* to the retrieval methods that support it (e.g. `get_msg_body()`) is even faster. 

### Properties

- `error` (string, read-only, v3.10, also `last_error`): Last occurred message base error
- `status` (number, read-only, v3.12): Return value of last *SMB Library* function call
- `file` (string, read-only, v3.10): Base path and filename of message base
- `debug` (number, v3.10)
- `retry_time` (number, v3.10): Message base open/lock retry timeout (in seconds)
- `retry_delay` (number, v3.11): Delay between message base open/lock retries (in milliseconds)
- `first_msg` (number, read-only, v3.10): First message number
- `last_msg` (number, read-only, v3.10): Last message number
- `total_msgs` (number, read-only, v3.10): Total number of messages
- `max_crcs` (number, read-only, v3.10): Maximum number of message CRCs to store (for dupe checking)
- `max_msgs` (number, read-only, v3.10): Maximum number of messages before expiration
- `max_age` (number, read-only, v3.10): Maximum age (in days) of messages to store
- `attributes` (number, read-only, v3.10): Message base attributes
- `subnum` (number, read-only, v3.10): Sub-board number (0-based, 65535 for e-mail)
- `is_open` (boolean, read-only, v3.10): *true* if the message base has been opened successfully

### Methods

#### `open()`

Returns `boolean`. Since v3.10.

Open message base

#### `close()`

Returns `boolean`. Since v3.10.

Close message base (if open)

#### `get_msg_header([bool by_offset=false] number|string number_or_offset_or_id [,bool expand_fields=true] [,bool include_votes=false])`

Returns `object`. Since v3.12.

Return a specific message header, *null* on failure. \
Pass *false* for the *expand_fields* argument (default: *true*) if you will be re-writing the header later with *put_msg_header()*\
Additional read-only header properties: *mime_version*, *content_type*, and *is_utf8*

#### `get_all_msg_headers([bool include_votes=false] [,bool expand_fields=true])`

Returns `object`. Since v3.16.

Return an object (associative array) of all message headers "indexed" by message number.\
Message headers returned by this function include additional properties: `upvotes`, `downvotes` and `total_votes`.\
Vote messages are excluded by default.

#### `put_msg_header([bool by_offset=false] [,number|string number_or_offset_or_id] object header)`

Returns `boolean`. Since v3.10.

Modify an existing message header (must have been 'got' without expanded fields)

#### `get_msg_body([bool by_offset=false] number|string|object number_or_offset_or_id_or_header [,bool strip_ctrl_a=false] [,bool dot_stuffing=false] [,bool include_tails=true] [,bool plain_text=false])`

Returns `string`. Since v3.10.

Return the entire body text of a specific message as a single string or *null* on failure.\
The default behavior is to leave Ctrl-A codes intact, do not stuff dots (e.g. per RFC-821), and to include tails (if any) in the returned body text.\
When *plain_text* is true, only the first plain-text portion of a multi-part MIME encoded message body is returned.\
The first argument (following the optional *by_offset* boolean) must be either a number (message number or index-offset), string (message-ID), or object (message header).\
The *by_offset* (`true`) argument should only be passed when the argument following it is the numeric index-offset of the message to be retrieved.\
By default (*by_offset*=`false`), a numeric argument would be interpreted as the message *number* to be retrieved.\
After reading a multi-part MIME-encoded message, new header properties may be available: *text_charset* and *text_subtype*.

#### `get_msg_tail([bool by_offset=false] number|string|object number_or_offset_or_id_or_header [,bool strip_ctrl_a=false])`

Returns `string`. Since v3.10.

Return the tail text of a specific message, *null* on failure

#### `get_msg_index([bool by_offset=false] number number_or_offset [,bool include_votes=false])`

Returns `object`. Since v3.11.

Return a specific message index record, *null* on failure.

The *index* object will contain the following properties:

|   |   |
|---|---|
| `attr` | Attribute bit-flags |
| `time` | Date/time imported (in time_t format) |
| `number` | Message number |
| `offset` | Record number in index file |

Indexes of regular messages will contain the following additional properties:

|   |   |
|---|---|
| `subject` | CRC-16 of lowercase message subject |
| `to` | CRC-16 of lowercase recipient's name (or user number if e-mail) |
| `from` | CRC-16 of lowercase sender's name (or user number if e-mail) |

Indexes of vote messages will contain the following additional properties:

|   |   |
|---|---|
| `vote` | vote value |
| `remsg` | number of message this vote is in response to |

#### `get_index()`

Returns `array`. Since v3.17c.

Return an array of message index records represented as objects, the same format as returned by *get_msg_index()*\
This is the fastest method of obtaining a list of all message index records.

#### `remove_msg([bool by_offset=false] number|string number_or_offset_or_id)`

Returns `boolean`. Since v3.11.

Mark message for deletion

#### `save_msg(object header [,object client=*none*] [,body_text=""] [,array rcpt_list=*none*])`

Returns `boolean`. Since v3.12.

Create a new message in message base.

The *header* object may contain the following properties:

|   |   |
|---|---|
| `subject` | Message subject *(required)* |
| `to` | Recipient's name *(required)* |
| `to_ext` | Recipient's user number (for local e-mail) |
| `to_org` | Recipient's organization |
| `to_net_type` | Recipient's network type (default: 0 for local) |
| `to_net_addr` | Recipient's network address |
| `to_agent` | Recipient's agent type |
| `to_list` | Comma-separated list of primary recipients, RFC822-style |
| `cc_list` | Comma-separated list of secondary recipients, RFC822-style |
| `from` | Sender's name *(required)* |
| `from_ext` | Sender's user number |
| `from_org` | Sender's organization |
| `from_net_type` | Sender's network type (default: 0 for local) |
| `from_net_addr` | Sender's network address |
| `from_agent` | Sender's agent type |
| `from_ip_addr` | Sender's IP address (if available, for security tracking) |
| `from_host_name` | Sender's host name (if available, for security tracking) |
| `from_protocol` | TCP/IP protocol used by sender (if available, for security tracking) |
| `from_port` | TCP/UDP port number used by sender (if available, for security tracking) |
| `sender_userid` | Sender's user ID (if available, for security tracking) |
| `sender_server` | Server's host name (if available, for security tracking) |
| `sender_time` | Time/Date message was received from sender (if available, for security tracking) |
| `replyto` | Replies should be sent to this name |
| `replyto_ext` | Replies should be sent to this user number |
| `replyto_org` | Replies should be sent to organization |
| `replyto_net_type` | Replies should be sent to this network type |
| `replyto_net_addr` | Replies should be sent to this network address |
| `replyto_agent` | Replies should be sent to this agent type |
| `replyto_list` | Comma-separated list of mailboxes to reply-to, RFC822-style |
| `mime_version` | MIME Version (optional; ignored if `field_list` already has a `MIME-Version:` line, as in a header read from a base) |
| `content_type` | MIME Content-Type (optional; ignored if `field_list` already has a `Content-Type:` line, as in a header read from a base) |
| `summary` | Message Summary (optional) |
| `editor` | Message Editor used by author (optional) |
| `tags` | Message Tags (space-delimited, optional) |
| `id` | Message's RFC-822 compliant Message-ID |
| `reply_id` | Message's RFC-822 compliant Reply-ID |
| `reverse_path` | Message's SMTP sender address |
| `forward_path` | Argument to SMTP 'RCPT TO' command |
| `path` | Messages's NNTP path |
| `newsgroups` | Message's NNTP newsgroups header |
| `ftn_msgid` | FidoNet FTS-9 Message-ID |
| `ftn_reply` | FidoNet FTS-9 Reply-ID |
| `ftn_area` | FidoNet FTS-4 echomail AREA tag |
| `ftn_flags` | FidoNet FSC-53 FLAGS |
| `ftn_pid` | FidoNet FSC-46 Program Identifier |
| `ftn_tid` | FidoNet FSC-46 Tosser Identifier |
| `ftn_charset` | FidoNet FTS-5003 Character Set Identifier |
| `date` | RFC-822 formatted date/time |
| `attr` | Attribute bit-flags |
| `auxattr` | Auxiliary attribute bit-flags |
| `netattr` | Network attribute bit-flags |
| `when_written_time` | Date/time (in time_t format) |
| `when_written_zone` | Time zone (in SMB format) |
| `when_written_zone_offset` | Time zone in minutes east of UTC |
| `when_imported_time` | Date/time message was imported |
| `when_imported_zone` | Time zone (in SMB format) |
| `when_imported_zone_offset` | Time zone in minutes east of UTC |
| `thread_id` | Thread identifier (originating message number) |
| `thread_back` | Message number that this message is a reply to |
| `thread_next` | Message number of the next reply to the original message in this thread |
| `thread_first` | Message number of the first reply to this message |
| `votes` | Bit-field of votes if ballot, maximum allowed votes per ballot if poll |
| `priority` | Priority value following the *X-Priority* email header scheme (1 = highest, 3 = normal, 5 = lowest, 0 = unspecified) |
| `delivery_attempts` | Number of failed delivery attempts (e.g. over SMTP) |
| `field_list[].type` | Other SMB header fields (type) |
| `field_list[].data` | Other SMB header fields (data) |
| `can_read` | true if the current user can read this validated or unmoderated message |

\
The optional *client* argument is an instance of the *Client* class to be used for the security log header fields (e.g. sender IP address, hostname, protocol, and port). The global client object will be used if this parameter is omitted.\
\
The optional *rcpt_list* is an array of objects that specifies multiple recipients for a single message (e.g. bulk e-mail). Each recipient object in the array may include the following header properties (described above): \
*to*, *to_ext*, *to_org*, *to_net_type*, *to_net_addr*, and *to_agent*

#### `save_msg_from_file(object header, string body_path [,array rcpt_list=*none*])`

Returns `boolean`. Since v3.22.

Save a message to the message base, like *save_msg()*, with the body read natively from the file *body_path* (the body never becomes a JavaScript string). The *header* and *rcpt_list* are as for *save_msg()*. Returns *false* (see *last_error*) if the file is missing, unreadable or contains a NUL character.\
\
An entry of *rcpt_list* may include a `netattr` property, which replaces the header's network attribute bit-flags for that recipient's copy only (also for *save_msg()*).

#### `copy_msg(number msg_number, MsgBase dest [,object header_changes])`

Returns `number`. Since v3.22.

Copy a message into another open message base, returning the number of the new message in *dest* or *false* on failure (with *last_error* set on this message base).\
Every header field, the attributes and the body (as stored) are copied unchanged, except the message number, the index record (built for the type of *dest*) and the thread links: *thread_id* becomes the copy's own number (a new thread) and *thread_back*, *thread_next* and *thread_first* are cleared; the *id* and *reply_id* strings are kept.\
The optional *header_changes* object is applied to the copy before it is written; the only supported properties are *tags* and *attr* (`MSG_DELETE` in *attr* is not applied to the copy), and any other property fails the copy (*false*, with *last_error* and *status* set).\
A message already marked for deletion is copied, and the copy is not marked for deletion.\
A message with attached files is not copied (use *move_msg()*).

#### `move_msg(number msg_number, MsgBase dest [,object header_changes])`

Returns `number`. Since v3.22.

Copy a message into another open message base, as *copy_msg()* does, and mark the original for deletion, returning the number of the new message in *dest* or *false* on failure (with *last_error* set on this message base).\
If the original cannot be marked for deletion, the outcome depends on its state when read back: still not marked, the copy is marked for deletion instead and *false* is returned; marked despite the error, the copy is kept and the move succeeds; unreadable, the copy is kept and *false* is returned, so a live duplicate can remain in *dest* (*last_error* says so). If another process (e.g. a concurrent move of the same message) marked the original for deletion after it was read, the copy is marked for deletion and *false* is returned.\
Any attached files are left in place and passed to the copy: the original no longer refers to them.\
A message already marked for deletion, or a *dest* that is this message base, is refused.

#### `purge()`

Returns `number`. Since v3.22.

Free the messages marked for deletion: their index records, headers and data (data shared with other messages, e.g. saved with a *rcpt_list*, is kept for them). Returns the number of messages purged (`0` when there was nothing to purge, so test for failure with `=== false`) or *false* on failure (see *last_error*). A failure after the index was rewritten leaves the purged messages out of the index even though freeing their blocks failed (*last_error* says so). The remaining messages keep their numbers and order. Attached files are not removed. Unlike the daily e-mail maintenance, which expires old mail and so spares permanent messages, a message marked for deletion is purged even if it is also marked permanent.\
Allowed only on a message base opened by path: the e-mail message base and the sub-boards are maintained by the BBS and are refused, as is a file base.

#### `get_msg_parts(number msg_number)`

Returns `array`. Since v3.22.

Return an array of the leaf MIME parts of a message, in document order, or *null* on failure (see *last_error*). Each element is an object with the properties: *id* (a dotted path, e.g. `"1"` or `"2.1"`), *content_type* (lowercase, without parameters), *charset* (lowercase or empty), *name* (file name, or empty), *content_id* (without angle brackets), *disposition* (`inline`, `attachment` or empty) and *size* (the decoded length, in bytes).\
A message that is not MIME-encoded is one `text/plain` part, whose *charset* is `utf-8` for a UTF-8 message, else that of its FidoNet charset (CHRS) header field, else `cp437` for a local, FidoNet or QWK message, else `windows-1252`.\
Multiparts nested more than 16 levels deep are one `application/octet-stream` part.

#### `save_msg_part(number msg_number, string part_id, string path)`

Returns `boolean`. Since v3.22.

Write the decoded content of a part (an *id* from *get_msg_parts()*) of a message to the file *path*, natively (the content never becomes a JavaScript string). Part id `"0"` writes the whole message body as stored (not decoded). Returns *false* on failure (see *last_error*).

#### `vote_msg(object header)`

Returns `boolean`. Since v3.17.

Create a new vote in message base.

The *header* object should contain the following properties:

|   |   |
|---|---|
| `from` | Sender's name *(required)* |
| `from_ext` | Sender's user number (if applicable) |
| `from_net_type` | Sender's network type (default: 0 for local) |
| `from_net_addr` | Sender's network address |
| `reply_id` | The Reply-ID of the message being voted on (or specify thread_back) |
| `thread_back` | Message number of the message being voted on |
| `attr` | Should be either MSG_UPVOTE, MSG_DOWNVOTE, or MSG_VOTE (if answer to poll) |

#### `add_poll(object header)`

Returns `boolean`. Since v3.17.

Create a new poll in message base.

The *header* object should contain the following properties:

|   |   |
|---|---|
| `subject` | Polling question *(required)* |
| `from` | Sender's name *(required)* |
| `from_ext` | Sender's user number (if applicable) |
| `from_net_type` | Sender's network type (default: 0 for local) |
| `from_net_addr` | Sender's network address |

#### `close_poll(number message_number, string user_name_or_alias)`

Returns `boolean`. Since v3.17.

Close an existing poll

#### `how_user_voted(number message_number, string user_name_or_alias)`

Returns `number`. Since v3.17.

Return 0 for no votes, 1 for an up-vote, 2 for a down-vote, or in the case of a poll-response: a bit-field of votes.

#### `dump_msg_header(object header)`

Returns `array`. Since v3.17c.

Dump a message header object to an array of strings for diagnostic uses

## MsgBase.cfg

Since v3.10.

Configuration parameters for this message area (*sub-boards only*) - READ ONLY

### Properties

- `index` (number, read-only, v3.12): Index into sub_list array (or -1 if not in array)
- `grp_index` (number, read-only, v3.14): Group's index into grp_list array
- `number` (number, read-only, v3.10f): Unique (zero-based) number for this sub-board
- `grp_number` (number, read-only, v3.10m): Group number
- `grp_name` (string, read-only, v3.12): Group name
- `code` (string, read-only, v3.10j): Sub-board internal code
- `name` (string, read-only, v3.10j): Sub-board name
- `description` (string, read-only, v3.10j): Sub-board description
- `qwk_name` (string, read-only, v3.10j): QWK conference name
- `area_tag` (string, read-only, v3.19): Area tag for FidoNet-style echoes, a.k.a. EchoTag
- `newsgroup` (string, read-only, v3.10j): Newsgroup name (as configured or dynamically generated)
- `ars` (string, read-only, v3.11): Sub-board access requirements
- `read_ars` (string, read-only, v3.11): Sub-board reading requirements
- `post_ars` (string, read-only, v3.11): Sub-board posting requirements
- `operator_ars` (string, read-only, v3.11): Sub-board operator requirements
- `moderated_ars` (string, read-only, v3.11): Sub-board moderated-user requirements (if non-blank)
- `data_dir` (string, read-only, v3.10j): Sub-board data storage location
- `fidonet_addr` (string, read-only, v3.20): FidoNet node address
- `fidonet_origin` (string, read-only, v3.10j): FidoNet origin line
- `qwknet_tagline` (string, read-only, v3.10j): QWK Network tagline
- `settings` (number, read-only, v3.10j): Toggle options (bit-flags) - see `SUB_*` in `sbbsdefs.js` for details
- `ptridx` (number, read-only, v3.10j): Index into message scan configuration/pointer file
- `qwk_conf` (number, read-only, v3.10j): QWK conference number
- `max_crcs` (number, read-only, v3.10f): Configured maximum number of message CRCs to store (for dupe checking)
- `max_msgs` (number, read-only, v3.10f): Configured maximum number of messages before purging
- `max_age` (number, read-only, v3.10f): Configured maximum age (in days) of messages before expiration
- `print_mode` (number, read-only, v3.17c): Additional print mode flags to use when printing messages - see `P_*` in `sbbsdefs.js` for details
- `print_mode_neg` (number, read-only, v3.17c): Print mode flags to *negate* when printing messages - see `P_*` in `sbbsdefs.js` for details

## MsgBase.IndexPrototype

Since v3.17.

Prototype for all index objects.  Can be used to extend these objects.

## MsgBase.HeaderPrototype

Since v3.17.

Prototype for all header objects.  Can be used to extend these objects.

## FileBase

Since v3.19.

Class used for accessing file databases

To create a new FileBase object: `var filebase = new FileBase(`*`string`*` code_or_path, [`*`bool`*` is_path=false])`\
where *code_or_path* is a file directory internal code, or ...\
when *is_path* is `true`, the string parameter specifies the path to a file base (not an internal code) - new behavior in v3.21.

### Properties

- `error` (string, read-only, v3.19, also `last_error`): Last occurred file base error description
- `status` (number, read-only, v3.19): Return value of last *SMB Library* function call
- `file` (string, read-only, v3.19): Base path and filename of file base
- `debug` (boolean, v3.19)
- `retry_time` (number, v3.19): File base open/lock retry timeout (in seconds)
- `retry_delay` (number, v3.19): Delay between file base open/lock retries (in milliseconds)
- `first_file` (number, read-only, v3.19): First file number
- `last_file` (number, read-only, v3.19): Last file number
- `last_file_time` (number, read-only, v3.19): Time-stamp of last file
- `files` (number, read-only, v3.19): Total number of files
- `update_time` (number, v3.19): Time-stamp of file base index (only writable when file base is closed)
- `max_files` (number, read-only, v3.19): Maximum number of files before expiration
- `max_age` (number, read-only, v3.19): Maximum age (in days) of files to store
- `attributes` (number, read-only, v3.19): File base attributes
- `dirnum` (number, read-only, v3.19): Directory number (0-based, -1 if invalid)
- `is_open` (boolean, read-only, v3.19): *true* if the file base has been opened successfully

### Methods

#### `open()`

Returns `boolean`. Since v3.19.

Open file base

#### `lock()`

Returns `boolean`. Since v3.21f.

Lock an open file base for maintenance (prevents subsequent/concurrent opens if locked successfully, i.e. returns `true`)

#### `unlock()`

Returns `boolean`. Since v3.21f.

Unlock a locked file base

#### `close()`

Returns `boolean`. Since v3.19.

Close file base (if open), unlocks the base if it was previously locked

#### `get(string|object filename_or_file_meta [,number detail=FileBase.DETAIL.NORM])`

Returns `object`. Since v3.19.

Get a file metadata object or `null` on failure. The file-meta-object may contain the following properties (depending on *detail* value):

|   |   |
|---|---|
| `name` | Filename *(required)* |
| `vpath` | Virtual path to file *READ ONLY* |
| `desc` | Description (summary, 58 chars or less) |
| `extdesc` | Extended description (multi-line description, e.g. DIZ) |
| `author` | File author name (e.g. from SAUCE record) |
| `author_org` | File author organization (group, e.g. from SAUCE record) |
| `from` | Uploader's user name (e.g. for awarding credits) |
| `from_ip_addr` | Uploader's IP address (if available, for security tracking) |
| `from_host_name` | Uploader's host name (if available, for security tracking) |
| `from_protocol` | TCP/IP protocol used by uploader (if available, for security tracking) |
| `from_port` | TCP/UDP port number used by uploader (if available, for security tracking) |
| `to_list` | Comma-separated list of recipient user numbers (for user-to-user transfers) |
| `tags` | Space-separated list of tags |
| `anon` | `true` if the file was uploaded anonymously |
| `size` | File size, in bytes, at the time of upload |
| `cost` | File credit value (0=free) |
| `time` | File modification date/time (in time_t format) |
| `added` | Date/time file was uploaded/imported (in time_t format) |
| `last_downloaded` | Date/time file was last downloaded (in time_t format) or 0=never |
| `times_downloaded` | Total number of times file has been downloaded |
| `crc16` | 16-bit CRC of file contents |
| `crc32` | 32-bit CRC of file contents |
| `md5` | 128-bit MD5 digest of file contents (hexadecimal) |
| `sha1` | 160-bit SHA-1 digest of file contents (hexadecimal) |
| `auxdata` | File auxiliary information (JSON) |

#### `get_list([string filespec] [,number detail=FileBase.DETAIL.NORM] [,number since-time=0] [,bool sort=true] [,number order])`

Returns `array`. Since v3.19.

Get a list (array) of file metadata objects, the default sort order is the sysop-configured order or `FileBase.SORT.NAME_AI`

#### `get_name(path/filename)`

Returns `string`. Since v3.19.

Return index-formatted (e.g. shortened) version of filename without path (file base does not have to be open)

#### `get_names([string filespec] [,number since-time=0] [,bool sort=true] [,number order])`

Returns `array`. Since v3.19.

Get a list of index-formatted (e.g. shortened) filenames (strings) from file base index, the default sort order is the sysop-configured order or `FileBase.SORT.NAME_AI`

#### `get_path(string|object filename_or_file_meta)`

Returns `string`. Since v3.19.

Get the full path to the local file

#### `get_size(string|object filename_or_file_meta)`

Returns `number`. Since v3.19.

Get the size of the local file, in bytes, or -1 if it does not exist

#### `get_time(string|object filename_or_file_meta)`

Returns `number`. Since v3.19.

Get the modification date/time stamp of the local file

#### `add(object file-meta-object [,bool use_diz=true-if-no-extdesc] [,object client=none])`

Returns `boolean`. Since v3.19.

Add a file to the file base, returning `true` on success or `false` upon failure.  Pass `use_diz` parameter as `true` or `false` to force or prevent the extraction/import of description file (e.g. FILE_ID.DIZ) within archive (e.g. ZIP) file.

#### `remove(filename [,bool delete=false])`

Returns `boolean`. Since v3.19.

Remove an existing file from the file base and optionally delete file, may throw exception on errors (e.g. file remove failure)

#### `update(filename, object file-meta-object [,bool use_diz_always=false] [,bool readd_always=false])`

Returns `boolean`. Since v3.19.

Update metadata and/or rename an existing file in the file base, may throw exception on errors (e.g. file rename failure)

#### `renew(filename)`

Returns `boolean`. Since v3.19.

Remove and re-add (as new) an existing file in the file base

#### `hash(string filename_or_fullpath)`

Returns `object`. Since v3.19.

Calculate hashes of a file's contents (file base does not have to be open)

#### `dump(filename)`

Returns `array`. Since v3.19.

Dump file header fields to an array of strings for diagnostic uses

#### `format_name(path/filename [,number size=12] [,bool pad=false])`

Returns `string`. Since v3.19.

Return formatted (e.g. shortened) version of filename without path (file base does not have to be open) for display (also available as a class method)

## FileBase.DETAIL

Detail level numeric constants (in increasing verbosity)

### Properties

- `MIN` (number, read-only, v3.19): Include indexed-filenames only
- `NORM` (number, read-only, v3.19): Normal level of file detail (e.g. full filenames, minimal metadata)
- `EXTENDED` (number, read-only, v3.19): Normal level of file detail plus extended descriptions
- `AUXDATA` (number, read-only, v3.20): Normal level of file detail plus extended descriptions and auxiliary data (JSON format)
- `MAX` (number, read-only, v3.19): Maximum file detail, include undefined/null property values

## FileBase.SORT

Sort order numeric constants

### Properties

- `NATURAL` (number, read-only, v3.19): Natural/index order (no sorting)
- `NAME_AI` (number, read-only, v3.19): Filename ascending, case insensitive sort order
- `NAME_DI` (number, read-only, v3.19): Filename descending, case insensitive sort order
- `NAME_AS` (number, read-only, v3.19): Filename ascending, case sensitive sort order
- `NAME_DS` (number, read-only, v3.19): Filename descending, case sensitive sort order
- `DATE_A` (number, read-only, v3.19): Import date/time ascending sort order
- `DATE_D` (number, read-only, v3.19): Import date/time descending sort order
- `SIZE_A` (number, read-only, v3.19c): File size in bytes, ascending sort order
- `SIZE_D` (number, read-only, v3.19c): File size in bytes, descending sort order

## File

Since v3.10.

Class used for opening, creating, reading, or writing files on the local file system

Special features include:

- Exclusive-access files (default) or shared files
  - optional record-locking
  - buffered or non-buffered I/O
- Support for binary files
  - native or network byte order (endian)
  - automatic Unix-to-Unix (*UUE*), yEncode (*yEnc*) or Base64 encoding/decoding
- Support for ASCII text files
  - supports line-based I/O
    - entire file may be read or written as an array of strings
    - individual lines may be read or written one line at a time
  - supports fixed-length records
    - optional end-of-text (*etx*) character for automatic record padding/termination
    - Synchronet `.dat` files use an *etx* value of 3 (Ctrl-C)
  - supports `.ini` formatted configuration files
- Dynamically-calculated industry standard checksums (e.g. CRC-16, CRC-32, MD5)

To create a new File object: `var f = new File(`*`filename`*`)`

### Properties

- `name` (string, read-only, v3.10): Filename specified in constructor
- `mode` (string, read-only, v3.10): Mode string specified in *open* call
- `exists` (boolean, read-only, v3.10): *true* if the file is open or exists (case-insensitive)
- `is_open` (boolean, read-only, v3.10): *true* if the file has been opened successfully
- `eof` (boolean, read-only, v3.10): *true* if the current file position is at the *end of file*
- `error` (number, read-only, v3.10): The last occurred error value (use *clear_error* to clear)
- `descriptor` (number, read-only, v3.10): The open file descriptor (advanced use only)
- `etx` (number, v3.10): End-of-text character (advanced use only), if non-zero used by *read*, *readln*, and *write*
- `debug` (boolean, v3.10): Set to *true* to enable debug log output
- `position` (number, v3.10): The current file position (offset in bytes), change value to seek within file
- `date` (number, v3.11): Last modified date/time (in time_t format)
- `length` (number, v3.10): The current length of the file (in bytes)
- `attributes` (number, v3.10): File type/mode flags (i.e. `struct stat.st_mode` value, compatible with `file_chmod()`)
- `network_byte_order` (boolean, v3.11): Set to *true* if binary data is to be written and read in Network Byte Order (big end first)
- `rot13` (boolean, v3.11): Set to *true* to enable automatic ROT13 translation of text
- `uue` (boolean, v3.11): Set to *true* to enable automatic Unix-to-Unix encode and decode on `read` and `write` calls
- `yenc` (boolean, v3.11): Set to *true* to enable automatic yEnc encode and decode on `read` and `write` calls
- `base64` (boolean, v3.11): Set to *true* to enable automatic Base64 encode and decode on `read` and `write` calls
- `crc16` (number, read-only, v3.11): Calculated 16-bit CRC of file contents
- `crc32` (number, read-only, v3.11): Calculated 32-bit CRC of file contents
- `chksum` (number, read-only, v3.11): Calculated 32-bit checksum of file contents
- `md5_hex` (string, read-only, v3.11): Calculated 128-bit MD5 digest of file contents as hexadecimal string
- `md5_base64` (string, read-only, v3.11): Calculated 128-bit MD5 digest of file contents as base64-encoded string
- `sha1_hex` (string, read-only, v3.19): Calculated 160-bit SHA1 digest of file contents as hexadecimal string
- `sha1_base64` (string, read-only, v3.19): Calculated 160-bit SHA1 digest of file contents as base64-encoded string
- `sha256_hex` (string, read-only, v3.22): Calculated 256-bit SHA-256 digest of file contents as hexadecimal string
- `sha256_base64` (string, read-only, v3.22): Calculated 256-bit SHA-256 digest of file contents as base64-encoded string
- `ini_key_len` (number, v3.17): Ini style: minimum key length (for left-justified white-space padded keys)
- `ini_key_prefix` (string, v3.17): Ini style: key prefix (e.g. '\\t', null = default prefix)
- `ini_section_separator` (string, v3.17): Ini style: section separator (e.g. '\\n', null = default separator)
- `ini_value_separator` (string, v3.17): Ini style: value separator (e.g. ' = ', null = default separator)
- `ini_bit_separator` (string, v3.17): Ini style: bit separator (e.g. ' | ', null = default separator)
- `ini_literal_separator` (string, v3.17): Ini style: literal separator (null = default separator)

### Methods

#### `open([string mode="w+"] [,bool shareable=false] [,number buffer_length])`

Returns `boolean`. Since v3.10.

Open file, *shareable* defaults to *false*, *buffer_length* defaults to 2048 bytes, mode (default: `'w+'`) specifies the type of access requested for the file, as follows:\
`r ` open for reading; if the file does not exist or cannot be found, the open call fails\
`w ` open an empty file for writing; if the given file exists, its contents are destroyed\
`a ` open for writing at the end of the file (appending); creates the file first if it doesn't exist\
`r+` open for both reading and writing (the file must exist)\
`w+` open an empty file for both reading and writing; if the given file exists, its contents are destroyed\
`a+` open for reading and appending\
`b ` open in binary (untranslated) mode; translations involving carriage-return and linefeed characters are suppressed (e.g. `r+b`)\
`x ` open a *non-shareable* file (that must not already exist) for *exclusive* access\
\
**Note:** When using the `iniSet` methods to modify a `.ini` file, the file must be opened for both reading **and** writing.\
\
**Note:** To open an existing or create a new file for both reading and writing (e.g. updating an `.ini` file) use the *exists* property like so:\
`file.open(file.exists ? 'r+':'w+');`\
\
**Note:** When *shareable* is `false`, uses the Synchronet `nopen()` function which will lock the file and perform automatic retries.  The lock mode is as follows:\
`r ` DENYWRITE - Allows other scripts to open the file for reading, but not for writing.\
`w ` DENYALL - Does not allow other scripts to open the file when *shareable* is set to true\
`a ` DENYALL - Does not allow other scripts to open the file when *shareable* is set to true\
`r+` DENYALL - Does not allow other scripts to open the file when *shareable* is set to true\
`w+` DENYALL - Does not allow other scripts to open the file when *shareable* is set to true\
`a+` DENYALL - Does not allow other scripts to open the file when *shareable* is set to true\
\
When *shareable* is `true` uses the standard C `fopen()` function, and will only attempt to open the file once and will perform no locking.\
The behavior when one script has a file opened with *shareable* set to a different value than is used with a new call is OS specific.  On Windows, the second open will always fail and on \*nix, the second open will always succeed.

#### `popen([string mode="r+"] [,number buffer_length])`

Returns `boolean`. Since v3.15.

Open pipe to command, *buffer_length* defaults to 2048 bytes, mode (default: `'r+'`) specifies the type of access requested for the file, as follows:\
`r ` read the programs stdout;\
`w ` write to the programs stdin\
`r+` open for both reading stdout and writing stdin\
Append `b` to the mode for binary (no new-line translation).\
In `'r+'` mode, call `flush()` between writing and reading.\
`close()` waits for the command to exit.

#### `close()`

Returns `void`. Since v3.10.

Close file

#### `remove()`

Returns `boolean`. Since v3.10.

Remove the file from the disk

#### `clear_error()`

Returns `boolean`. Since v3.10. Also `clearError()`.

Clears the current error value (AKA clearError)

#### `flush()`

Returns `boolean`. Since v3.10.

Flush/commit buffers to disk

#### `rewind()`

Returns `boolean`. Since v3.11.

Repositions the file pointer (*position*) to the beginning of a file and clears error and end-of-file indicators

#### `truncate([length=0])`

Returns `boolean`. Since v3.14.

Changes the file *length* (default: 0) and repositions the file pointer (*position*) to the new end-of-file

#### `lock([offset=0] [,length=*file_length-offset*])`

Returns `boolean`. Since v3.10.

Lock file record for exclusive access (file must be opened *shareable*)

#### `unlock([offset=0] [,length=*file_length-offset*])`

Returns `boolean`. Since v3.10.

Unlock file record for exclusive access

#### `read([maxlen=*file_length-file_position*])`

Returns `string`. Since v3.10.

Read a string from file (optionally unix-to-unix or base64 encoding in the process), *maxlen* defaults to the current length of the file minus the current file position

#### `readln([maxlen=512])`

Returns `string`. Since v3.10.

Read a line-feed terminated string, *maxlen* defaults to 512 characters. Returns *null* upon end of file.

#### `readBin([bytes=4] [,count=1])`

Returns `number`. Since v3.10.

Read one or more binary integers from the file, default number of *bytes* is 4 (32-bits). if count is not equal to 1, an array is returned (even if no integers were read)

#### `readAll([maxlen=512])`

Returns `array`. Since v3.10.

Read all lines into an array of strings, *maxlen* defaults to 512 characters

#### `raw_read([maxlen=1])`

Returns `string`. Since v3.17.

Read a string from underlying file descriptor. Undefined results when mixed with any other read/write methods except raw_write, including indirect ones. *maxlen* defaults to one

#### `raw_pollin([timeout])`

Returns `boolean`. Since v3.17.

Waits up to *timeout* milliseconds (or forever if timeout is not specified) for data to be available via raw_read().

#### `write(text [,length=*text_length*])`

Returns `boolean`. Since v3.10.

Write a string to the file (optionally unix-to-unix or base64 decoding in the process). If the specified *length* is longer than the *text*, the remaining length will be written as NUL bytes.

#### `writeln([text])`

Returns `boolean`. Since v3.10.

Write a new-line terminated string (a line of text) to the file

#### `writeBin(number|array value [,number bytes=4])`

Returns `boolean`. Since v3.10.

Write one or more binary integers to the file, default number of *bytes* is 4 (32-bits). If value is an array, writes the entire array to the file.

#### `writeAll(array lines)`

Returns `boolean`. Since v3.10.

Write an array of new-line terminated strings (lines of text) to the file

#### `raw_write(text)`

Returns `boolean`. Since v3.17.

Write a string to the underlying file descriptor. Undefined results when mixed with any other read/write methods except raw_read, including indirect ones.

#### `printf(format [,args])`

Returns `number`. Since v3.10.

Write a C-style formatted string to the file (ala the standard C `fprintf` function)

#### `iniGetSections([prefix=*none*])`

Returns `array`. Since v3.11.

Parse all section names from a `.ini` file (format = '`[section]`') and return the section names as an *array of strings*, optionally, only those section names that begin with the specified *prefix*

#### `iniGetKeys([section=*root*])`

Returns `array`. Since v3.11.

Parse all key names from the specified *section* in a `.ini` file and return the key names as an *array of strings*. if *section* is undefined, returns key names from the *root* section

#### `iniGetValue(section, key [,default=*none*])`

Returns `undefined`. Since v3.11.

Parse a key from a `.ini` file and return its value (format = '`key = value`'). To parse a key from the *root* section, pass *null* for *section*. Returns the specified *default* value if the key or value is missing or invalid.\
Returns a *bool*, *number*, *string*, *date*, or an *array of strings* determined by the type of *default* value specified. \
**Note:** To insure that any/all values are returned as a string (e.g. numeric passwords are **not** returned as a *number*), pass an empty string ('') for the *default* value.

#### `iniSetValue(section, key [,value=*none*])`

Returns `boolean`. Since v3.12.

Set the specified *key* to the specified *value* in the specified *section* of a `.ini` file. to set a key in the *root* section, pass *null* for *section*. 

#### `iniGetObject([section=*root*] [,bool lowercase=false] [,bool blanks=false] [,bool strings=false])`

Returns `object`. Since v3.11.

Parse an entire section from a .ini file and return all of its keys (optionally lowercased) and values as properties of an object.\
If *section* is `null` or `undefined`, returns keys and values from the *root* section.\
If *blanks* is `true` then empty string (instead of `undefined`) values may included in the returned object.\
If *strings* is `true` then all values are returned as strings, exactly as they appear in the file, rather than converted to numbers or Booleans (v3.22).\
Returns *null* if the specified *section* does not exist in the file or the file has not been opened.

#### `iniSetObject(section, object object)`

Returns `boolean`. Since v3.12.

Write all the properties of the specified *object* as separate `key=value` pairs in the specified *section* of a `.ini` file.\
To write an object in the *root* section, pass *null* for *section*.\
**Note:** this method does not remove unreferenced keys from an existing section. If your intention is to *replace* an existing section, use the `iniRemoveSection` function first.

#### `iniGetAllObjects([string name_property] [,string prefix=*none*] [,bool lowercase=false] [,blanks=false] [,bool strings=false])`

Returns `array`. Since v3.11.

Parse all sections from a .ini file and return all (non-*root*) sections in an array of objects with each section's keys (optionally lowercased) as properties of each object.\
*name_property* is the name of the property to create to contain the section's name (optionally lowercased, default is `"name"`), the optional *prefix* has the same use as in the `iniGetSections` method.\
If a (String) *prefix* is specified, it is removed from each section's name.\
If *blanks* is `true` then empty string (instead of `undefined`) values may be included in the returned objects.\
If *strings* is `true` then all values are returned as strings, exactly as they appear in the file, rather than converted to numbers or Booleans (v3.22).

#### `iniSetAllObjects(object array [,name_property="name"])`

Returns `boolean`. Since v3.12.

Write an array of objects to a .ini file, each object in its own section named after the object's *name_property* (default: `name`)

#### `iniRemoveKey(section, key)`

Returns `boolean`. Since v3.14.

Remove specified *key* from specified *section* in `.ini` file.

#### `iniRemoveSection(section)`

Returns `boolean`. Since v3.14.

Remove specified *section* from `.ini` file.

#### `iniRemoveSections([prefix])`

Returns `boolean`. Since v3.20.

Remove all sections from `.ini` file, optionally only sections with the specified section name *prefix*.

#### `iniReadAll()`

Returns `array`. Since v3.18c.

Read entire `.ini` file into an array of strings (with `!include`ed files).

## Archive

Since v3.19.

Class used for creating, reading, or extracting archive files on the local file system\
Note: cannot be used to update (e.g. add/remove/replace files in) an existing archive.

To create a new Archive object: `var a = new Archive(`*`filename`*`)`

### Properties

- `type` (string, read-only, v3.19): Format/compression type of archive file
- `name` (string, read-only, v3.19): Filename specified in constructor

### Methods

#### `create([string format] [,bool with_path=false] [,array file_list])`

Returns `number`. Since v3.19.

Create an archive of the specified format (e.g. 'zip', '7z', 'tgz').\
Returns the number of files archived.\
Will throw exception upon error.

#### `read(string path/filename)`

Returns `string`. Since v3.19.

Read and return the contents of the specified archived text file.

#### `extract(output_directory [,bool with_path=false] [,bool overwrite=true] [,number max_files=0] [,string file/pattern] [,...] [,bool recurse=false])`

Returns `number`. Since v3.19.

Extract files from an archive to specified output directory.\
Returns the number of files extracted.\
Will throw exception upon error.

#### `list([bool hash=false] [,string file/pattern])`

Returns `array`. Since v3.19.

Get list of archive contents as an array of objects, optionally filtered by a specified path/filename pattern.

Archived object properties:

|   |   |   |
|---|---|---|
| Name | Type | Description |
| `type` | string | Item type: 'file', 'link', or 'directory' |
| `name` | string | Item path/name |
| `path` | string | Source path |
| `symlink` | string |
| `hardlink` | string |
| `size` | number | Item size in bytes |
| `time` | number | Modification date/time in time_t format |
| `mode` | number | Permissions/mode flags |
| `user` | string | Owner name |
| `group` | string | Owner group |
| `format` | string | Archive format |
| `compression` | string | Compression method |
| `fflags` | string |
| `crc16` | number | 16-bit CRC, when *hash* is true and `type` is 'file' |
| `crc32` | number | 32-bit CRC, when *hash* is true and `type` is 'file' |
| `md5` | string | Hexadecimal MD-5 sum, when *hash* is true and `type` is 'file' |
| `sha1` | string | Hexadecimal SHA-1 sum, when *hash* is true and `type` is 'file' |

When the `hash` parameter is `true`, calculates and returns hash/digest values of files in stored archive.

## Archive (class)

### Properties

- `supported_formats` (object, read-only, v3.20c)

## Queue

Since v3.12.

Class for bi-directional message queues. Used for inter-thread/module communications.

To create a new (named) Queue object: `var q = new Queue(`*`name`*`)`

### Properties

- `name` (string, read-only, v3.12): Name of the queue (if it has one)
- `data_waiting` (boolean, read-only, v3.12): `true` if data is waiting to be read from queue
- `read_level` (number, read-only, v3.12): Number of values in the read queue
- `write_level` (number, read-only, v3.12): Number of values in the write queue
- `owner` (boolean, read-only, v3.16): `true` if current thread is the owner/creator of the queue
- `orphan` (boolean, read-only, v3.17c): `true` if the owner of the queue has detached from the queue

### Methods

#### `poll([number timeout=0])`

Returns `undefined`. Since v3.12.

Wait for any value to be written to the queue for up to *timeout* milliseconds (default: *0*), returns `true` or the *name* (string) of the value waiting (if it has one), or `false` if no values are waiting

#### `read([string name] or [number timeout=0])`

Returns `undefined`. Since v3.13.

Read a value from the queue, if *name* not specified, reads next value from the bottom of the queue (waiting up to *timeout* milliseconds)

#### `peek([number timeout=0])`

Returns `undefined`. Since v3.13.

Peek at the value at the bottom of the queue, wait up to *timeout* milliseconds for any value to be written (default: *0*)

#### `write(value [,name=*none*])`

Returns `boolean`. Since v3.12.

Write a value (optionally named) to the queue

## Socket

Since v3.10.

Class used for TCP/IP socket communications

To create a new Socket object: `load('sockdefs.js'); var s = new Socket(`*`type`*`, `*`protocol`*` ,`*`ipv6`*`=false)`\
where *type* = `SOCK_STREAM` for TCP (default) or `SOCK_DGRAM` for UDP\
and *protocol* (optional) = the name of the protocol or service the socket is to be used for\
To create a socket from an existing socket descriptor: `var s = new Socket(true, `*`descriptor`*`)`\
where *descriptor* is the numerical value of an existing valid socket descriptor

### Properties

- `error` (number, read-only, v3.11, also `last_error`): Error status for the last socket operation that failed
- `error_str` (string, read-only, v3.18): Error description for the last socket operation that failed
- `is_connected` (boolean, read-only, v3.10): `true` if socket is in a connected state
- `is_writeable` (boolean, v3.11): `true` if socket can accept written data - Setting to false will shutdown the write end of the socket.
- `is_writable` (boolean, v3.12): Alias for is_writeable
- `data_waiting` (boolean, read-only, v3.10): `true` if data is waiting to be read from socket
- `nread` (number, read-only, v3.10): Number of bytes waiting to be read - TLS sockets will never return more than 1
- `debug` (number, v3.10): Enable debug logging
- `descriptor` (number, v3.10): Socket descriptor (advanced uses only)
- `nonblocking` (boolean, v3.10): Use non-blocking operation (default is `false`)
- `local_ip_address` (string, read-only, v3.10): Local IP address (string in dotted-decimal format)
- `local_port` (number, read-only, v3.10): Local TCP or UDP port number
- `remote_ip_address` (string, read-only, v3.10): Remote IP address (string in dotted-decimal format)
- `remote_port` (number, read-only, v3.10): Remote TCP or UDP port number
- `type` (number, read-only, v3.10): Socket type, `SOCK_STREAM` (TCP) or `SOCK_DGRAM` (UDP)
- `family` (number, read-only, v3.18): Socket protocol family, `PF_INET` (IPv4) or `PF_INET6` (IPv6)
- `network_byte_order` (boolean, v3.11): `true` if binary data is to be sent in Network Byte Order (big end first), default is `true`
- `ssl_session` (boolean, v3.16): Set to `true` to enable SSL as a client on the socket
- `ssl_server` (boolean, v3.16): Set to `true` to enable SSL as a server on the socket
- `tls_minver` (number, v3.20): Set to 100 to support TLS 1.0, 101 to support TLS 1.1 and 102 (default) for TLS 1.2, must be set before enabling TLS
- `tls_psk` (object, v3.20c): Set to an object with id: key pairs for TLS PSK auth, must be set before enabling TLS
- `tls_psk_id` (string, read-only, v3.20c): If TLS PSK is used, indicates which entry in *tls_psk* was used by the remote
- `tls_nameverify` (boolean, v3.21b): Enables/Disables TLS server name verification, must be set before enabling TLS
- `tls_certverify` (boolean, v3.21b): Enables/Disables TLS certificate verification, must be set before enabling TLS
- `tls_client_auth` (boolean, v3.21b): Enables/Disables TLS client authentication, must be set before enabling TLS
- `tls_enhanced_certcheck` (boolean, v3.21b): Enables/Disables Enhanced check of TLS certificates
- `option_list` (array, read-only, v3.13b): Array of socket option names supported by the current platform

### Methods

#### `connectTLS(callback [,timeout=10])`

Returns `boolean`. Since v3.21b.

Negotiate outbound client TLS asynchronously on an owned connected plaintext socket. Calls callback with this set to the socket; ssl_session indicates success and tls_remote_cert exposes the peer certificate. The socket is unavailable until completion. close() cancels without invoking callback. Timeout is in seconds (5-300).

#### `acceptTLS(callback [,timeout=10])`

Returns `boolean`. Since v3.21b.

Negotiate inbound TLS asynchronously on an owned connected socket. Calls callback with this set to the socket; ssl_session indicates success. The socket is unavailable until completion. close() cancels the handshake. Timeout is in seconds (5-300).

#### `close()`

Returns `void`. Since v3.10.

Close the socket immediately for JavaScript. If connect(callback) is pending, native closure is deferred until the worker completes and its callback is suppressed.

#### `bind([port] [,ip_address])`

Returns `boolean`. Since v3.11.

Bind socket to a TCP or UDP *port* (number or service name), optionally specifying a network interface (via *ip_address*)

#### `connect(host, port [,timeout=10] [,callback])`

Returns `boolean`. Since v3.11.

Connect to a remote port (number or service name) on the specified host (IP address or host name), default *timeout* value is *10* (seconds).  Instead of a timeout, you can pass a *callback* which runs with this set to the Socket when the connection completes. A pending connection prevents another connect or descriptor replacement. close() suppresses the callback; native closure waits for worker completion, including during event teardown.

#### `listen()`

Returns `boolean`. Since v3.10.

Place socket in a state to listen for incoming connections (use before an accept)

#### `accept()`

Returns `object`. Since v3.10.

Accept an incoming connection, returns a new *Socket* object representing the new connection

#### `send(data)`

Returns `number`. Since v3.10. Also `write()`.

Send a string (AKA write).  Returns the number of bytes sent or undefined if an error occured.  Versions before 3.17 returned a bool true if all bytes were sent and false otherwise.

#### `sendline(data)`

Returns `boolean`. Since v3.17. Also `writeln()`.

Send a string (AKA write) with a carriage return line feed appended

#### `sendto(data, address, port)`

Returns `boolean`. Since v3.10.

Send data to a specific host (IP address or host name) and port (number or service name), for UDP sockets

#### `sendfile(path/filename)`

Returns `boolean`. Since v3.10.

Send an entire file over the socket

#### `sendBin(value [,bytes=4])`

Returns `boolean`. Since v3.11. Also `writeBin()`.

Send a binary integer over the socket, default number of bytes is 4 (32-bits)

#### `recv([maxlen=512] [,timeout_sec=120])`

Returns `string`. Since v3.10. Also `read()`.

Receive a string, default maxlen is 512 characters (AKA read)

#### `peek([maxlen=512])`

Returns `string`. Since v3.10.

Receive a string, default maxlen is 512 characters, leaves string in receive buffer (TLS sockets will never return more than one byte)

#### `recvline([maxlen=512] [,timeout=30])`

Returns `string`. Since v3.10. Also `readline()`, `readln()`.

Receive a line-feed terminated string, default maxlen is 512 characters, default timeout is 30 seconds (AKA readline and readln)

#### `recvfrom([bool binary=false] [,number maxlen=512] or [bool binary=true] [,number int_size=4])`

Returns `object`. Since v3.11.

Receive data (string or integer) from a socket (typically UDP)

returns object with *ip_address* and *port* of sender along with *data* properties

*binary* defaults to `false`, *maxlen* defaults to 512 chars, *int_size* defaults to 4 bytes (32-bits)

#### `recvBin([bytes=4])`

Returns `number`. Since v3.11. Also `readBin()`.

Receive a binary integer from the socket, default number of bytes is 4 (32-bits)

#### `getoption(option)`

Returns `number`. Since v3.10.

Get socket option value, option may be socket option name (see `sockopts` in `sockdefs.js`) or number

#### `setoption(option, value)`

Returns `boolean`. Since v3.10.

Set socket option value, option may be socket option name (see `sockopts` in `sockdefs.js`) or number

#### `ioctl(command [,argument=0])`

Returns `number`. Since v3.10.

Send socket IOCTL (advanced)

#### `poll([timeout=0] [,write=false])`

Returns `number`. Since v3.10.

Poll socket for read or write ability (default is *read*), default timeout value is 0.0 seconds (immediate timeout) returns -1 on error, 0 if the timeout passes without the event triggering, and 1 if the socket is ready

#### `on(string event, function callback)`

Returns `number`. Since v3.19.

Execute callback whenever socket is readable or writable, as specified by *event* (`'read'` or `'write'`).  Returns an id to be passed to `js.clearOn()`

#### `once(string event, function callback)`

Returns `number`. Since v3.19.

Execute callback next time socket is readable or writable, as specified by *event* (`'read'` or `'write'`).  Returns an id to be passed to `js.clearOnce()`

#### `clearOn(string event, id)`

Returns `number`. Since v3.19.

Remove callback installed by Socket.on() for *event* (`'read'` or `'write'`)

#### `clearOnce(string event, id)`

Returns `number`. Since v3.19.

Remove callback installed by Socket.once() for *event* (`'read'` or `'write'`)

## Socket (class)

### Properties

- `AF_INET` (number, read-only, v3.18)
- `AF_INET6` (number, read-only, v3.18)
- `IPPROTO_IP` (number, read-only, v3.20c)
- `PF_INET` (number, read-only, v3.18)
- `PF_INET6` (number, read-only, v3.18)
- `PF_UNSPEC` (number, read-only, v3.20c)
- `SOCK_DGRAM` (number, read-only, v3.20c)
- `SOCK_STREAM` (number, read-only, v3.20c)

## ConnectedSocket

Since v3.17.

Class used for outgoing TCP/IP socket communications

To create a new ConnectedSocket object: `load('sockdefs.js'); var s = new ConnectedSocket(`*`hostname`*`, `*`port`*`, {domain:`*`domain`*`, proto:`*`proto`*` ,type:`*`type`*`, protocol:`*`protocol`*`, timeout:`*`timeout`*`, bindport:`*`port`*`, bindaddrs:`*`bindaddrs`*`})`\
where *domain* (optional) = `PF_UNSPEC` (default) for IPv4 or IPv6, `PF_INET` for IPv4, or `PF_INET6` for IPv6\
*proto* (optional) = `IPPROTO_IP` (default)\
*type* (optional) = `SOCK_STREAM` for TCP (default) or `SOCK_DGRAM` for UDP\
*protocol* (optional) = the name of the protocol or service the socket is to be used for\
*timeout* (optional) = 10 (default) the number of seconds to wait for each connect() call to complete.\
*bindport* (optional) = the name or number of the source port to bind to\
*bindaddrs* (optional) = the name or number of the source addresses to bind to.  The first of each IPv4 or IPv6 type is used for that family.

## ListeningSocket

Since v3.17.

Class used for incoming TCP/IP socket communications

To create a new ListeningSocket object: `load('sockdefs.js'); var s = new ListeningSocket(`*`interface`*`, `*`port`*` ,`*`protocol`*`, {domain:`*`domain`*`, type:`*`type`*`, proto:`*`proto`*`, retry_count:`*`retry_count`*`, retry_delay:`*`retry_delay`*`})`\
where *interface* = A array or strings or a single string of hostnames or address optionally including a :port suffix\
*port* = a port to use when the interface doesn't specify one\
*protocol* = protocol name, used for socket options and logging.\
*domain* (optional) = `PF_UNSPEC` (default) for IPv4 or IPv6, `AF_INET` for IPv4, or `AF_INET6` for IPv6\
*proto* (optional) = `IPPROTO_IP` (default)\
*type* (optional) = `SOCK_STREAM` for TCP (default) or `SOCK_DGRAM` for UDP\
*retry_count* (optional) = `0` (default) number of times to retry binding\
and *retry_delay* (optional) = `15` (default) seconds to wait before a retry

## MQTT

Since v3.20.

Class used for MQTT communications

To create a new MQTT object: `var mqtt = new MQTT([`*`client_id`*`])`

### Properties

- `error` (number, read-only, v3.20): Result (error value) of last MQTT library function call
- `error_str` (string, read-only, v3.20): Result description of last MQTT library function call
- `library` (string, read-only, v3.20): MQTT library name and version
- `broker_addr` (string, v3.20): IP address or hostname of MQTT broker to connect to, by default
- `broker_port` (number, v3.20): TCP port number of MQTT broker to connect to, by default
- `username` (string, v3.20): Username to use when authenticating with MQTT broker, by default
- `password` (string, v3.20): Password to use when authenticating with MQTT broker, by default
- `keepalive` (number, v3.20): Seconds of time to keep inactive connection alive
- `protocol_version` (number, v3.20): Protocol version number (3 = 3.1.0, 4 = 3.1.1, 5 = 5.0)
- `publish_qos` (number, v3.20): Quality Of Service (QOS) value to use when publishing, by default
- `subscribe_qos` (number, v3.20): Quality Of Service (QOS) value to use when subscribing, by default
- `tls_mode` (number, v3.20): TLS (encryption) mode
- `tls_ca_cert` (string, v3.20): TLS Certificate Authority (CA) certificate (file path)
- `tls_client_cert` (string, v3.20): TLS Client certificate (file path)
- `tls_private_key` (string, v3.20): Private key file
- `tls_key_password` (string, v3.20): Private key file password
- `tls_psk` (string, v3.20): TLS Pre-Shared-Key
- `tls_psk_identity` (string, v3.20): TLS PSK Identity
- `data_waiting` (boolean, read-only, v3.20): *true* if messages are waiting to be read
- `read_level` (number, read-only, v3.20): Number of messages waiting to be read

### Methods

#### `connect([string broker_address] [,number broker_port] [,string username] [,string password])`

Returns `boolean`. Since v3.20.

Connect to an MQTT broker, by default (i.e. no arguments provided), the broker configured in SCFG->Networks->MQTT or the broker represented by the `broker_addr` and `broker_port` properties

#### `disconnect()`

Returns `void`. Since v3.20.

Close an open connection to the MQTT broker

#### `publish([bool retain=false] [,number qos] topic, data)`

Returns `boolean`. Since v3.20.

Publish a string to specified topic

#### `subscribe([number qos] topic)`

Returns `boolean`. Since v3.20.

Subscribe to specified topic at (optional) QOS level

#### `read([number timeout=0] [,bool verbose=false])`

Returns `string`. Since v3.20.

Read next message, optionally waiting for *timeout* milliseconds, returns an object instead of a string when *verbose* is `true`. Returns `false` when no message is available.

## SQLite

Since v3.22.

SQLite database connection. Use prepare()+bind() (or query()/run() with a params arg) to pass values into SQL safely; never concatenate values into SQL strings.

To open a database: `var db = new SQLite(`*`path`*` [, `*`mode`*`])`. Mode is "r", "rw", or "rwc" (default).

### Properties

- `path` (string, read-only, v3.22): Path passed to the constructor (":memory:" for an in-memory database)
- `last_insert_id` (number, read-only, v3.22): Row ID of the most recent successful INSERT into a rowid table
- `changes` (number, read-only, v3.22): Number of rows changed by the most recent INSERT/UPDATE/DELETE
- `total_changes` (number, read-only, v3.22): Total number of rows changed by all INSERT/UPDATE/DELETE since the connection was opened
- `error_code` (number, read-only, v3.22): Extended SQLite result code from the most recent failed call (SQLite.OK on success). Compare against the SQLite.\* constants directly; the primary code is the low byte (`(db.error_code & 0xFF) === SQLite.CONSTRAINT`)
- `error_message` (string, read-only, v3.22): Human-readable message for the most recent error
- `in_transaction` (boolean, read-only, v3.22): true while inside a BEGIN ... COMMIT/ROLLBACK
- `busy_timeout` (number, v3.22): Maximum milliseconds to wait for a locked database before failing with SQLITE_BUSY (defaults to 5000)

### Methods

#### `prepare(sql)`

Returns `object`. Since v3.22.

Prepare an SQL statement. Returns a SQLiteStatement.

#### `exec(sql)`

Returns `number`. Since v3.22.

Execute one or more SQL statements that take no parameters. For values, use prepare()+bind() or query()/run() instead.

#### `query(sql [,params])`

Returns `array`. Since v3.22.

One-shot SELECT: prepare, bind params, step all rows, return array of row objects. If sql has placeholders, params is required.

#### `run(sql [,params])`

Returns `number`. Since v3.22.

One-shot write: prepare, bind params, step to completion, return changes. If sql has placeholders, params is required.

#### `transaction(function)`

Returns `undefined`. Since v3.22.

Run the given function inside a BEGIN IMMEDIATE / COMMIT pair. If the function returns normally, COMMIT is issued and the function's return value is the return value of transaction(). If the function throws, ROLLBACK is issued and the exception propagates out.

#### `close()`

Returns `void`. Since v3.22.

Close the database connection.

#### `tables()`

Returns `array`. Since v3.22.

Return an array of user table names (excluding views and sqlite_\* internals).

#### `has_table(table)`

Returns `boolean`. Since v3.22.

Return true if a table with the given name exists.

#### `columns(table)`

Returns `array`. Since v3.22.

Return an array of column descriptors for a table. Each descriptor has cid (column index), name, type (declared type string), notnull (boolean), dflt_value (default expression or null), and pk (0 or the 1-based index in a compound primary key).

#### `backup(destPath)`

Returns `boolean`. Since v3.22.

Atomically copy the live database to a new file using SQLite's online backup API. Returns true on success; throws on error.

## SQLite.table

Since v3.22.

Table accessor: `db.table.`*`name`*`` resolves to a SQLiteTable on first access (case-insensitive). Tables that don't exist return `undefined`. Bracket form (`db.table["with-dash"]`) works for names that aren't valid JS identifiers. Schema is cached per connection for the lifetime of the database handle: DDL such as `ALTER TABLE`, `DROP TABLE`, or `CREATE TABLE` issued after first access is not reflected here, so scripts that need to see post-DDL schema changes must reopen the connection.

## SQLite (class)

### Properties

- `OK` (number, read-only, v3.22): Result code: success
- `ROW` (number, read-only, v3.22): Result code from step(): a row is available
- `DONE` (number, read-only, v3.22): Result code from step(): no more rows
- `BUSY` (number, read-only, v3.22): Result code: database is locked by another process (see busy_timeout)
- `LOCKED` (number, read-only, v3.22): Result code: database is locked by another connection in the same process
- `READONLY` (number, read-only, v3.22): Result code: attempt to write to a read-only database
- `CONSTRAINT` (number, read-only, v3.22): Primary result code: a constraint was violated (see CONSTRAINT_\* for specifics)
- `MISMATCH` (number, read-only, v3.22): Result code: data type mismatch
- `INTEGER` (number, read-only, v3.22): Storage class / column type code: INTEGER
- `FLOAT` (number, read-only, v3.22): Storage class / column type code: REAL (floating point)
- `TEXT` (number, read-only, v3.22): Storage class / column type code: TEXT
- `BLOB` (number, read-only, v3.22): Storage class / column type code: BLOB
- `NULL_TYPE` (number, read-only, v3.22): Storage class / column type code: NULL
- `CONSTRAINT_CHECK` (number, read-only, v3.22): Extended result code: CHECK constraint failed
- `CONSTRAINT_FOREIGNKEY` (number, read-only, v3.22): Extended result code: FOREIGN KEY constraint failed
- `CONSTRAINT_NOTNULL` (number, read-only, v3.22): Extended result code: NOT NULL constraint failed
- `CONSTRAINT_PRIMARYKEY` (number, read-only, v3.22): Extended result code: PRIMARY KEY constraint failed
- `CONSTRAINT_UNIQUE` (number, read-only, v3.22): Extended result code: UNIQUE constraint failed

### Methods

#### `errstr(code)`

Returns `string`. Since v3.22.

Return the English description of any SQLite result code (primary or extended). Useful when you have a code but no connection handle, or to render a code from db.error_code for logging.

#### `escape_like(string [,escape_char])`

Returns `string`. Since v3.22.

Escape the LIKE / GLOB metacharacters % and _ (and the escape char itself) so the result can be used as a literal fragment inside a LIKE or GLOB pattern. Pair with an ESCAPE clause in the SQL. **Use ONLY for LIKE/GLOB patterns**; regular bound parameters in =, INSERT VALUES, etc. need no escaping at all (binding already handles them). Misapplying this function will store literal backslashes in your data.

#### `set_log(function|null|undefined fn)`

Returns `undefined`. Since v3.22.

Install a handler for SQLite's process-global log stream. Pass a function to receive `fn(rc, msg)`; pass `null` to silence the log entirely; pass `undefined` (or no argument) to restore the default lprintf routing. Returns the previously installed handler so it can be saved and restored around an expected-error region. Custom JS callbacks fire only on the thread that installed them; messages raised from other threads (rare: WAL recovery, async checkpointing) are dropped — use the default lprintf path if you need to capture those.

## SQLiteStatement

Since v3.22.

Prepared SQL statement. Obtained from db.prepare(sql); not directly constructible. Bind parameters before stepping; never concatenate untrusted values into the SQL.

### Properties

- `sql` (string, read-only, v3.22): Original SQL text passed to prepare()
- `expanded_sql` (string, read-only, v3.22): SQL with bound parameter values interpolated (for logging/debugging only - do not feed back into prepare())
- `column_count` (number, read-only, v3.22): Number of result columns
- `column_names` (array, read-only, v3.22): Array of result column names
- `declared_types` (array, read-only, v3.22): Array of per-column declared types (verbatim from CREATE TABLE); null for computed/aggregate/literal columns
- `parameter_count` (number, read-only, v3.22): Number of placeholder parameters in the SQL
- `parameter_names` (array, read-only, v3.22): Array of parameter names (":foo", "@foo", etc.); null entries for anonymous ? placeholders
- `busy` (boolean, read-only, v3.22): true between step() returning a row and the next step()/reset()

### Methods

#### `bind(array|object values)`

Returns `object`. Since v3.22.

Bind parameters in one shot. With an array, element 0 binds to the first placeholder, element 1 to the second, etc. With an object, keys are matched against named placeholders (":foo", "@foo", "$foo"); a bare key like "foo" matches any of those. Object keys that don't correspond to any placeholder are silently ignored — so a SQLiteRecord.$toObject() snapshot, or any other object that carries more fields than the SQL references, can be passed directly. **Note:** bind() calls sqlite3_clear_bindings() first, so each call fully replaces the statement's binding state. Parameters not mentioned in the new array or object reset to NULL. To override a single slot without disturbing the others, use the typed binders (bindInt / bindText / etc.), which do not clear.

#### `bindInt(index, value)`

Returns `object`. Since v3.22.

Bind an integer (int64). *index* is either a 1-based integer position (per SQLite convention) or a string parameter name.

#### `bindReal(index, value)`

Returns `object`. Since v3.22.

Bind a double-precision float. *index* is either a 1-based integer position or a string parameter name.

#### `bindText(index, value)`

Returns `object`. Since v3.22.

Bind a text string. *index* is either a 1-based integer position or a string parameter name. Strings are passed through as narrow bytes (Synchronet convention); non-ASCII chars are stored as their low byte and round-trip within Synchronet but are not portable UTF-8.

#### `bindBlob(index, ArrayBuffer|TypedArray data)`

Returns `object`. Since v3.22.

Bind a binary blob. *index* is either a 1-based integer position or a string parameter name.

#### `bindNull(index)`

Returns `object`. Since v3.22.

Bind SQL NULL. *index* is either a 1-based integer position or a string parameter name.

#### `bindUtf8(index, string)`

Returns `object`. Since v3.22.

Bind a string as proper Unicode via UTF-16. *index* is either a 1-based integer position or a string parameter name. Stored as portable UTF-8 in the SQLite file. Pair with the .utf8 accessor on read.

#### `step()`

Returns `object`. Since v3.22.

Advance the statement. Returns a SQLiteRow on row available, null when done.

#### `reset()`

Returns `object`. Since v3.22.

Reset the statement so it can be re-executed. Does not clear bindings.

#### `clearBindings()`

Returns `object`. Since v3.22.

Clear all bound parameters.

#### `close()`

Returns `void`. Since v3.22.

Finalize the statement. Same as letting it be garbage-collected.

#### `finalize()`

Returns `void`. Since v3.22.

Alias for close().

#### `all()`

Returns `array`. Since v3.22.

Step through all rows, returning an array of plain row objects (snapshot copies).

#### `forEach(function callback)`

Returns `number`. Since v3.22.

Call function for each row, passing the row and its index as `callback(row, index)`. Returns the row count.

## SQLiteRow

Since v3.22.

One row of a result set. Access columns by zero-based index (`row[0]`) or by column name (`row["name"]` or `row.name`); both return a SQLiteValue. Each access creates a fresh SQLiteValue instance, so `row[0] !== row[0]`; assign to a local if you intend to reference the same Value object more than once. Static metadata properties use a $ prefix to avoid colliding with real column names. The Row is a live view of the statement's current row and is invalidated by the next step()/reset()/close(); SQLiteValue objects obtained from it are eager snapshots that survive.

### Properties

- `$length` (number, read-only, v3.22): Number of columns in the row
- `$column_names` (array, read-only, v3.22): Array of column names
- `$valid` (boolean, read-only, v3.22): false once the underlying statement has been step()ed past this row, reset, or closed

## SQLiteValue

Since v3.22.

A single column value from a result row. Eagerly snapshotted at row[col] time; outlives step()/reset()/close().

### Properties

- `type` (string, read-only, v3.22): Storage class name: "integer", "real", "text", "blob", or "null"
- `type_code` (number, read-only, v3.22): Storage class as SQLite type code (SQLite.INTEGER, .FLOAT, .TEXT, .BLOB, .NULL_TYPE)
- `integer` (number, read-only, v3.22): Value coerced to a JS Number (lossy for int64 values above 2^53)
- `real` (number, read-only, v3.22): Value coerced to a JS Number (double-precision float)
- `text` (string, read-only, v3.22): Value as a Synchronet narrow string (high byte of each jschar dropped on store)
- `utf8` (string, read-only, v3.22): Value as a proper Unicode string via UTF-16 round-trip (TEXT cells only; falls back to .toString for non-TEXT)
- `blob` (object, read-only, v3.22): Value as an ArrayBuffer (BLOB cells)
- `bytes` (number, read-only, v3.22): Byte length of TEXT or BLOB cells, 0 otherwise
- `value` (number, read-only, v3.22): Value as its natural JS primitive: Number for INTEGER/REAL, String for TEXT, ArrayBuffer for BLOB, null for NULL

### Methods

#### `toString()`

Returns `string`. Since v3.22. Also .

Return the column value as a Synchronet narrow string (same as .text). Called implicitly when the Value is coerced to string.

#### `valueOf()`

Returns `undefined`. Since v3.22. Also .

Return the column value as its natural primitive: Number for INTEGER/REAL, String for TEXT, null for NULL, the value object itself for BLOB. Called implicitly by ToPrimitive (arithmetic, equality, etc.).

## SQLiteTable

Since v3.22.

Table-scoped accessor obtained via `db.table.`*`name`*``. Schema (columns, primary key, foreign keys) is loaded at first access and cached for the connection's lifetime. Use the methods below to construct, fetch, and query SQLiteRecord instances.

### Properties

- `name` (string, read-only, v3.22): Canonical table name as recorded in the schema
- `columns` (array, read-only, v3.22): Array of column descriptors: cid, name, type, notnull, dflt_value, pk (same shape as SQLite.columns())
- `pk` (array, read-only, v3.22): Array of primary-key column names, in PK position order (empty for a table with no PK)
- `foreign_keys` (array, read-only, v3.22): Array of foreign-key descriptors: { ncol, from_col[], to_table, to_col[] }. Composite FKs have ncol > 1

### Methods

#### `new_row()`

Returns `object`. Since v3.22.

Return a new SQLiteRecord for this table with each column's declared `DEFAULT` expression evaluated and stored on the record. Columns with no default are left undefined. The record is not yet persisted; call `r.$insert()` to write it. `CURRENT_TIMESTAMP` and similar are re-evaluated on every call.

#### `row(pk [,pk2] [,...])`

Returns `object`. Since v3.22.

Load and return the SQLiteRecord whose primary key matches the given value(s), or `null` if no such row exists. Composite-PK tables expect one argument per PK column, in PK position order. Original PK values are captured so a subsequent `update()` or `remove()` finds the row correctly even if the script changes a PK column.

#### `select(where_sql [,params])`

Returns `array`. Since v3.22.

Return an array of SQLiteRecord rows matching the WHERE clause. `where_sql` is a string SQL fragment without the leading *WHERE* keyword, or `null` for all rows. If the fragment contains placeholders (`?`, `:name`, `@name`, `$name`), `params` is required (array for positional, object for named).

## SQLiteTable.columns

### Properties

- `cid` (number, v3.22): Column index (zero-based)
- `name` (string, v3.22): Column name
- `type` (string, v3.22): Declared type string (empty if the column has no declared type)
- `notnull` (boolean, v3.22): *true* if the column has a NOT NULL constraint
- `dflt_value` (object, v3.22): SQL text of the column's DEFAULT expression, or *null* if it has none
- `pk` (number, v3.22): 0 if the column is not part of the primary key, otherwise its 1-based position in the (possibly compound) primary key

## SQLiteRecord

Since v3.22.

A row of a specific table. Column values are read/written as properties (`r.email = "..."`); typos to non-existent column names throw on write so they surface at the call site. Created by `db.table.X.new_row()` (empty, defaults filled in), `db.table.X.row(pk)` (loaded from the database), or `db.table.X.select(...)` (array of records). The `$insert` / `$update` / `$remove` / `$toObject` methods are `$`-prefixed so they don't shadow any column with the same name. Pass a record directly to `stmt.bind()` or `db.run()` with named placeholders to use its values in a query.

### Methods

#### `$insert()`

Returns `object`. Since v3.22.

Insert the record's defined columns as a new row in its table. Undefined columns are omitted so SQLite applies the declared DEFAULT (use `null` if you want to write NULL explicitly). If the table has a single INTEGER PRIMARY KEY column and the script didn't set it, the auto-assigned rowid is back-filled onto the record. Returns the record itself for chaining.

#### `$update()`

Returns `number`. Since v3.22.

Write the record's defined columns back to the row identified by the original primary-key values captured at `row()`/`select()` time (so changing a PK column is a valid rename). Throws if the table has no PK, or if the record was created with `new_row()` and never $insert()ed. Returns the number of rows actually modified.

#### `$remove()`

Returns `number`. Since v3.22.

Delete the row identified by the original primary-key values. Same preconditions as $update(). Returns the number of rows deleted (0 if the row had already been removed by another process).

#### `$toObject()`

Returns `object`. Since v3.22.

Return a plain JS object with the record's defined column values. Suitable for binding into other queries via bind() and for external serialization. Undefined columns are omitted.

## COM

Since v3.15b.

Class used for serial port communications

To create a new COM object: `var c = new COM(`*`device`*`)`\
where *device* = `COMx` (e.g. COM1) for Win32 or `/dev/ttyXY` for \*nix (e.g. /dev/ttyu0)

### Properties

- `error` (number, read-only, v3.15, also `last_error`): Error status for the last COM operation that failed
- `is_open` (boolean, read-only, v3.15): `true` if port is in a connected state
- `debug` (boolean, v3.15): Enable debug logging
- `descriptor` (number, v3.15): COM handle (advanced uses only)
- `network_byte_order` (boolean, v3.15): `true` if binary data is to be sent in Network Byte Order (big end first), default is `true`
- `baud_rate` (number, v3.15): COM port Baud rate
- `device` (string, read-only, v3.15): Device name
- `dtr` (boolean, v3.15): Data Terminal Ready
- `cts` (boolean, read-only, v3.15): Clear To Send
- `dsr` (boolean, read-only, v3.15): Data Set Ready
- `ring` (boolean, read-only, v3.15): Ring Indicator
- `dcd` (boolean, read-only, v3.15): Data Carrier Detect

### Methods

#### `close()`

Returns `void`. Since v3.15.

Close the port immediately

#### `open()`

Returns `boolean`. Since v3.15.

Connect to a COM port

#### `send(data)`

Returns `boolean`. Since v3.15. Also `write()`.

Send a string (AKA write)

#### `sendfile(path/filename)`

Returns `boolean`. Since v3.15.

Send an entire file over the port

#### `sendBin(value [,bytes=4])`

Returns `boolean`. Since v3.15. Also `writeBin()`.

Send a binary integer over the port, default number of bytes is 4 (32-bits)

#### `recv([maxlen=512] [,timeout=30])`

Returns `string`. Since v3.15. Also `read()`.

Receive a string, default maxlen is 512 characters, default timeout is 30 seconds (AKA read)

#### `recvline([maxlen=512] [,timeout=30.0])`

Returns `string`. Since v3.15. Also `readline()`, `readln()`.

Receive a line-feed terminated string, default maxlen is 512 characters, default timeout is 30 seconds (AKA readline and readln)

#### `recvBin([bytes=4] [,timeout=30])`

Returns `number`. Since v3.15. Also `readBin()`.

Receive a binary integer from the port, default number of bytes is 4 (32-bits), default timeout is 30 seconds

## conio

Since v3.15.

Console Input/Output Object (DOS conio library functionality for jsexec)

### Properties

- `wscroll` (boolean, v3.15): Allows windows to scroll
- `directvideo` (boolean, v3.15): Enables direct video writes (does nothing)
- `hold_update` (boolean, v3.15): Do not update the screen when characters are printed
- `puttext_can_move` (boolean, v3.15): Calling puttext() (and some other things implemented using it) can move the cursor position
- `mode` (number, read-only, v3.15): The current video mode
- `mouse` (boolean, read-only, v3.15): Mouse enabled (1) or disabled (0)
- `ESCDELAY` (number, v3.15): Delay in MS after getting an escape character before assuming it is not part of a sequence.  For curses and ANSI modes
- `textattr` (number, v3.15): Current text attribute
- `kbhit` (boolean, read-only, v3.15): True if a keystroke is pending
- `wherex` (number, v3.15): Current x position on the screen
- `wherey` (number, v3.15): Current y position on the screen
- `textmode` (number, v3.15): Current text mode
- `winleft` (number, read-only, v3.15): Left column of current window
- `wintop` (number, read-only, v3.15): Top row of current window
- `winright` (number, read-only, v3.15): Right column of current window
- `winbottom` (number, read-only, v3.15): Bottom row of current window
- `screenwidth` (number, read-only, v3.15): Width of the screen
- `screenheight` (number, read-only, v3.15): Height of the screen
- `normattr` (number, read-only, v3.15): Attribute considered "normal"
- `textbackground` (number, v3.15): Background colour
- `textcolor` (number, v3.15): Foreground colour
- `clipboard` (string, v3.15): Text in the clipboard
- `lowvideo` (boolean, v3.15): Current attribute is low intensity
- `highvideo` (boolean, v3.15): Current attribute is high intensity

### Methods

#### `init([mode])`

Returns `boolean`. Since v3.15.

Initialize the conio library and creates a window if needed.  Mode is a string with one of the following values:

|   |   |
|---|---|
| "AUTO" (default) | Automatically select the "best" output mode. |
| "ANSI" | Use ANSI escape sequences directly |
| "STDIO" | Use stdio, worst, but most compatible mode. |
| "X" | Use X11 output (\*nix only) |
| "CONIO" | Use the native conio library (Windows only) |
| "CONIO_FULLSCREEN" | Use the native conio library and request full-screen (full-screen does not work on all versions of Windows) (Windows only) |
| "CURSES" | Use the curses terminal library (\*nix only) |
| "CURSES_IBM" | Use the curses terminal library and write extended ASCII characters directly as-is, assuming the terminal is using CP437. (\*nix only) |
| "CURSES_ASCII" | Use the curses terminal library and write US-ASCII characters only. (\*nix only) |
| "SDL" | Use the SDL library for output. |
| "SDL_FULLSCREEN" | Use the SDL library for output (fullscreen). |

#### `suspend()`

Returns `void`. Since v3.15.

Suspend conio in CONIO or CURSES modes so the terminal can be used for other things.

#### `clreol()`

Returns `void`. Since v3.15.

Clear to end of line

#### `clrscr()`

Returns `void`. Since v3.15.

Clear the screen

#### `wscroll()`

Returns `void`. Since v3.15.

Scroll the currently defined window up by one line.

#### `delline()`

Returns `void`. Since v3.15.

Delete the current line and moves lines below up by one line.

#### `insline()`

Returns `void`. Since v3.15.

Insert a new blank line on the current line and scrolls lines below down to make room.

#### `normvideo()`

Returns `void`. Since v3.15.

Set the current attribute to "normal" (light grey on black)

#### `getch()`

Returns `number`. Since v3.15.

Wait for and returns a character from the user.  Extended keys are returned as two characters.

#### `getche()`

Returns `number`. Since v3.15.

Wait for a character from the user, then echos it.  Extended keys can not be returned and are lost.

#### `beep()`

Returns `void`. Since v3.15.

Beep.

#### `getfont(fnum)`

Returns `number`. Since v3.15.

Return the current font ID or -1 if fonts aren't supported.

#### `hidemouse()`

Returns `number`. Since v3.15.

Hide the mouse cursor.  Returns -1 if it cannot be hidden.

#### `showmouse()`

Returns `number`. Since v3.15.

Show the mouse cursor.  Returns -1 if it cannot be shown.

#### `setcursortype(type)`

Returns `void`. Since v3.15.

Set the cursor type.  Legal values:

|   |   |
|---|---|
| 0 | No cursor |
| 1 | Solid cursor (fills whole cell) |
| 2 | Normal cursor |

#### `gotoxy(x, y)`

Returns `void`. Since v3.15.

Move the cursor to the given x/y position.

#### `putch(charcode)`

Returns `number`. Since v3.15.

Put the character with the specified ASCII character on the screen and advances the cursor.  Returns the character code passed in.

#### `ungetch(charcode)`

Returns `number`. Since v3.15.

Push the specified charcode into the input buffer.  The next getch() call will get this character.

#### `loadfont(filename)`

Returns `void`. Since v3.15.

Load the filename as the current font.  Returns -1 on failure.

#### `settitle(title)`

Returns `void`. Since v3.15.

Set the window title if possible.

#### `setname(name)`

Returns `void`. Since v3.15.

Set the application name.  In some modes, this overwrites the window title.

#### `cputs(string)`

Returns `void`. Since v3.15.

Output string to the console.

#### `setfont(font [,force] [,fnum])`

Returns `number`. Since v3.15.

Set a current font to the specified font.  If force is set, will change video modes if the current one cannot use the specified font.  fnum selects which current font to change:

|   |   |
|---|---|
| 0 | Default font |
| 1 | Main font |
| 2 | First alternate font |
| 3 | Second alternate font |
| 4 | Third alternate font |

\
Returns -1 on failure

#### `getpass(prompt)`

Returns `string`. Since v3.15.

Prompt for a password, and waits for it to be entered.  Characters are not echoed to the screen.

#### `window(start_x, start_y, end_x, end_y)`

Returns `void`. Since v3.15.

Set the current window.

#### `cgets(max_len)`

Returns `void`. Since v3.15.

Input a string, echoing as it's typed, with the specified max_len (up to 255).

#### `movetext(start_x, start_y, end_x, end_y, dest_x, dest_y)`

Returns `void`. Since v3.15.

Copy the specified screen contents to dest_x/dest_y.

#### `puttext(start_x, start_y, end_x, end_y, bytes)`

Returns `boolean`. Since v3.15.

Put the contents of the bytes array onto the screen filling the specified rectange.  The array is a sequences if integers between 0 and 255 specifying first the ascii character code, then the attribute for that character.

#### `gettext(start_x, start_y, end_x, end_y)`

Returns `array`. Since v3.15.

Return an array containing the characters and attributes for the specified rectangle.

## CryptContext

Since v3.16b.

Class used for encryption/decryption

To create a new CryptContext object: `var c = new CryptContext(`*`algorithm`*`)`\
where *algorithm* is a property of CryptContext.ALGO

### Properties

- `algo` (number, v3.16): Algorithm constant (CryptContext.ALGO.XXX)
- `blocksize` (number, v3.16): Cipher block size in bytes
- `hashvalue` (string, v3.16): Output of hasing algorithms (ie: MD5, SHA1, etc)
- `iv` (string, v3.16): Cipher IV
- `ivsize` (number, v3.16): Cipher IV size in bytes
- `keying_algo` (number, v3.16): The keying algorithm used to derive the key
- `keying_iterations` (number, v3.16): The number of iterates used to derive the key
- `keying_salt` (string, v3.16): The salt value used to derive an encryption key from a key (Length must be between 8 and 64)
- `keysize` (number, v3.16): Key size in bytes
- `label` (string, v3.16): Key label
- `mode` (number, v3.16): Mode constant (CryptContext.MODE.XXX)
- `algo_name` (string, v3.16): Algorithm name
- `mode_name` (string, v3.16): Mode name

### Methods

#### `generate_key()`

Returns `void`. Since v3.16.

Generate a new key for the context.

#### `set_key(key_str)`

Returns `void`. Since v3.16.

Set the key for the context directly.

#### `derive_key(keying_data)`

Returns `void`. Since v3.16.

Derive the key from the keying data using keying_algo, keying_iterations, and keying_salt.

#### `encrypt(plaintext)`

Returns `string`. Since v3.16.

Encrypt the string and return as a new string.

#### `decrypt(ciphertext)`

Returns `string`. Since v3.16.

Decrypt the string and return as a new string.

#### `create_signature(sigContext)`

Returns `string`. Since v3.16.

Create a signature signed with the sigContext CryptContext object.

## CryptContext.ALGO

Since v3.18.

Associative array of crypto algorithm constants

### Properties

- `None` (number, read-only, v3.18): No encryption
- `DES` (number, read-only, v3.18): DES is a 64-bit block cipher with a 56-bit key. Note that this algorithm is no longer considered secure and should not be used. It is present in cryptlib only for compatibility with legacy applications.
  
  Although cryptlib uses 64-bit DES keys, only 56 bits of the key are actually used. The least significant bit in each byte is used as a parity bit (cryptlib will set the correct parity values for you, so you don't have to worry about this). You can treat the algorithm as having a 64-bit key, but bear in mind that only the high 7 bits of each byte are actually used as keying material.
  
  Loading a key will return a CRYPT_ERROR_PARAM3 error if the key is a weak key. cryptExportKey will export the correct parity-adjusted version of the key.
- `3DES` (number, read-only, v3.18): Triple DES is a 64-bit block cipher with a 112/168-bit key.
  
  Although cryptlib uses 128, or 192-bit DES keys (depending on whether two- or three-key triple DES is being used), only 112 or 168 bits of the key are actually used. The least significant bit in each byte is used as a parity bit (cryptlib will set the correct parity values for you, so you don't have to worry about this). You can treat the algorithm as having a 128 or 192-bit key, but bear in mind that only the high 7 bits of each byte are actually used as keying material.
  
  Loading a key will return a CRYPT_ERROR_PARAM3 error if the key is a weak key. cryptExportKey will export the correct parity-adjusted version of the key.
- `IDEA` (number, read-only, v3.18): IDEA is a 64-bit block cipher with a 128-bit key. IDEA was formerly covered by patents, but these have now all expired.
- `CAST` (number, read-only, v3.18): CAST-128 is a 64-bit block cipher with a 128-bit key
- `RC2` (number, read-only, v3.18): RC2 (disabled by default, used for PKCS #12)
- `RC4` (number, read-only, v3.18): RC4 is an 8-bit stream cipher with a key of up to 1024 bits. Some weaknesses have been found in this algorithm, and it's proven to be extremely difficult to employ in a safe manner. For this reason it should not be used any more except for legacy application support, and is disabled by default.
  
  The term "RC4" is trademarked in the US. It may be necessary to refer to it as "an algorithm compatible with RC4" in products that use RC4 and are distributed in the US. Common practice is to refer to it as ArcFour.
- `AES` (number, read-only, v3.18): AES is a 128-bit block cipher with a 128-bit key.
- `ChaCha20` (number, read-only, v3.20): ChaCha20 is a 512-bit state stream cipher with a 128 or 256-bit key size.
- `DH` (number, read-only, v3.18): Diffie-Hellman is a key-agreement algorithm with a key size of up to 4096 bits.
  
  Diffie-Hellman was formerly covered by a patent in the US, this has now expired.
- `RSA` (number, read-only, v3.18): RSA is a public-key encryption/digital signature algorithm with a key size of up to 4096 bits.
  
  RSA was formerly covered by a patent in the US, this has now expired.
- `DSA` (number, read-only, v3.18): DSA is a digital signature algorithm with a key size of up to 1024 bits and has the cryptlib algorithm identifier CRYPT_ALGO_DSA.
  
  DSA is covered by US patent 5,231,668, with the patent held by the US government. This patent has been made available royalty-free to all users world-wide. The US Department of Commerce is not aware of any other patents that would be infringed by the DSA. US patent 4,995,082, "Method for identifying subscribers and for generating and verifying electronic signatures in a data exchange system" ("the Schnorr patent") relates to the DSA algorithm but only applies to a very restricted set of smart-card based applications and does not affect the DSA implementation in cryptlib.
- `ELGAMAL` (number, read-only, v3.18): Elgamal is a public-key encryption/digital signature algorithm with a key size of up to 4096 bits.
  
  Elgamal was formerly covered (indirectly) by a patent in the US, this has now expired.
- `ECDSA` (number, read-only, v3.18): ECDSA is a digital signature algorithm with a key size of up to 521 bits.
- `ECDH` (number, read-only, v3.18): ECDH is a key-agreement algorithm with a key size of up to 521 bits.
- `EDDSA` (number, read-only, v3.20): EDDSA is a digital signature scheme using a variant of Schnorr signature based on twisted Edwards curves.
- `X25519` (number, read-only, v3.20): X25519 is a digital signature scheme using one of the fastest curves in ECC, and is not covered by any known patents.
- `MD5` (number, read-only, v3.18): MD5 (only used for TLS 1.0/1.1)
- `SHA1` (number, read-only, v3.18): SHA1 is a message digest/hash algorithm with a digest/hash size of 160 bits. This algorithm has poor long-term security prospects and should be deprecated in favour of SHA-2.
- `SHA2` (number, read-only, v3.18): SHA2/SHA256 is a message digest/hash algorithm with a digest/hash size of 256 bits.
- `SHAng` (number, read-only, v3.18): Future SHA-nextgen standard
- `HMAC-SHA1` (number, read-only, v3.18): HMAC-SHA1 is a MAC algorithm with a key size of up to 1024 bits.
- `HMAC-SHA2` (number, read-only, v3.18): HMAC-SHA2 is a MAC algorithm with a key size of up to 1024 bits.
- `HMAC-SHAng` (number, read-only, v3.18): HMAC-future-SHA-nextgen
- `Poly1305` (number, read-only, v3.20): Poly1305 is a universal hash family designed for use in cryptography.

## CryptContext.MODE

Since v3.18.

Associative array of crypto mode constants

### Properties

- `None` (number, read-only, v3.18): No encryption mode
- `ECB` (number, read-only, v3.18): ECB
- `CBC` (number, read-only, v3.18): CBC
- `CFB` (number, read-only, v3.18): CFB
- `GCM` (number, read-only, v3.18): GCM

## CryptKeyset

Since v3.16b.

Class used for storing CryptContext keys

To create a new CryptKeyset object: `var c = new CryptKeyset(`*`filename`*` [ `*`opts = CryptKeyset.KEYOPT.NONE`*` ])`\
 where *filename* is the name of the file to create, and *opts* is a value from CryptKeyset.KEYOPT

### Methods

#### `add_private_key(CryptContext, password)`

Returns `void`. Since v3.16.

Add a private key to the keyset, encrypting it with <password>.

#### `add_public_key(CryptCert)`

Returns `void`. Since v3.16.

Add a public key (certificate) to the keyset.

#### `close()`

Returns `void`. Since v3.16.

Close the keyset.

#### `delete_key(label)`

Returns `void`. Since v3.16.

Delete the key with <label> from the keyset.

#### `get_private_key(label, password)`

Returns `object`. Since v3.16.

Return a CryptContext from the private key with <label> encrypted with <password>.

#### `get_public_key(label)`

Returns `object`. Since v3.16.

Return a CryptCert from the public key with <label>.

## CryptKeyset.KEYOPT

Since v3.18.

Associative array of keyset option constants

### Properties

- `NONE` (number, read-only, v3.18): No special access options (this option implies read/write access).
- `READONLY` (number, read-only, v3.18): Read-only keyset access. This option is automatically enabled by cryptlib for keyset types that have read-only restrictions enforced by the nature of the keyset, the operating system, or user access rights.
  
  Unless you specifically require write access to the keyset, you should use this option since it allows cryptlib to optimise its buffering and access strategies for the keyset.
- `CREATE` (number, read-only, v3.18): Create a new keyset. This option is only valid for writeable keyset types, which includes keysets implemented as databases and cryptlib key files.

## CryptCert

Since v3.16b.

Class used for Certificates

To create a new CryptCert object: `var c = new CryptCert(type | cert)`\
where *type* is a value from `CryptCert.TYPE` and *cert* is a DER encoded certificate string

### Properties

- `selfsigned` (number, v3.16)
- `immutable` (number, v3.16)
- `xyzzy` (number, v3.16)
- `certtype` (number, v3.16)
- `fingerprint_sha1` (string, v3.16)
- `fingerprint_sha2` (string, v3.16)
- `fingerprint_shang` (string, v3.16)
- `current_certificate` (number, v3.16)
- `trusted_usage` (number, v3.16)
- `trusted_implicit` (number, v3.16)
- `signaturelevel` (number, v3.16)
- `version` (number, v3.16)
- `serialnumber` (string, v3.16)
- `subjectpublickeyinfo` (string, v3.16)
- `certificate` (string, v3.16)
- `cacertificate` (string, v3.16)
- `issuername` (number, v3.16)
- `validfrom` (date, v3.16)
- `validto` (date, v3.16)
- `subjectname` (number, v3.16)
- `issueruniqueid` (string, v3.16)
- `subjectuniqueid` (string, v3.16)
- `certrequest` (string, v3.16)
- `thisupdate` (date, v3.16)
- `nextupdate` (date, v3.16)
- `revocationdate` (date, v3.16)
- `revocationstatus` (number, v3.16)
- `certstatus` (number, v3.16)
- `dn` (string, v3.16)
- `pkiuser_id` (string, v3.16)
- `pkiuser_issuepassword` (string, v3.16)
- `pkiuser_revpassword` (string, v3.16)
- `pkiuser_ra` (number, v3.16)
- `countryname` (string, v3.16)
- `stateorprovincename` (string, v3.16)
- `localityname` (string, v3.16)
- `organizationname` (string, v3.16)
- `organizationalunitname` (string, v3.16)
- `commonname` (string, v3.16)
- `othername_typeid` (string, v3.16)
- `othername_value` (string, v3.16)
- `rfc822name` (string, v3.16)
- `dnsname` (string, v3.16)
- `directoryname` (number, v3.16)
- `edipartyname_nameassigner` (string, v3.16)
- `edipartyname_partyname` (string, v3.16)
- `uniformresourceidentifier` (string, v3.16)
- `ipaddress` (string, v3.16)
- `registeredid` (string, v3.16)
- `challengepassword` (string, v3.16)
- `crlextreason` (number, v3.16)
- `keyfeatures` (number, v3.16)
- `authorityinfoaccess` (number, v3.16)
- `authorityinfo_rtcs` (number, v3.16)
- `authorityinfo_ocsp` (number, v3.16)
- `authorityinfo_caissuers` (number, v3.16)
- `authorityinfo_certstore` (number, v3.16)
- `authorityinfo_crls` (number, v3.16)
- `biometricinfo` (number, v3.16)
- `biometricinfo_type` (number, v3.16)
- `biometricinfo_hashalgo` (string, v3.16)
- `biometricinfo_hash` (string, v3.16)
- `biometricinfo_url` (string, v3.16)
- `qcstatement` (number, v3.16)
- `qcstatement_semantics` (string, v3.16)
- `qcstatement_registrationauthority` (number, v3.16)
- `ipaddressblocks` (number, v3.16)
- `ipaddressblocks_addressfamily` (string, v3.16)
- `ipaddressblocks_prefix` (string, v3.16)
- `ipaddressblocks_min` (string, v3.16)
- `ipaddressblocks_max` (string, v3.16)
- `autonomoussysids` (number, v3.16)
- `autonomoussysids_asnum_id` (number, v3.16)
- `autonomoussysids_asnum_min` (number, v3.16)
- `autonomoussysids_asnum_max` (number, v3.16)
- `ocsp_nonce` (string, v3.16)
- `ocsp_response` (number, v3.16)
- `ocsp_response_ocsp` (number, v3.16)
- `ocsp_nocheck` (number, v3.16)
- `ocsp_archivecutoff` (date, v3.16)
- `subjectinfoaccess` (number, v3.16)
- `subjectinfo_timestamping` (number, v3.16)
- `subjectinfo_carepository` (number, v3.16)
- `subjectinfo_signedobjectrepository` (number, v3.16)
- `subjectinfo_rpkimanifest` (number, v3.16)
- `subjectinfo_signedobject` (number, v3.16)
- `sigg_dateofcertgen` (date, v3.16)
- `sigg_procuration` (number, v3.16)
- `sigg_procure_country` (string, v3.16)
- `sigg_procure_typeofsubstitution` (string, v3.16)
- `sigg_procure_signingfor` (number, v3.16)
- `sigg_admissions` (number, v3.16)
- `sigg_admissions_authority` (number, v3.16)
- `sigg_admissions_namingauthid` (string, v3.16)
- `sigg_admissions_namingauthurl` (string, v3.16)
- `sigg_admissions_namingauthtext` (string, v3.16)
- `sigg_admissions_professionitem` (string, v3.16)
- `sigg_admissions_professionoid` (string, v3.16)
- `sigg_admissions_registrationnumber` (string, v3.16)
- `sigg_monetarylimit` (number, v3.16)
- `sigg_monetary_currency` (string, v3.16)
- `sigg_monetary_amount` (number, v3.16)
- `sigg_monetary_exponent` (number, v3.16)
- `sigg_declarationofmajority` (number, v3.16)
- `sigg_declarationofmajority_country` (string, v3.16)
- `sigg_restriction` (string, v3.16)
- `sigg_certhash` (string, v3.16)
- `sigg_additionalinformation` (string, v3.16)
- `strongextranet` (number, v3.16)
- `strongextranet_zone` (number, v3.16)
- `strongextranet_id` (string, v3.16)
- `subjectdirectoryattributes` (number, v3.16)
- `subjectdir_type` (string, v3.16)
- `subjectdir_values` (string, v3.16)
- `subjectkeyidentifier` (string, v3.16)
- `keyusage` (number, v3.16)
- `privatekeyusageperiod` (number, v3.16)
- `privatekey_notbefore` (date, v3.16)
- `privatekey_notafter` (date, v3.16)
- `subjectaltname` (number, v3.16)
- `issueraltname` (number, v3.16)
- `basicconstraints` (number, v3.16)
- `ca` (number, v3.16)
- `pathlenconstraint` (number, v3.16)
- `crlnumber` (number, v3.16)
- `crlreason` (number, v3.16)
- `holdinstructioncode` (number, v3.16)
- `invaliditydate` (date, v3.16)
- `deltacrlindicator` (number, v3.16)
- `issuingdistributionpoint` (number, v3.16)
- `issuingdist_fullname` (number, v3.16)
- `issuingdist_usercertsonly` (number, v3.16)
- `issuingdist_cacertsonly` (number, v3.16)
- `issuingdist_somereasonsonly` (number, v3.16)
- `issuingdist_indirectcrl` (number, v3.16)
- `certificateissuer` (string, v3.16)
- `nameconstraints` (number, v3.16)
- `permittedsubtrees` (number, v3.16)
- `excludedsubtrees` (number, v3.16)
- `crldistributionpoint` (number, v3.16)
- `crldist_fullname` (number, v3.16)
- `crldist_reasons` (number, v3.16)
- `crldist_crlissuer` (number, v3.16)
- `certificatepolicies` (number, v3.16)
- `certpolicyid` (string, v3.16)
- `certpolicy_cpsuri` (string, v3.16)
- `certpolicy_organization` (string, v3.16)
- `certpolicy_noticenumbers` (number, v3.16)
- `certpolicy_explicittext` (string, v3.16)
- `policymappings` (number, v3.16)
- `issuerdomainpolicy` (string, v3.16)
- `subjectdomainpolicy` (string, v3.16)
- `authoritykeyidentifier` (number, v3.16)
- `authority_keyidentifier` (string, v3.16)
- `authority_certissuer` (number, v3.16)
- `authority_certserialnumber` (string, v3.16)
- `policyconstraints` (number, v3.16)
- `requireexplicitpolicy` (number, v3.16)
- `inhibitpolicymapping` (number, v3.16)
- `extkeyusage` (number, v3.16)
- `extkey_ms_individualcodesigning` (number, v3.16)
- `extkey_ms_commercialcodesigning` (number, v3.16)
- `extkey_ms_certtrustlistsigning` (number, v3.16)
- `extkey_ms_timestampsigning` (number, v3.16)
- `extkey_ms_servergatedcrypto` (number, v3.16)
- `extkey_ms_encryptedfilesystem` (number, v3.16)
- `extkey_serverauth` (number, v3.16)
- `extkey_clientauth` (number, v3.16)
- `extkey_codesigning` (number, v3.16)
- `extkey_emailprotection` (number, v3.16)
- `extkey_ipsecendsystem` (number, v3.16)
- `extkey_ipsectunnel` (number, v3.16)
- `extkey_ipsecuser` (number, v3.16)
- `extkey_timestamping` (number, v3.16)
- `extkey_ocspsigning` (number, v3.16)
- `extkey_directoryservice` (number, v3.16)
- `extkey_anykeyusage` (number, v3.16)
- `extkey_ns_servergatedcrypto` (number, v3.16)
- `extkey_vs_servergatedcrypto_ca` (number, v3.16)
- `crlstreamidentifier` (number, v3.16)
- `freshestcrl` (number, v3.16)
- `freshestcrl_fullname` (number, v3.16)
- `freshestcrl_reasons` (number, v3.16)
- `freshestcrl_crlissuer` (number, v3.16)
- `orderedlist` (number, v3.16)
- `baseupdatetime` (date, v3.16)
- `deltainfo` (number, v3.16)
- `deltainfo_location` (number, v3.16)
- `deltainfo_nextdelta` (date, v3.16)
- `inhibitanypolicy` (number, v3.16)
- `toberevoked` (number, v3.16)
- `toberevoked_certissuer` (number, v3.16)
- `toberevoked_reasoncode` (number, v3.16)
- `toberevoked_revocationtime` (date, v3.16)
- `toberevoked_certserialnumber` (string, v3.16)
- `revokedgroups` (number, v3.16)
- `revokedgroups_certissuer` (number, v3.16)
- `revokedgroups_reasoncode` (number, v3.16)
- `revokedgroups_invaliditydate` (date, v3.16)
- `revokedgroups_startingnumber` (string, v3.16)
- `revokedgroups_endingnumber` (string, v3.16)
- `expiredcertsoncrl` (date, v3.16)
- `aaissuingdistributionpoint` (number, v3.16)
- `aaissuingdist_fullname` (number, v3.16)
- `aaissuingdist_somereasonsonly` (number, v3.16)
- `aaissuingdist_indirectcrl` (number, v3.16)
- `aaissuingdist_userattrcerts` (number, v3.16)
- `aaissuingdist_aacerts` (number, v3.16)
- `aaissuingdist_soacerts` (number, v3.16)
- `ns_certtype` (number, v3.16)
- `ns_baseurl` (string, v3.16)
- `ns_revocationurl` (string, v3.16)
- `ns_carevocationurl` (string, v3.16)
- `ns_certrenewalurl` (string, v3.16)
- `ns_capolicyurl` (string, v3.16)
- `ns_sslservername` (string, v3.16)
- `ns_comment` (string, v3.16)
- `set_hashedrootkey` (number, v3.16)
- `set_rootkeythumbprint` (string, v3.16)
- `set_certificatetype` (number, v3.16)
- `set_merchantdata` (number, v3.16)
- `set_merid` (string, v3.16)
- `set_meracquirerbin` (string, v3.16)
- `set_merchantlanguage` (string, v3.16)
- `set_merchantname` (string, v3.16)
- `set_merchantcity` (string, v3.16)
- `set_merchantstateprovince` (string, v3.16)
- `set_merchantpostalcode` (string, v3.16)
- `set_merchantcountryname` (string, v3.16)
- `set_mercountry` (number, v3.16)
- `set_merauthflag` (number, v3.16)
- `set_certcardrequired` (number, v3.16)
- `set_tunneling` (number, v3.16)
- `set_tunnelingflag` (number, v3.16)
- `set_tunnelingalgid` (string, v3.16)
- `cms_contenttype` (string, v3.16)
- `cms_messagedigest` (string, v3.16)
- `cms_signingtime` (date, v3.16)
- `cms_countersignature` (string, v3.16)
- `cms_signingdescription` (string, v3.16)
- `cms_smimecapabilities` (number, v3.16)
- `cms_smimecap_3des` (number, v3.16)
- `cms_smimecap_aes` (number, v3.16)
- `cms_smimecap_cast128` (number, v3.16)
- `cms_smimecap_shang` (number, v3.16)
- `cms_smimecap_sha2` (number, v3.16)
- `cms_smimecap_sha1` (number, v3.16)
- `cms_smimecap_hmac_shang` (number, v3.16)
- `cms_smimecap_hmac_sha2` (number, v3.16)
- `cms_smimecap_hmac_sha1` (number, v3.16)
- `cms_smimecap_authenc256` (number, v3.16)
- `cms_smimecap_authenc128` (number, v3.16)
- `cms_smimecap_rsa_shang` (number, v3.16)
- `cms_smimecap_rsa_sha2` (number, v3.16)
- `cms_smimecap_rsa_sha1` (number, v3.16)
- `cms_smimecap_dsa_sha1` (number, v3.16)
- `cms_smimecap_ecdsa_shang` (number, v3.16)
- `cms_smimecap_ecdsa_sha2` (number, v3.16)
- `cms_smimecap_ecdsa_sha1` (number, v3.16)
- `cms_smimecap_prefersigneddata` (number, v3.16)
- `cms_smimecap_cannotdecryptany` (number, v3.16)
- `cms_smimecap_preferbinaryinside` (number, v3.16)
- `cms_receiptrequest` (number, v3.16)
- `cms_receipt_contentidentifier` (string, v3.16)
- `cms_receipt_from` (number, v3.16)
- `cms_receipt_to` (number, v3.16)
- `cms_securitylabel` (number, v3.16)
- `cms_seclabel_policy` (string, v3.16)
- `cms_seclabel_classification` (number, v3.16)
- `cms_seclabel_privacymark` (string, v3.16)
- `cms_seclabel_cattype` (string, v3.16)
- `cms_seclabel_catvalue` (string, v3.16)
- `cms_mlexpansionhistory` (number, v3.16)
- `cms_mlexp_entityidentifier` (string, v3.16)
- `cms_mlexp_time` (date, v3.16)
- `cms_mlexp_none` (number, v3.16)
- `cms_mlexp_insteadof` (number, v3.16)
- `cms_mlexp_inadditionto` (number, v3.16)
- `cms_contenthints` (number, v3.16)
- `cms_contenthint_description` (string, v3.16)
- `cms_contenthint_type` (number, v3.16)
- `cms_equivalentlabel` (number, v3.16)
- `cms_eqvlabel_policy` (string, v3.16)
- `cms_eqvlabel_classification` (number, v3.16)
- `cms_eqvlabel_privacymark` (string, v3.16)
- `cms_eqvlabel_cattype` (string, v3.16)
- `cms_eqvlabel_catvalue` (string, v3.16)
- `cms_signingcertificate` (number, v3.16)
- `cms_signingcert_esscertid` (string, v3.16)
- `cms_signingcert_policies` (string, v3.16)
- `cms_signingcertificatev2` (number, v3.16)
- `cms_signingcertv2_esscertidv2` (string, v3.16)
- `cms_signingcertv2_policies` (string, v3.16)
- `cms_signaturepolicyid` (number, v3.16)
- `cms_sigpolicyid` (string, v3.16)
- `cms_sigpolicyhash` (string, v3.16)
- `cms_sigpolicy_cpsuri` (string, v3.16)
- `cms_sigpolicy_organization` (string, v3.16)
- `cms_sigpolicy_noticenumbers` (number, v3.16)
- `cms_sigpolicy_explicittext` (string, v3.16)
- `cms_sigtypeidentifier` (number, v3.16)
- `cms_sigtypeid_originatorsig` (number, v3.16)
- `cms_sigtypeid_domainsig` (number, v3.16)
- `cms_sigtypeid_additionalattributes` (number, v3.16)
- `cms_sigtypeid_reviewsig` (number, v3.16)
- `cms_nonce` (string, v3.16)
- `scep_messagetype` (string, v3.16)
- `scep_pkistatus` (string, v3.16)
- `scep_failinfo` (string, v3.16)
- `scep_sendernonce` (string, v3.16)
- `scep_recipientnonce` (string, v3.16)
- `scep_transactionid` (string, v3.16)
- `cms_spcagencyinfo` (number, v3.16)
- `cms_spcagencyurl` (string, v3.16)
- `cms_spcstatementtype` (number, v3.16)
- `cms_spcstmt_individualcodesigning` (number, v3.16)
- `cms_spcstmt_commercialcodesigning` (number, v3.16)
- `cms_spcopusinfo` (number, v3.16)
- `cms_spcopusinfo_name` (string, v3.16)
- `cms_spcopusinfo_url` (string, v3.16)

### Methods

#### `add_extension(oid, critical, extension)`

Returns `void`. Since v3.16.

Adds a DER encoded certificate extension.

#### `check()`

Returns `boolean`. Since v3.16.

Checks the certificate for validity.

#### `destroy()`

Returns `void`. Since v3.16.

Destroys the certificate.

#### `export_cert(format)`

Returns `string`. Since v3.16.

Exports the certificate in the format chosen from CryptCert.FORMAT.

#### `get_attribute(attr)`

Returns `void`. Since v3.16.

Gets the specified attribute as an integer

#### `get_attribute_string(attr)`

Returns `void`. Since v3.16.

Gets the specified attribute as a string

#### `get_attribute_time(attr)`

Returns `void`. Since v3.16.

Gets the specified attribute as a time

#### `set_attribute(attr, value)`

Returns `void`. Since v3.16.

Sets the specified attribute to the specified value

#### `set_attribute_string(attr, value)`

Returns `void`. Since v3.16.

Sets the specified attribute to the specified value

#### `set_attribute_time(attr, value)`

Returns `void`. Since v3.16.

Sets the specified attribute to the specified value

#### `sign(key)`

Returns `void`. Since v3.16.

Signs the certificate with the specified CryptContext

## CryptCert.CURSOR

Since v3.18.

Associative array of cursor constants

### Properties

- `FIRST` (number, read-only, v3.18): Move the cursor to the first group or attribute.
- `PREVIOUS` (number, read-only, v3.18): Move the cursor to the last group or attribute.
- `NEXT` (number, read-only, v3.18): Move the cursor to the next group or attribute.
- `LAST` (number, read-only, v3.18): Move the cursor to the previous group or attribute.
- `CURRENT_GROUP` (number, read-only, v3.21)
- `CURRENT` (number, read-only, v3.21)
- `CURRENT_INSTANCE` (number, read-only, v3.21)
- `CURRENT_CERTIFICATE` (number, read-only, v3.18)

## CryptCert.TYPE

Since v3.18.

Associative array of certificate type constants

### Properties

- `NONE` (number, read-only, v3.18): No certificate type
- `CERTIFICATE` (number, read-only, v3.18): Certificate.
- `ATTRIBUTE_CERT` (number, read-only, v3.18): Attribute certificate.
- `CERTCHAIN` (number, read-only, v3.18): PKCS #7 certificate chain.
- `CERTREQUEST` (number, read-only, v3.18): PKCS #10 certification request.
- `REQUEST_CERT` (number, read-only, v3.18): CRMF certificate request
- `REQUEST_REVOCATION` (number, read-only, v3.18): CRMF certificate revocation request
- `CRL` (number, read-only, v3.18): CRL
- `CMS_ATTRIBUTES` (number, read-only, v3.18): PKCS #7/CMS attributes.
- `RTCS_REQUEST` (number, read-only, v3.18): RTCS request
- `RTCS_RESPONSE` (number, read-only, v3.18): RTCS response
- `OCSP_REQUEST` (number, read-only, v3.18): OCSP request
- `OCSP_RESPONSE` (number, read-only, v3.18): OCSP response
- `PKIUSER` (number, read-only, v3.18): PKI user information.

## CryptCert.FORMAT

Since v3.18.

Associative array of certificate format constants

### Properties

- `NONE` (number, read-only, v3.18): No certificate format
- `CERTIFICATE` (number, read-only, v3.18): A certification request, certificate, or CRL in binary data format. The certificate object is encoded according to the ASN.1 distinguished encoding rules. This is the normal certificate encoding format.
- `CERTCHAIN` (number, read-only, v3.18): A certificate encoded as a PKCS #7 certificate chain.
- `TEXT_CERTIFICATE` (number, read-only, v3.18): As CERTIFICATE but with base64 armouring of the binary data.
- `TEXT_CERTCHAIN` (number, read-only, v3.18): As CERTCHAIN but with base64 armouring of the binary data.
- `XML_CERTIFICATE` (number, read-only, v3.18): XML wrapped cert
- `XML_CERTCHAIN` (number, read-only, v3.18): XML wrapped certchain

## CryptCert.ATTR

Since v3.18.

Associative array of certificate attribute constants

### Properties

- `SELFSIGNED` (number, read-only, v3.18)
- `IMMUTABLE` (number, read-only, v3.18)
- `XYZZY` (number, read-only, v3.18)
- `CERTTYPE` (number, read-only, v3.18)
- `FINGERPRINT_SHA1` (number, read-only, v3.18)
- `FINGERPRINT_SHA2` (number, read-only, v3.18)
- `FINGERPRINT_SHAng` (number, read-only, v3.18)
- `CURRENT_CERTIFICATE` (number, read-only, v3.18)
- `TRUSTED_USAGE` (number, read-only, v3.18)
- `TRUSTED_IMPLICIT` (number, read-only, v3.18)
- `SIGNATURELEVEL` (number, read-only, v3.18)
- `VERSION` (number, read-only, v3.18)
- `SERIALNUMBER` (number, read-only, v3.18)
- `SUBJECTPUBLICKEYINFO` (number, read-only, v3.18)
- `CERTIFICATE` (number, read-only, v3.18)
- `CACERTIFICATE` (number, read-only, v3.18)
- `ISSUERNAME` (number, read-only, v3.18)
- `VALIDFROM` (number, read-only, v3.18)
- `VALIDTO` (number, read-only, v3.18)
- `SUBJECTNAME` (number, read-only, v3.18)
- `ISSUERUNIQUEID` (number, read-only, v3.18)
- `SUBJECTUNIQUEID` (number, read-only, v3.18)
- `CERTREQUEST` (number, read-only, v3.18)
- `THISUPDATE` (number, read-only, v3.18)
- `NEXTUPDATE` (number, read-only, v3.18)
- `REVOCATIONDATE` (number, read-only, v3.18)
- `REVOCATIONSTATUS` (number, read-only, v3.18)
- `CERTSTATUS` (number, read-only, v3.18)
- `DN` (number, read-only, v3.18)
- `PKIUSER_ID` (number, read-only, v3.18)
- `PKIUSER_ISSUEPASSWORD` (number, read-only, v3.18)
- `PKIUSER_REVPASSWORD` (number, read-only, v3.18)
- `PKIUSER_RA` (number, read-only, v3.18)
- `COUNTRYNAME` (number, read-only, v3.18)
- `STATEORPROVINCENAME` (number, read-only, v3.18)
- `LOCALITYNAME` (number, read-only, v3.18)
- `ORGANIZATIONNAME` (number, read-only, v3.18)
- `ORGANIZATIONALUNITNAME` (number, read-only, v3.18)
- `COMMONNAME` (number, read-only, v3.18)
- `OTHERNAME_TYPEID` (number, read-only, v3.18)
- `OTHERNAME_VALUE` (number, read-only, v3.18)
- `RFC822NAME` (number, read-only, v3.18)
- `DNSNAME` (number, read-only, v3.18)
- `DIRECTORYNAME` (number, read-only, v3.18)
- `EDIPARTYNAME_NAMEASSIGNER` (number, read-only, v3.18)
- `EDIPARTYNAME_PARTYNAME` (number, read-only, v3.18)
- `UNIFORMRESOURCEIDENTIFIER` (number, read-only, v3.18)
- `IPADDRESS` (number, read-only, v3.18)
- `REGISTEREDID` (number, read-only, v3.18)
- `CHALLENGEPASSWORD` (number, read-only, v3.18)
- `CRLEXTREASON` (number, read-only, v3.18)
- `KEYFEATURES` (number, read-only, v3.18)
- `AUTHORITYINFOACCESS` (number, read-only, v3.18)
- `AUTHORITYINFO_RTCS` (number, read-only, v3.18)
- `AUTHORITYINFO_OCSP` (number, read-only, v3.18)
- `AUTHORITYINFO_CAISSUERS` (number, read-only, v3.18)
- `AUTHORITYINFO_CERTSTORE` (number, read-only, v3.18)
- `AUTHORITYINFO_CRLS` (number, read-only, v3.18)
- `BIOMETRICINFO` (number, read-only, v3.18)
- `BIOMETRICINFO_TYPE` (number, read-only, v3.18)
- `BIOMETRICINFO_HASHALGO` (number, read-only, v3.18)
- `BIOMETRICINFO_HASH` (number, read-only, v3.18)
- `BIOMETRICINFO_URL` (number, read-only, v3.18)
- `QCSTATEMENT` (number, read-only, v3.18)
- `QCSTATEMENT_SEMANTICS` (number, read-only, v3.18)
- `QCSTATEMENT_REGISTRATIONAUTHORITY` (number, read-only, v3.18)
- `IPADDRESSBLOCKS` (number, read-only, v3.18)
- `IPADDRESSBLOCKS_ADDRESSFAMILY` (number, read-only, v3.18)
- `IPADDRESSBLOCKS_PREFIX` (number, read-only, v3.18)
- `IPADDRESSBLOCKS_MIN` (number, read-only, v3.18)
- `IPADDRESSBLOCKS_MAX` (number, read-only, v3.18)
- `AUTONOMOUSSYSIDS` (number, read-only, v3.18)
- `AUTONOMOUSSYSIDS_ASNUM_ID` (number, read-only, v3.18)
- `AUTONOMOUSSYSIDS_ASNUM_MIN` (number, read-only, v3.18)
- `AUTONOMOUSSYSIDS_ASNUM_MAX` (number, read-only, v3.18)
- `OCSP_NONCE` (number, read-only, v3.18)
- `OCSP_RESPONSE` (number, read-only, v3.18)
- `OCSP_RESPONSE_OCSP` (number, read-only, v3.18)
- `OCSP_NOCHECK` (number, read-only, v3.18)
- `OCSP_ARCHIVECUTOFF` (number, read-only, v3.18)
- `SUBJECTINFOACCESS` (number, read-only, v3.18)
- `SUBJECTINFO_TIMESTAMPING` (number, read-only, v3.18)
- `SUBJECTINFO_CAREPOSITORY` (number, read-only, v3.18)
- `SUBJECTINFO_SIGNEDOBJECTREPOSITORY` (number, read-only, v3.18)
- `SUBJECTINFO_RPKIMANIFEST` (number, read-only, v3.18)
- `SUBJECTINFO_SIGNEDOBJECT` (number, read-only, v3.18)
- `SIGG_DATEOFCERTGEN` (number, read-only, v3.18)
- `SIGG_PROCURATION` (number, read-only, v3.18)
- `SIGG_PROCURE_COUNTRY` (number, read-only, v3.18)
- `SIGG_PROCURE_TYPEOFSUBSTITUTION` (number, read-only, v3.18)
- `SIGG_PROCURE_SIGNINGFOR` (number, read-only, v3.18)
- `SIGG_ADMISSIONS` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_AUTHORITY` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_NAMINGAUTHID` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_NAMINGAUTHURL` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_NAMINGAUTHTEXT` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_PROFESSIONITEM` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_PROFESSIONOID` (number, read-only, v3.18)
- `SIGG_ADMISSIONS_REGISTRATIONNUMBER` (number, read-only, v3.18)
- `SIGG_MONETARYLIMIT` (number, read-only, v3.18)
- `SIGG_MONETARY_CURRENCY` (number, read-only, v3.18)
- `SIGG_MONETARY_AMOUNT` (number, read-only, v3.18)
- `SIGG_MONETARY_EXPONENT` (number, read-only, v3.18)
- `SIGG_DECLARATIONOFMAJORITY` (number, read-only, v3.18)
- `SIGG_DECLARATIONOFMAJORITY_COUNTRY` (number, read-only, v3.18)
- `SIGG_RESTRICTION` (number, read-only, v3.18)
- `SIGG_CERTHASH` (number, read-only, v3.18)
- `SIGG_ADDITIONALINFORMATION` (number, read-only, v3.18)
- `STRONGEXTRANET` (number, read-only, v3.18)
- `STRONGEXTRANET_ZONE` (number, read-only, v3.18)
- `STRONGEXTRANET_ID` (number, read-only, v3.18)
- `SUBJECTDIRECTORYATTRIBUTES` (number, read-only, v3.18)
- `SUBJECTDIR_TYPE` (number, read-only, v3.18)
- `SUBJECTDIR_VALUES` (number, read-only, v3.18)
- `SUBJECTKEYIDENTIFIER` (number, read-only, v3.18)
- `KEYUSAGE` (number, read-only, v3.18)
- `PRIVATEKEYUSAGEPERIOD` (number, read-only, v3.18)
- `PRIVATEKEY_NOTBEFORE` (number, read-only, v3.18)
- `PRIVATEKEY_NOTAFTER` (number, read-only, v3.18)
- `SUBJECTALTNAME` (number, read-only, v3.18)
- `ISSUERALTNAME` (number, read-only, v3.18)
- `BASICCONSTRAINTS` (number, read-only, v3.18)
- `CA` (number, read-only, v3.18)
- `PATHLENCONSTRAINT` (number, read-only, v3.18)
- `CRLNUMBER` (number, read-only, v3.18)
- `CRLREASON` (number, read-only, v3.18)
- `HOLDINSTRUCTIONCODE` (number, read-only, v3.18)
- `INVALIDITYDATE` (number, read-only, v3.18)
- `DELTACRLINDICATOR` (number, read-only, v3.18)
- `ISSUINGDISTRIBUTIONPOINT` (number, read-only, v3.18)
- `ISSUINGDIST_FULLNAME` (number, read-only, v3.18)
- `ISSUINGDIST_USERCERTSONLY` (number, read-only, v3.18)
- `ISSUINGDIST_CACERTSONLY` (number, read-only, v3.18)
- `ISSUINGDIST_SOMEREASONSONLY` (number, read-only, v3.18)
- `ISSUINGDIST_INDIRECTCRL` (number, read-only, v3.18)
- `CERTIFICATEISSUER` (number, read-only, v3.18)
- `NAMECONSTRAINTS` (number, read-only, v3.18)
- `PERMITTEDSUBTREES` (number, read-only, v3.18)
- `EXCLUDEDSUBTREES` (number, read-only, v3.18)
- `CRLDISTRIBUTIONPOINT` (number, read-only, v3.18)
- `CRLDIST_FULLNAME` (number, read-only, v3.18)
- `CRLDIST_REASONS` (number, read-only, v3.18)
- `CRLDIST_CRLISSUER` (number, read-only, v3.18)
- `CERTIFICATEPOLICIES` (number, read-only, v3.18)
- `CERTPOLICYID` (number, read-only, v3.18)
- `CERTPOLICY_CPSURI` (number, read-only, v3.18)
- `CERTPOLICY_ORGANIZATION` (number, read-only, v3.18)
- `CERTPOLICY_NOTICENUMBERS` (number, read-only, v3.18)
- `CERTPOLICY_EXPLICITTEXT` (number, read-only, v3.18)
- `POLICYMAPPINGS` (number, read-only, v3.18)
- `ISSUERDOMAINPOLICY` (number, read-only, v3.18)
- `SUBJECTDOMAINPOLICY` (number, read-only, v3.18)
- `AUTHORITYKEYIDENTIFIER` (number, read-only, v3.18)
- `AUTHORITY_KEYIDENTIFIER` (number, read-only, v3.18)
- `AUTHORITY_CERTISSUER` (number, read-only, v3.18)
- `AUTHORITY_CERTSERIALNUMBER` (number, read-only, v3.18)
- `POLICYCONSTRAINTS` (number, read-only, v3.18)
- `REQUIREEXPLICITPOLICY` (number, read-only, v3.18)
- `INHIBITPOLICYMAPPING` (number, read-only, v3.18)
- `EXTKEYUSAGE` (number, read-only, v3.18)
- `EXTKEY_MS_INDIVIDUALCODESIGNING` (number, read-only, v3.18)
- `EXTKEY_MS_COMMERCIALCODESIGNING` (number, read-only, v3.18)
- `EXTKEY_MS_CERTTRUSTLISTSIGNING` (number, read-only, v3.18)
- `EXTKEY_MS_TIMESTAMPSIGNING` (number, read-only, v3.18)
- `EXTKEY_MS_SERVERGATEDCRYPTO` (number, read-only, v3.18)
- `EXTKEY_MS_ENCRYPTEDFILESYSTEM` (number, read-only, v3.18)
- `EXTKEY_SERVERAUTH` (number, read-only, v3.18)
- `EXTKEY_CLIENTAUTH` (number, read-only, v3.18)
- `EXTKEY_CODESIGNING` (number, read-only, v3.18)
- `EXTKEY_EMAILPROTECTION` (number, read-only, v3.18)
- `EXTKEY_IPSECENDSYSTEM` (number, read-only, v3.18)
- `EXTKEY_IPSECTUNNEL` (number, read-only, v3.18)
- `EXTKEY_IPSECUSER` (number, read-only, v3.18)
- `EXTKEY_TIMESTAMPING` (number, read-only, v3.18)
- `EXTKEY_OCSPSIGNING` (number, read-only, v3.18)
- `EXTKEY_DIRECTORYSERVICE` (number, read-only, v3.18)
- `EXTKEY_ANYKEYUSAGE` (number, read-only, v3.18)
- `EXTKEY_NS_SERVERGATEDCRYPTO` (number, read-only, v3.18)
- `EXTKEY_VS_SERVERGATEDCRYPTO_CA` (number, read-only, v3.18)
- `CRLSTREAMIDENTIFIER` (number, read-only, v3.18)
- `FRESHESTCRL` (number, read-only, v3.18)
- `FRESHESTCRL_FULLNAME` (number, read-only, v3.18)
- `FRESHESTCRL_REASONS` (number, read-only, v3.18)
- `FRESHESTCRL_CRLISSUER` (number, read-only, v3.18)
- `ORDEREDLIST` (number, read-only, v3.18)
- `BASEUPDATETIME` (number, read-only, v3.18)
- `DELTAINFO` (number, read-only, v3.18)
- `DELTAINFO_LOCATION` (number, read-only, v3.18)
- `DELTAINFO_NEXTDELTA` (number, read-only, v3.18)
- `INHIBITANYPOLICY` (number, read-only, v3.18)
- `TOBEREVOKED` (number, read-only, v3.18)
- `TOBEREVOKED_CERTISSUER` (number, read-only, v3.18)
- `TOBEREVOKED_REASONCODE` (number, read-only, v3.18)
- `TOBEREVOKED_REVOCATIONTIME` (number, read-only, v3.18)
- `TOBEREVOKED_CERTSERIALNUMBER` (number, read-only, v3.18)
- `REVOKEDGROUPS` (number, read-only, v3.18)
- `REVOKEDGROUPS_CERTISSUER` (number, read-only, v3.18)
- `REVOKEDGROUPS_REASONCODE` (number, read-only, v3.18)
- `REVOKEDGROUPS_INVALIDITYDATE` (number, read-only, v3.18)
- `REVOKEDGROUPS_STARTINGNUMBER` (number, read-only, v3.18)
- `REVOKEDGROUPS_ENDINGNUMBER` (number, read-only, v3.18)
- `EXPIREDCERTSONCRL` (number, read-only, v3.18)
- `AAISSUINGDISTRIBUTIONPOINT` (number, read-only, v3.18)
- `AAISSUINGDIST_FULLNAME` (number, read-only, v3.18)
- `AAISSUINGDIST_SOMEREASONSONLY` (number, read-only, v3.18)
- `AAISSUINGDIST_INDIRECTCRL` (number, read-only, v3.18)
- `AAISSUINGDIST_USERATTRCERTS` (number, read-only, v3.18)
- `AAISSUINGDIST_AACERTS` (number, read-only, v3.18)
- `AAISSUINGDIST_SOACERTS` (number, read-only, v3.18)
- `NS_CERTTYPE` (number, read-only, v3.18)
- `NS_BASEURL` (number, read-only, v3.18)
- `NS_REVOCATIONURL` (number, read-only, v3.18)
- `NS_CAREVOCATIONURL` (number, read-only, v3.18)
- `NS_CERTRENEWALURL` (number, read-only, v3.18)
- `NS_CAPOLICYURL` (number, read-only, v3.18)
- `NS_SSLSERVERNAME` (number, read-only, v3.18)
- `NS_COMMENT` (number, read-only, v3.18)
- `SET_HASHEDROOTKEY` (number, read-only, v3.18)
- `SET_ROOTKEYTHUMBPRINT` (number, read-only, v3.18)
- `SET_CERTIFICATETYPE` (number, read-only, v3.18)
- `SET_MERCHANTDATA` (number, read-only, v3.18)
- `SET_MERID` (number, read-only, v3.18)
- `SET_MERACQUIRERBIN` (number, read-only, v3.18)
- `SET_MERCHANTLANGUAGE` (number, read-only, v3.18)
- `SET_MERCHANTNAME` (number, read-only, v3.18)
- `SET_MERCHANTCITY` (number, read-only, v3.18)
- `SET_MERCHANTSTATEPROVINCE` (number, read-only, v3.18)
- `SET_MERCHANTPOSTALCODE` (number, read-only, v3.18)
- `SET_MERCHANTCOUNTRYNAME` (number, read-only, v3.18)
- `SET_MERCOUNTRY` (number, read-only, v3.18)
- `SET_MERAUTHFLAG` (number, read-only, v3.18)
- `SET_CERTCARDREQUIRED` (number, read-only, v3.18)
- `SET_TUNNELING` (number, read-only, v3.18)
- `SET_TUNNELINGFLAG` (number, read-only, v3.18)
- `SET_TUNNELINGALGID` (number, read-only, v3.18)
- `CMS_CONTENTTYPE` (number, read-only, v3.18)
- `CMS_MESSAGEDIGEST` (number, read-only, v3.18)
- `CMS_SIGNINGTIME` (number, read-only, v3.18)
- `CMS_COUNTERSIGNATURE` (number, read-only, v3.18)
- `CMS_SIGNINGDESCRIPTION` (number, read-only, v3.18)
- `CMS_SMIMECAPABILITIES` (number, read-only, v3.18)
- `CMS_SMIMECAP_3DES` (number, read-only, v3.18)
- `CMS_SMIMECAP_AES` (number, read-only, v3.18)
- `CMS_SMIMECAP_CAST128` (number, read-only, v3.18)
- `CMS_SMIMECAP_SHAng` (number, read-only, v3.18)
- `CMS_SMIMECAP_SHA2` (number, read-only, v3.18)
- `CMS_SMIMECAP_SHA1` (number, read-only, v3.18)
- `CMS_SMIMECAP_HMAC_SHAng` (number, read-only, v3.18)
- `CMS_SMIMECAP_HMAC_SHA2` (number, read-only, v3.18)
- `CMS_SMIMECAP_HMAC_SHA1` (number, read-only, v3.18)
- `CMS_SMIMECAP_AUTHENC256` (number, read-only, v3.18)
- `CMS_SMIMECAP_AUTHENC128` (number, read-only, v3.18)
- `CMS_SMIMECAP_RSA_SHAng` (number, read-only, v3.18)
- `CMS_SMIMECAP_RSA_SHA2` (number, read-only, v3.18)
- `CMS_SMIMECAP_RSA_SHA1` (number, read-only, v3.18)
- `CMS_SMIMECAP_DSA_SHA1` (number, read-only, v3.18)
- `CMS_SMIMECAP_ECDSA_SHAng` (number, read-only, v3.18)
- `CMS_SMIMECAP_ECDSA_SHA2` (number, read-only, v3.18)
- `CMS_SMIMECAP_ECDSA_SHA1` (number, read-only, v3.18)
- `CMS_SMIMECAP_PREFERSIGNEDDATA` (number, read-only, v3.18)
- `CMS_SMIMECAP_CANNOTDECRYPTANY` (number, read-only, v3.18)
- `CMS_SMIMECAP_PREFERBINARYINSIDE` (number, read-only, v3.18)
- `CMS_RECEIPTREQUEST` (number, read-only, v3.18)
- `CMS_RECEIPT_CONTENTIDENTIFIER` (number, read-only, v3.18)
- `CMS_RECEIPT_FROM` (number, read-only, v3.18)
- `CMS_RECEIPT_TO` (number, read-only, v3.18)
- `CMS_SECURITYLABEL` (number, read-only, v3.18)
- `CMS_SECLABEL_POLICY` (number, read-only, v3.18)
- `CMS_SECLABEL_CLASSIFICATION` (number, read-only, v3.18)
- `CMS_SECLABEL_PRIVACYMARK` (number, read-only, v3.18)
- `CMS_SECLABEL_CATTYPE` (number, read-only, v3.18)
- `CMS_SECLABEL_CATVALUE` (number, read-only, v3.18)
- `CMS_MLEXPANSIONHISTORY` (number, read-only, v3.18)
- `CMS_MLEXP_ENTITYIDENTIFIER` (number, read-only, v3.18)
- `CMS_MLEXP_TIME` (number, read-only, v3.18)
- `CMS_MLEXP_NONE` (number, read-only, v3.18)
- `CMS_MLEXP_INSTEADOF` (number, read-only, v3.18)
- `CMS_MLEXP_INADDITIONTO` (number, read-only, v3.18)
- `CMS_CONTENTHINTS` (number, read-only, v3.18)
- `CMS_CONTENTHINT_DESCRIPTION` (number, read-only, v3.18)
- `CMS_CONTENTHINT_TYPE` (number, read-only, v3.18)
- `CMS_EQUIVALENTLABEL` (number, read-only, v3.18)
- `CMS_EQVLABEL_POLICY` (number, read-only, v3.18)
- `CMS_EQVLABEL_CLASSIFICATION` (number, read-only, v3.18)
- `CMS_EQVLABEL_PRIVACYMARK` (number, read-only, v3.18)
- `CMS_EQVLABEL_CATTYPE` (number, read-only, v3.18)
- `CMS_EQVLABEL_CATVALUE` (number, read-only, v3.18)
- `CMS_SIGNINGCERTIFICATE` (number, read-only, v3.18)
- `CMS_SIGNINGCERT_ESSCERTID` (number, read-only, v3.18)
- `CMS_SIGNINGCERT_POLICIES` (number, read-only, v3.18)
- `CMS_SIGNINGCERTIFICATEV2` (number, read-only, v3.18)
- `CMS_SIGNINGCERTV2_ESSCERTIDV2` (number, read-only, v3.18)
- `CMS_SIGNINGCERTV2_POLICIES` (number, read-only, v3.18)
- `CMS_SIGNATUREPOLICYID` (number, read-only, v3.18)
- `CMS_SIGPOLICYID` (number, read-only, v3.18)
- `CMS_SIGPOLICYHASH` (number, read-only, v3.18)
- `CMS_SIGPOLICY_CPSURI` (number, read-only, v3.18)
- `CMS_SIGPOLICY_ORGANIZATION` (number, read-only, v3.18)
- `CMS_SIGPOLICY_NOTICENUMBERS` (number, read-only, v3.18)
- `CMS_SIGPOLICY_EXPLICITTEXT` (number, read-only, v3.18)
- `CMS_SIGTYPEIDENTIFIER` (number, read-only, v3.18)
- `CMS_SIGTYPEID_ORIGINATORSIG` (number, read-only, v3.18)
- `CMS_SIGTYPEID_DOMAINSIG` (number, read-only, v3.18)
- `CMS_SIGTYPEID_ADDITIONALATTRIBUTES` (number, read-only, v3.18)
- `CMS_SIGTYPEID_REVIEWSIG` (number, read-only, v3.18)
- `CMS_NONCE` (number, read-only, v3.18)
- `SCEP_MESSAGETYPE` (number, read-only, v3.18)
- `SCEP_PKISTATUS` (number, read-only, v3.18)
- `SCEP_FAILINFO` (number, read-only, v3.18)
- `SCEP_SENDERNONCE` (number, read-only, v3.18)
- `SCEP_RECIPIENTNONCE` (number, read-only, v3.18)
- `SCEP_TRANSACTIONID` (number, read-only, v3.18)
- `CMS_SPCAGENCYINFO` (number, read-only, v3.18)
- `CMS_SPCAGENCYURL` (number, read-only, v3.18)
- `CMS_SPCSTATEMENTTYPE` (number, read-only, v3.18)
- `CMS_SPCSTMT_INDIVIDUALCODESIGNING` (number, read-only, v3.18)
- `CMS_SPCSTMT_COMMERCIALCODESIGNING` (number, read-only, v3.18)
- `CMS_SPCOPUSINFO` (number, read-only, v3.18)
- `CMS_SPCOPUSINFO_NAME` (number, read-only, v3.18)
- `CMS_SPCOPUSINFO_URL` (number, read-only, v3.18)

## uifc

Since v3.14.

User InterFaCe object - Text User Interface (TUI) menu system for JSexec

### Properties

- `initialized` (boolean, read-only, v3.14): UIFC library has been successfully initialized
- `mode` (number, v3.14): Current mode flags (see `uifcdefs.js`)
- `changes` (boolean, v3.14): A change has occurred in an input call.  You are expected to set this to false before calling the input if you care about it.
- `save_num` (number, v3.14): Save buffer depth (advanced)
- `screen_length` (number, v3.14): Current screen length
- `screen_width` (number, v3.14): Current screen width
- `list_height` (number, v3.14): When `WIN_FIXEDHEIGHT` mode flag is set, specifies the height used by a list method
- `esc_delay` (number, v3.14): Delay before a single ESC char is parsed and assumed to not be an ANSI sequence (advanced)
- `help_text` (string, v3.14): Text that will be displayed when F1 or '?' keys are pressed
- `background_color` (number, v3.14): Background colour
- `frame_color` (number, v3.14): Frame colour
- `text_color` (number, v3.14): Text colour
- `inverse_color` (number, v3.14): Inverse colour
- `lightbar_color` (number, v3.14): Lightbar colour

### Methods

#### `init(string title [,string interface_mode])`

Returns `boolean`. Since v3.14.

Initialize the UIFC library with the specified application/script title (e.g. name and maybe version).\
`interface_mode` is a string representing the desired console mode, one of 'STDIO', 'AUTO', 'X', 'CURSES', 'ANSI', 'CONIO', or 'SDL' (see `conio.init()` for details).\
Return `true` upon successful UIFC library initialization, `false` upon error.

#### `bail()`

Returns `void`. Since v3.14.

Uninitialize the UIFC library

#### `msg(string text)`

Returns `void`. Since v3.14.

Print a short text message and wait for user acknowledgment

#### `pop([string text])`

Returns `void`. Since v3.14.

Pop-up (or down) a short text message. Pop-down by passing no *text* argument.

#### `input([number mode] [,number left] [,number top] [,string prompt] [,string default] [,number maxlen] [,number k_mode])`

Returns `string`. Since v3.14.

Prompt for a string input.\
`mode` is an optional combination of `WIN_` mode flags from `uifcdefs.js`.\
`left` and `top` are optional window offsets to display the input dialog box.\
`prompt` is an optional text string to display as part of the string input dialog box.\
`default` is an optional original text string that the user can edit (requires the `K_EDIT k_mode` flag).\
`maxlen` is an optional maximum input string length (default is 40 characters).\
`k_mode` is an optional combination of `K_` mode flags from either `sbbsdefs.js` or `uifcdefs.js`.

Return the new/edited string or `undefined` if editing was aborted (e.g. via ESC key press).

#### `list([number mode] string title, array options [,uifc.list.CTX ctx])`

Returns `number`. Since v3.14.

Select from a list of displayed options.\
`title` is the brief description of the list (menu) to be displayed in the list heading.\
`options` is an array of items (typically strings) that comprise the displayed list.\
The `CTX` (context) object can be created using `new uifc.list.CTX` and if the same object is passed in successive calls, allows `WIN_SAV` to work correctly.\
The context object has the following properties (*numbers*):\
`cur, bar, left, top, width`

Return `-1` if list is aborted (e.g. via ESC key press), `false` upon error (e.g. no option array provided), or the 0-based numeric index of the option selected by the user.\
Other negative values may be returned in advanced modes/use-cases (e.g. copy/paste), see `MSK_` and related `WIN_` constants/comments in `uifcdefs.js` for details.

#### `showhelp()`

Returns `void`. Since v3.17.

Show the current help text

#### `scrn(string text)`

Returns `boolean`. Since v3.18c.

Fill the screen with the appropriate background attribute.  string is the title for the application banner.

#### `showbuf(number mode, string title, string helpbuf [,uifc.showbuf.CTX ctx])`

Returns `void`. Since v3.18c.

Show a scrollable text buffer - optionally parsing "help markup codes"\
The context object can be created using `new uifc.showbuf.CTX` and if the same object is passed, allows `WIN_SAV` to work correctly.\
The context object has the following properties (*numbers*):\
`cur, bar, left, top, width, height`

#### `timedisplay([bool force=false])`

Returns `void`. Since v3.18c.

Update time in upper right corner of screen with current time in ASCII/Unix format

#### `bottomline(number mode)`

Returns `void`. Since v3.18c.

Display the bottom line using the `WIN_*` mode flags

#### `getstrxy(number left, number top, number width, number max, number mode [,string original] [,uifc.getstrxy.CTX ctx])`

Returns `string`. Since v3.18c.

String input/exit box at a specified positionThe context object can be created using `new uifc.showbuf.CTX` and if the same object is passed, allows `WIN_SAV` to work correctly.\
The context object has the following properties: *number* `lastkey`

## http_request

Since v3.10j.

The HTTP request that the script is serving (server-side JavaScript pages and modules only)

### Properties

- `path_info` (string, read-only, v3.11): Path information that follows the script's name in the URL (e.g. `/foo` for `/script.ssjs/foo`)
- `method` (string, read-only, v3.10m): HTTP request method (e.g. `GET`, `POST`, `HEAD`)
- `virtual_path` (string, read-only, v3.10j): Virtual path of the requested resource
- `scheme` (string, read-only, v3.10j): `http` or `https`
- `real_path` (string, read-only, v3.10m): Physical path of the file being served or executed
- `ars` (string, read-only, v3.10m): Access Requirements String that applies to the requested resource
- `host` (string, read-only, v3.10j): Value of the request's `Host` header
- `http_ver` (string, read-only, v3.10j): HTTP protocol version of the request
- `vhost` (string, read-only, v3.12b): Name of the virtual host serving the request
- `remote_ip` (string, read-only, v3.10m): IP address of the client
- `remote_host` (string, read-only, v3.10m): Host name of the client
- `query_string` (string, read-only, v3.12): Raw query string, as received (defined only when the URL has a query)
- `request_string` (string, v3.12): The request line's URL, as received. Writable only when the server is configured to allow request rewriting.
- `post_data` (string, read-only, v3.10k): Raw body of a POST request (defined only when the request has a body within the server's maximum post length)
- `lib` (string, read-only, v3.19c): Short name of the file library being indexed (dynamic file indexing only)
- `dir` (string, read-only, v3.19c): Internal code of the file directory being indexed (dynamic file indexing only)

## http_request.query

Since v3.10m.

The fields of the query string and of a POST form, one property per field name. Each value is an array of strings, one element per occurrence of the field.

## http_request.header

Since v3.10m.

The request's header fields, one property per header, named in lower case (e.g. `user-agent`). Each value is a string.

## http_request.cookie

Since v3.14.

The request's cookies, one property per cookie name. Each value is an array of strings, one element per occurrence of the cookie.

## http_reply

Since v3.10m.

The HTTP response that the script is building

### Properties

- `fast` (boolean, v3.12b): Set to `true` to send the headers on the first output and close the connection after the response (no keep-alive); for streaming output
- `status` (string, v3.10m): Response status line (e.g. `200 OK`); change it to set the status sent to the client

## http_reply.header

Since v3.10m.

The response header fields, one property per header name (e.g. `Content-Type`, which defaults to `text/html`). Each value is a string.

## global (web server)

Since v3.10j.

Functions and properties that the web server adds to the global object of a server-side JavaScript page (in addition to the common global functions)

### Properties

- `web_root_dir` (string, read-only, v3.12b): Root directory of the web server's document tree
- `web_error_dir` (string, read-only, v3.12b): Directory of the web server's error pages
- `argv` (array, read-only, v3.10j): Always an empty array (defined so scripts shared with other servers and `jsexec` can refer to it)
- `argc` (number, read-only, v3.10j): Always 0

### Methods

#### `write(value [,value])`

Returns `string`. Since v3.10j.

Send one or more values (typically strings) to the response body, returns the last value as a string

#### `writeln(value [,value])`

Returns `string`. Since v3.10j. Also `print()`.

Send one or more values (typically strings) to the response body, each followed by a line terminator (CRLF), returns the last value as a string (AKA print)

#### `log([number level=LOG_INFO] value [,value])`

Returns `string`. Since v3.12b.

Add a line of text to the web server log, returns the text that was logged

#### `login(string username, string password [,bool inc_logons=false])`

Returns `boolean`. Since v3.12b.

Log in as a different user (replaces the `user` object), returns `true` on success

#### `set_cookie(string name, string value [,number expires] [,string domain] [,string path] [,bool secure=false])`

Returns `void`. Since v3.14.

Add a `Set-Cookie` header to the response (*expires* is a `time_t`; 0 or omitted for a session cookie)

## global (mail server)

Since v3.11.

Functions and properties that the mail server adds to the global object of a JavaScript mail processing script (a `mailproc.ini` `eval` expression or script; in addition to the common global functions)

### Properties

- `message_text_filename` (string, read-only, v3.11): Name of the file containing the message text (header and body) being processed
- `new_message_text_filename` (string, read-only, v3.15): Name of the file a script may create to replace the message text
- `log_text_filename` (string, read-only, v3.15): Name of the file a script may create with text to be logged for this message
- `recipient_address` (string, read-only, v3.15): Address of the message's recipient
- `recipient_list_filename` (string, read-only, v3.11): Name of the file listing the message's recipients
- `processing_error_filename` (string, read-only, v3.11): Name of the file a script may create with a processing error message to be returned to the sender
- `sender_name` (string, read-only, v3.11c): Name of the message's sender
- `sender_address` (string, read-only, v3.11c): Address of the message's sender
- `reverse_path` (string, read-only, v3.11c): The SMTP `MAIL FROM` reverse path of the message
- `hello_name` (string, read-only, v3.15): The name the sending server gave in its SMTP `HELO` or `EHLO` command
- `argv` (array, read-only, v3.11): Array of the arguments following the script name in the `Command` setting (after its % specifiers are expanded) of the `mailproc.ini` section that matched; empty for an `Eval` section with no `Command`
- `argc` (number, read-only, v3.11): Count of arguments in `argv`

### Methods

#### `log([number level=LOG_INFO] value [,value])`

Returns `string`. Since v3.11c. Also `write()`, `writeln()`, `print()`.

Add a line of text to the mail server log for each value, returns the last value (also available as `write`, `writeln` and `print`)

#### `alert(string text)`

Returns `void`. Since v3.17.

Add a line of text to the mail server log as an error

## global (services)

Since v3.10f.

Functions and properties that the services server adds to the global object of a service script (in addition to the common global functions)

### Properties

- `argv` (array, read-only, v3.10f): Array of the arguments following the script name in the `Command` setting of the service's `services.ini` section
- `argc` (number, read-only, v3.10f): Count of arguments in `argv`
- `logged_in` (boolean, v3.10f): `true` after a successful `login()`, `false` before it and after `logout()`
- `datagram` (string, v3.10i): The received datagram (UDP services only; `undefined` for other services)

### Methods

#### `read([number maxlen=512] [,number timeout=120])`

Returns `string`. Since v3.10m.

Read a string from the client's socket (same as `client.socket.read()`)

#### `readln([number maxlen] [,number timeout])`

Returns `string`. Since v3.10m.

Read a line of text from the client's socket (same as `client.socket.readln()`)

#### `write(value)`

Returns `number`. Since v3.10j.

Send a value (typically a string) to the client's socket (same as `client.socket.write()`), returns the number of bytes sent

#### `writeln([value])`

Returns `boolean`. Since v3.10j.

Send a line of text to the client's socket, followed by a line terminator (same as `client.socket.writeln()`)

#### `log([number level=LOG_INFO] value [,value])`

Returns `string`. Since v3.10f.

Add a line of text to the services log, returns the text that was logged

#### `login(string username_or_number [,string password] [,bool inc_logons=false])`

Returns `boolean`. Since v3.10f.

Log in the client as the specified user (the password is checked if the user has one); returns `true` on success and sets the `logged_in` property

#### `logout()`

Returns `boolean`. Since v3.10f.

Log out the currently logged-in user; returns `true` if a user was logged out

## server (services)

Since v3.11.

Methods that the services server adds to the `server` object

### Properties

- `socket` (object, read-only, v3.10j): The service's listening socket (static services only)

### Methods

#### `client_add(Socket socket [,string username] [,string hostname])`

Returns `void`. Since v3.11.

Add a client to the list of clients of this service (shown in the server's client list and statistics)

#### `client_update(Socket socket [,string username] [,string hostname])`

Returns `void`. Since v3.11.

Update the username and hostname of a client previously added with `client_add()` (an omitted *username* or *hostname* is reset to unknown, not left unchanged)

#### `client_remove(Socket socket)`

Returns `void`. Since v3.11.

Remove a client from the list of clients of this service
