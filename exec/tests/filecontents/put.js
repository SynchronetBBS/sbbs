// filecontents_lib.js put(): storing a listing must not import a DIZ.
//
// FileBase.update() extracts a FILE_ID.DIZ when neither the file object nor
// the stored record has an extended description, and that can run the sysop's
// external extractor.  put() only wants to store auxdata, so it must always
// name the extended description: the stored one, or "" when there is none.
//
// The library sees a stand-in FileBase and file_area through its own scope, so
// no real file base is opened.

var record;
var updates = [];

function FakeBase(code) {
	this.open = function () { return true; };
	this.close = function () { };
	this.get = function (name) { return record; };
	this.update = function (name, props) {
		updates.push({ name: name, props: props });
		return true;
	};
}
FakeBase.DETAIL = FileBase.DETAIL;

var dir = system.temp_dir;
var contents = load({
	FileBase: FakeBase,
	file_area: { dir: { fake: { code: "fake", path: dir } } }
}, js.exec_dir + "../../load/filecontents_lib.js");

var listing = { v: 1, sz: 1, mt: 1, xv: 1, x: "libarchive", l: [["A.TXT", 1, 1]] };

function put(rec) {
	record = rec;
	updates = [];
	if (contents.put(dir + rec.name, listing) !== true)
		throw new Error("put() failed");
	if (updates.length != 1)
		throw new Error("expected 1 update(), got " + updates.length);
	return updates[0].props;
}

var props = put({ name: "nodiz.zip", desc: "no extended description" });
if (props.extdesc !== "")
	throw new Error("no stored extdesc: expected \"\", got " + JSON.stringify(props.extdesc));
if (props.desc !== "no extended description")
	throw new Error("description not handed back: " + JSON.stringify(props.desc));
if (JSON.parse(props.auxdata).archive_contents.l.length != 1)
	throw new Error("listing not stored: " + props.auxdata);

props = put({ name: "diz.zip", desc: "has one", extdesc: "stored text" });
if (props.extdesc !== "stored text")
	throw new Error("stored extdesc not handed back: " + JSON.stringify(props.extdesc));
