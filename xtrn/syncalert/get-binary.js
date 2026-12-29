// get-binary.js -- get syncalert(.exe) for this door; run by install-xtrn.ini.
// See exec/load/door_binary.js.

"use strict";

load("door_binary.js");

exit(door_binary_get("syncalert", js.exec_dir));
