require("acmev2.js", "ACMEv2");

/*
 * File names used...
 */
var ks_fname = backslash(system.ctrl_dir)+"letsyncrypt.keys";
var previous_ks_fname = backslash(system.ctrl_dir)+"letsyncrypt.key";
var setting_fname = backslash(system.ctrl_dir)+"letsyncrypt.ini";
var sks_fname = backslash(system.ctrl_dir)+"tls.keys";
var previous_sks_fname = backslash(system.ctrl_dir)+"ssl.cert";
var main_ini_fname = backslash(system.ctrl_dir)+"main.ini";
var recycle_sem = backslash(system.ctrl_dir)+"recycle";

function authorize_order(acme, order, webroots)
{
	var auth;
	var authz;
	var challenge;
	var completed=0;
	var failures=[];
	var fulfilled;
	var i;
	var name;
	var timed_out;
	var tmp;
	var token;
	var tokens=[];
	var waittime;

	/*
	 * Find an http-01 authorization
	 */
	try {
		for (auth in order.authorizations) {
			fulfilled = false;
			authz = acme.get_authorization(order.authorizations[auth]);
			name = (authz.identifier === undefined) ? order.authorizations[auth] : authz.identifier.value;
			if (authz.status == 'valid') {
				completed++;
				continue;
			}
			for (challenge in authz.challenges) {
				if (authz.challenges[challenge].type=='http-01') {
					/*
					 * Create a place to store the challenge and store it there
					 */
					for (i in webroots) {
						if (!file_isdir(webroots[i]+".well-known/acme-challenge")) {
							if (!mkpath(webroots[i]+".well-known/acme-challenge"))
								throw("Unable to create "+webroots[i]+".well-known/acme-challenge");
							tmp = new File(webroots[i]+".well-known/acme-challenge/webctrl.ini");
							if(tmp.open("w")) {
								tmp.writeln("AccessRequirements=");
								tmp.close();
							} else
								log(LOG_ERR, "Error " + errno + " opening/creating " + tmp.name);
						}
						token = new File(webroots[i]+".well-known/acme-challenge/"+authz.challenges[challenge].token);
						if (tokens.indexOf(token.name) < 0) {
							log(LOG_DEBUG, "Creating " + token.name);
							if(token.open("w")) {
								token.write(authz.challenges[challenge].token+"."+acme.thumbprint());
								tokens.push(token.name);
								token.close();
							} else
								log(LOG_ERR, "Error " + errno + " opening/creating " + token.name);
						}
					}
					acme.accept_challenge(authz.challenges[challenge]);
					fulfilled = true;
				}
			}
			if (!fulfilled) {
				failures.push("No http-01 challenge offered for "+name);
				continue;
			}
			/*
			 * Wait for server to confirm
			 */
			waittime = 1000;
			timed_out = false;
			try {
				while (!acme.poll_authorization(order.authorizations[auth])) {
					if (waittime > 64000) {
						timed_out = true;
						throw("Authorization timeout for "+name);
					}
					mswait(waittime);
					waittime *= 2;
				}
				completed++;
			}
			catch (e) {
				failures.push((e.message === undefined) ? e : e.message);
				/* A slow responder will just be slow again - stop here. */
				if (timed_out)
					break;
			}
		}
	}
	catch (autherr) {
		for (i in tokens)
			file_remove(tokens[i]);
		throw(autherr);
	}

	for (i in tokens)
		file_remove(tokens[i]);

	/*
	 * A single invalid authorization invalidates the whole order, so there is
	 * nothing to finalize.  Name every identifier that failed and why, rather
	 * than letting finalize_order() report an opaque 403 later on.
	 */
	if (failures.length > 0) {
		for (i in failures)
			log(LOG_ERR, failures[i]);
		throw(failures.join("; "));
	}
	if (!completed)
		throw("No challenges fulfilled!");
}

/*
 * Variables declarations
 */
var acme;
var cert;
var csr;
var dir_path = "/directory";
var domain_list;
var i;
var identifiers = [];
var key_generation = 0;
var key_id;
var main_ini = new File(main_ini_fname);
var new_host = "acme-v02.api.letsencrypt.org";
var new_domain_hash = '';
var old_domain_hash;
var old_host;
var old_profile = "";
var certificate_profile = "";
var order;
var print_tos = false;
var rekey = false;
var renew = false;
var revoke = false;
var rsa;
var sks_group_readable = false;
var settings = new File(setting_fname);
var syspass;
var webroot;
var webroots = {};
var certificate_type = "RSA";
var certificate_bits;
var certificate_algorithm;
var certificate_key_configured = false;
var waittime;
var TOSAgreed=false;
var sbbsini = load("sbbsini.js");
var sysop_email = "sysop@" + system.inet_addr;

/*
 * Now read the settings and state.
 */
webroots[sbbsini.web.host_name] = backslash(sbbsini.web.root_dir);
if (settings.open("r")) {
	domain_list = settings.iniGetObject("Domains");
	for (i in domain_list) {
		if (file_isdir(domain_list[i])) {
			webroots[i] = backslash(domain_list[i]);
		}
		else {
			log(LOG_ERR, "Web root for "+i+" is not a directory ("+domain_list[i]+")");
		}
	}
	old_domain_hash = settings.iniGetValue("State", "DomainHash", "<None>");
	old_host = settings.iniGetValue("State", "Host", "acme-v02.api.letsencrypt.org");
	old_profile = settings.iniGetValue("State", "CertificateProfile", "");
	certificate_profile = settings.iniGetValue(null, "CertificateProfile", "");
	new_host = settings.iniGetValue(null, "Host", new_host);
	dir_path = settings.iniGetValue(null, "Directory", dir_path);
	TOSAgreed = settings.iniGetValue(null, "TOSAgreed", TOSAgreed);
	sks_group_readable = settings.iniGetValue(null, "GroupReadableKeyFile", sks_group_readable);
	sysop_email = settings.iniGetValue(null, "SysopEmail", sysop_email);

	var type = settings.iniGetValue(null, "CertificateKeyType", "");
	certificate_bits = settings.iniGetValue(null, "CertificateKeyBits");
	certificate_key_configured = !!type || certificate_bits !== undefined && certificate_bits !== null;
	if (type)
		certificate_type = type.toUpperCase();
	settings.close();
}

if (certificate_bits == null)
	certificate_bits = certificate_type === "ECDSA" ? 384 : 2048;
if (certificate_type === "RSA" && [2048, 3072, 4096].indexOf(certificate_bits) >= 0)
	certificate_algorithm = "RS256";
else if (certificate_type === "ECDSA" && [256, 384, 521].indexOf(certificate_bits) >= 0)
	certificate_algorithm = certificate_bits === 521 ? "ES512" : "ES" + certificate_bits;
else
	throw new Error("Invalid CertificateKeyType/CertificateKeyBits: " + certificate_type + "/" + certificate_bits);

new_domain_hash = Object.keys(webroots).sort().join("/") + "/";
new_domain_hash = md5_calc(new_domain_hash);

/*
 * Parse arguments
 */
if (argv !== undefined) {
	if (argv.indexOf('--new-key') > -1)
		rekey = true;
	if (argv.indexOf('--revoke') > -1) {
		revoke = true;
		renew = true;
	}
	if (argv.indexOf('--force') > -1)
		renew = true;
	if (argv.indexOf('--tos') > -1)
		print_tos = true;
}

/*
 * Renew if the config has changed
 */
if (!main_ini.open("r", true))
	throw("Unable to open "+main_ini.name);
syspass = main_ini.iniGetValue(null, "password", "");
main_ini.close();
var recover = argv.indexOf("--recover") !== -1;
if (recover && revoke)
	throw new Error("Recovery requires a new certificate. Revocation requires the installed certificate.");
if (recover && (!file_exists(sks_fname) || file_exists(sks_fname + ".before-recovery")))
	throw new Error("Recovery needs an existing " + sks_fname + " and an unused .before-recovery backup name");
var installed;
if (recover)
	renew = true;
else
	installed = CryptKeyset.read_identity(sks_fname, "tls", syspass, previous_sks_fname, "ssl_cert");
if (old_host != new_host || old_profile !== certificate_profile)
	renew = true;
else if (new_domain_hash != old_domain_hash)
	renew = true;
else if (certificate_key_configured && installed && (installed.alg !== certificate_algorithm || installed.bits !== certificate_bits))
	renew = true;
else if (!installed || !installed.valid_to || time() >= installed.valid_from + (installed.valid_to - installed.valid_from) * 2 / 3)
	renew = true;

if (renew || rekey || revoke || print_tos) {

	if (!settings.open(settings.exists ? "r+" : "w+"))
		throw("Unable to open "+settings.name);
	key_id = settings.iniGetValue("key_id", new_host, undefined);
	key_generation = settings.iniGetValue("KeyGeneration", new_host, 0);
	if (key_generation < 0 || key_generation !== Math.floor(key_generation))
		throw("Invalid account key generation for "+new_host);
	var account_label = key_generation ? new_host + "#" + key_generation : new_host;
	// An existing account must keep its registered key.
	rsa = CryptKeyset.open_signing_key(ks_fname, account_label, syspass,
		key_id === undefined ? "RS256" : undefined, previous_ks_fname);
	if (!rsa)
		throw("Missing account signing key "+account_label);
	acme = new ACMEv2({key:rsa, key_id:key_id, host:new_host, dir_path:dir_path, user_agent:'LetSyncrypt 1.36'});
	if (renew && certificate_profile) {
		var meta = acme.get_directory().meta;
		if (!meta || !meta.profiles || !Object.prototype.hasOwnProperty.call(meta.profiles, certificate_profile))
			throw new Error("ACME server "+new_host+" does not advertise certificate profile '"+certificate_profile+"'");
	}
	if (renew || rekey || revoke) {
		if (acme.key_id === undefined) {
			if (TOSAgreed)
				acme.create_new_account({termsOfServiceAgreed:TOSAgreed,contact:["mailto:"+sysop_email]});
			else {
				try {
					acme.create_new_account({contact:["mailto:"+sysop_email]});
				}
				catch (e) {
					log(LOG_ERR, "Creating account without agreeing to ToS failed.");
					log(LOG_ERR, "Please visit "+acme.get_terms_of_service()+" and review the ToS");
					log(LOG_ERR, "Then set TOSAgreed=true in "+settings.name);
					throw(e);
				}
			}
		}
		/*
		 * After the ACMEv2 object is created, we will always have a key_id
		 * Write it to our ini if it wasn't there already.
		 */
		if (key_id === undefined) {
			if (!settings.iniSetValue("key_id", new_host, acme.key_id))
				throw("Unable to save account URL in "+settings.name);
			key_id = acme.key_id;
		}
	}
	settings.close();
}

if (print_tos)
	print("ToS: "+acme.get_terms_of_service());

if (renew || rekey || revoke) {
	// Persist the candidate before requesting rollover. If the process exits
	// after the CA commits, the same candidate can prove it owns the account.
	var next_label = new_host + "#" + (key_generation + 1);
	var candidate = CryptKeyset.open_signing_key(ks_fname, next_label, syspass,
		rekey ? "RS256" : undefined);
	if (candidate) {
		try {
			acme.change_key(candidate);
		}
		catch (change_error) {
			var probe = new ACMEv2({key:candidate, key_id:key_id, host:new_host, dir_path:dir_path});
			try { probe.create_new_account({onlyReturnExisting:true}); }
			catch (lookup_error) { throw change_error; }
			if (probe.key_id !== key_id)
				throw change_error;
			acme.key = candidate;
		}
		if (!settings.open("r+"))
			throw("Unable to open "+settings.name);
		try {
			if (!settings.iniSetValue("KeyGeneration", new_host, key_generation + 1))
				throw("Unable to save account key generation in "+settings.name);
		}
		finally {
			settings.close();
		}
	}
}

if (revoke) {
	if (!installed || !installed.certificate_der)
		throw new Error("No installed TLS certificate to revoke");
	acme.revoke(installed.certificate_der);
	renew=true;
}

if (renew) {
	/*
	 * Create the order, using sbbsini.web.host_name
	 */
	for (i in webroots)
		identifiers.push({type:"dns",value:i});
	var request = {identifiers:identifiers};
	if (certificate_profile)
		request.profile = certificate_profile;
	order = acme.create_new_order(request);
	if (certificate_profile && order.profile !== certificate_profile)
		throw new Error("ACME order did not confirm requested certificate profile '"+certificate_profile+"'");

	authorize_order(acme, order, webroots);

	// Renew with a fresh private key. Keep the active identity until issuance succeeds.
	var tls_key = certificate_type === "RSA" ? CryptKeyset.generate_signing_key(certificate_algorithm, certificate_bits)
	    : CryptKeyset.generate_signing_key(certificate_algorithm);
	csr = tls_key.create_csr(Object.keys(webroots), system.name);
	order = acme.finalize_order(order, csr);

	waittime = 1000;
	while (order.status !== 'valid') {
		order = acme.poll_order(order);
		if (order.status == 'valid')
			break;
		else if (order.status == 'invalid')
			throw("Order "+order.Location+" invalid!");
		if (waittime > 64000) {
			log(LOG_DEBUG, JSON.stringify(order));
			throw("Timeout waiting for order to be valid");
		}
		mswait(waittime);
		waittime *= 2;
	}

	cert = acme.get_cert(order, true);
	if (recover)
		CryptKeyset.recover_identity(sks_fname, "tls", syspass, tls_key, cert, sks_group_readable);
	else
		CryptKeyset.write_identity(sks_fname, "tls", syspass, tls_key, cert, sks_group_readable);

	if (!file_touch(recycle_sem))
		throw("Certificate installed but unable to signal "+recycle_sem);

	/*
	 * Save the domain hash and any other state information.
	 * If the certificate was from the staging server, note that, so when
	 * we move to non-staging, we can update automatically.
	 */
	if (settings.open(settings.exists ? "r+" : "w+")) {
		try {
			if (!settings.iniSetObject("State", {DomainHash:new_domain_hash, Host:new_host, CertificateProfile:certificate_profile}))
				throw new Error("Unable to save certificate renewal state in "+settings.name);
			settings.iniRemoveKey("State", "Staging");
		}
		finally {
			settings.close();
		}
	}
	else {
		// SO CLOSE!
		log(LOG_ERR, "!ERROR! Unable to save state after getting certificate");
		log(LOG_ERR, "!ERROR! THIS IS VERY BAD");
		throw("Unable to open "+settings.name+" to save state information!");
	}
}
