/* FTS-5001 IMI using the Husky EmailPKT convention. Each message embeds
 * one file, so a successful local save transfers ownership to SendMail. */
var IMI_MAX_BYTES = 8 * 1024 * 1024;

function fts1ImiFilename(name)
{
	if (!/^[a-z0-9_][a-z0-9_.+-]{0,126}$/i.test(name) ||
	    /\.$|\.part$|^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$)/i.test(name))
		throw new Error("Invalid IMI attachment filename");
	return name;
}

function fts1ImiBody(item, boundary)
{
	var name = fts1ImiFilename(item.name);
	var file = new File(item.path);
	if (!file.open("rb")) throw new Error("Cannot open " + item.path);
	var body = ["--" + boundary, "Content-Type: text/plain; charset=us-ascii", "",
	    "FidoNet file attached.", "", "--" + boundary,
	    'Content-Type: application/octet-stream; name="' + name + '"',
	    "Content-Transfer-Encoding: base64",
	    'Content-Disposition: attachment; filename="' + name + '"', ""];
	try {
		if (file.length !== item.size || file.date !== item.timestamp)
			throw new Error("IMI outbound changed: " + item.path);
		if (item.size > IMI_MAX_BYTES) throw new Error("IMI attachment exceeds 8 MiB");
		// 57 octets per MIME line. Only the final chunk can need padding.
		for (var pos = 0; pos < item.size;) {
			var len = Math.min(57 * 1024, item.size - pos);
			var bytes = file.read(len);
			if (!bytes || bytes.length !== len) throw new Error("Short IMI read");
			body.push(base64_encode(bytes).match(/.{1,76}/g).join("\r\n"));
			pos += len;
		}
	}
	finally { file.close(); }
	body.push("--" + boundary + "--", "");
	return body.join("\r\n");
}

function fts1QueueImi(backend, addr, from, to, subject, entry)
{
	require("smbdefs.js", "NET_INTERNET");
	if (!fts1Mailbox(from) || from.toLowerCase() === to.toLowerCase())
		throw new Error("Set a distinct local [BinkP] IMIAddress before enabling IMI");
	if (!subject) subject = "FTNbundle";
	if (!/^[ -~]{1,128}$/.test(subject)) throw new Error("Invalid IMISubject");
	var report = {success:false, remote_info:{transport:"IMI", protocol:"MIME"},
	    sent_files:[], failed_sent_files:[], received_files:[], failed_received_files:[]};
	var mail = new MsgBase("mail");
	var claim = backend.claimOutbound(addr, true, false);
	if (!claim) return {deferred:true};
	try {
		if (!claim.items.length) return {deferred:true}; // Cannot poll by email.
		if (!mail.open()) throw new Error("Cannot open mail queue: " + mail.last_error);
		for (var i = 0; i < claim.items.length; ++i) {
			var item = claim.items[i];
			var echo = backend.config.echo;
			if (js.terminated || !fts1Available(entry, true, undefined, echo) ||
			    (echo.mail_only() && (item.flow || !/\.[icdo]ut$/i.test(item.path) ||
			    !echo.netmail_packet(item.path)))) break;
			var boundary = format("=_BinkIT_%08x_%08x", time(), random(0x7fffffff));
			var header = {from:"BinkIT", from_agent:AGENT_PROCESS,
			    from_net_type:NET_INTERNET, from_net_addr:from, reverse_path:from,
			    to:"Sysop", to_net_type:NET_INTERNET, to_net_addr:to,
			    subject:subject, netattr:NETMSG_LOCAL | NETMSG_KILLSENT,
			    field_list:[{type:RFC822HEADER, data:"MIME-Version: 1.0"},
			    {type:RFC822HEADER, data:'Content-Type: multipart/mixed; boundary="' + boundary + '"'}]};
			if (!mail.save_msg(header, fts1ImiBody(item, boundary)))
				throw new Error("Cannot queue IMI message: " + mail.last_error);
			report.sent_files.push(item.path);
			log(LOG_INFO, "IMI " + addr + " queued " + item.name + " for SMTP delivery");
			backend.delivered(item);
		}
		if (!report.sent_files.length) return {deferred:true};
		report.success = true;
	}
	catch (e) {
		report.connect_error = String(e);
		if (item) report.failed_sent_files.push(item);
		log(LOG_WARNING, "IMI " + addr + ": " + e);
	}
	finally {
		mail.close();
		backend.releaseClaim(claim, report.success ? "delivered" : "failed");
	}
	return report;
}
