// Command keys of a menu module, less the commands a sysop turned off in
// modopts.ini (an option set to false)

// keys:     the keys always accepted (e.g. "?Q\r")
// commands: each command key and the name of its option, e.g. { W: "save" }
//           (keys that share an option each name it)
// options:  the module's modopts.ini section (may be null/undefined)
// Returns 'keys' plus the keys of the commands that are on
function menu_cmd_keys(keys, commands, options)
{
	for (var key in commands) {
		if (!options || options[commands[key]] !== false)
			keys += key;
	}
	return keys;
}
