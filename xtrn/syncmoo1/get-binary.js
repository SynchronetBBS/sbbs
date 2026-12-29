// get-binary.js -- get syncmoo1(.exe) for this door; run by install-xtrn.ini.
// See exec/load/door_binary.js.

"use strict";

load("door_binary.js");

exit(door_binary_get("syncmoo1", js.exec_dir));
