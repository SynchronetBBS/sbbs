// get-binary.js -- get syncrpg(.exe) for this door; run by install-xtrn.ini.
// See exec/load/door_binary.js.

"use strict";

load("door_binary.js");

exit(door_binary_get("syncrpg", js.exec_dir));
