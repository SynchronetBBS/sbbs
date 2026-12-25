/*
 * TODO: built-in magic names... FILES and NEW
 * FILES lists all FREQable files and
 * NEW lists ones newer than 10 days.
 */

require("filebase.js", 'OldFileBase');
require("ftn_request.js", "FTNRequest");

var FREQIT = {
	dircache:{},
	added:{},
	files:0,
	reset:function()
	{
		this.added = {};
		this.files = 0;
	},
	handle_request:function(request, cb_data, protected, cfg)
	{
		if (!request) return;
		var name = request.filename.toLowerCase();
		if (Object.prototype.hasOwnProperty.call(cfg.magic, name))
			this.handle_magic(cfg.magic[name], cb_data, protected, request, cfg);
		else
			this.handle_regular(request.filename, cb_data, protected, request, cfg);
	},
	offer:function(path, cb_data, request, cfg)
	{
		if (request.timestamp !== undefined) {
			var date = file_date(path);
			if (date < 0 || (request.through ? date > request.timestamp : date <= request.timestamp))
				return;
		}
		this.add_file(path, cb_data, cfg);
	},
	handle_magic:function (magic, cb_data, protected, request, cfg)
	{
		var file=undefined;

		if (magic.secure && !protected)
			return;
		if (this.dircache[magic.dir] === undefined)
			this.dircache[magic.dir] = new OldFileBase(magic.dir);
		this.dircache[magic.dir].forEach(function(fent) {
			if (wildmatch(fent.name, magic.match, true)) {
				if (file === undefined || fent.uldate > file.uldate)
					file = fent;
			}
		});
		if (file !== undefined) {
			this.offer(file.path, cb_data, request, cfg);
			return 1;
		}
		return 0;
	},
	handle_regular:function (match, cb_data, protected, request, cfg)
	{
		const self = this;
		function handle_list(list) {
			list.forEach(function(dir) {
				if (self.dircache[dir] === undefined)
					self.dircache[dir] = new OldFileBase(dir);
				self.dircache[dir].forEach(function(fent) {
					if (wildmatch(fent.name, match, true))
						self.offer(fent.path, cb_data, request, cfg);
				});
			});
		}

		if (protected)
			handle_list(cfg.securedirs);
		handle_list(cfg.dirs);
	}
};
