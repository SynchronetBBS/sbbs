// get-binary.js -- get syncscumm(.exe) and lure.dat for this door; run by install-xtrn.ini.
// See exec/load/door_binary.js.

"use strict";

load("door_binary.js");

exit(door_binary_get("syncscumm", js.exec_dir, undefined, [ "lure.dat" ]));
