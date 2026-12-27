/* $Id: changepw.ssjs,v 1.9 2006/02/25 21:40:35 runemaster Exp $ */

var sub="";

load("sbbsdefs.js");
load("../web/lib/template.ssjs");

today = time();

var success=false;

var backurl=http_request.header.referer;

template.resultmsg='';

// Passwords are not case-sensitive
function password_field(name)
{
	var value = http_request.query[name];
	return value ? value[0].toUpperCase() : '';
}

var oldpw = password_field("oldpass");
var newpw1 = password_field("newpass1").trim();
var newpw2 = password_field("newpass2").trim();

if(oldpw == '') {
      template.resultmsg="Old password is empty. Please enter old password.";
}
else
  if(oldpw != user.security.password.toUpperCase()) {
      template.resultmsg="Old password is not correct. Please Re-Enter.";
}
else
if(newpw1 == '') {
    template.resultmsg="New password cannot be blank!  Please enter a new password.";
}
else
if(newpw1.length < system.min_password_length) {
    template.resultmsg="New Password must be a minimum of " + system.min_password_length + " characters. Please Re-Enter.";
}
else
if(newpw1.length > system.max_password_length) {
    template.resultmsg="New Password too long.  Passwords must be a maximum of " + system.max_password_length + " characters. Please Re-Enter.";
}
else
if(/[\x00-\x1f\x7f]/.test(newpw1)) {
    template.resultmsg="New Password contains invalid characters. Please Re-Enter.";
}
else
if(newpw1 != newpw2) {
    template.resultmsg="New Passwords do not match. Please Re-Enter.";
}
else  {
    template.resultmsg="Password Changed Successfully.";
    user.security.password = newpw1;
    user.security.password_date = today;
    success=true;
}

if(success)
    template.response='Please <a href="/login.ssjs">Re-Login</a>.';
else
    template.response='<a href="' + backurl + '">Back to Change Password Page</a>';

if(do_header)
	write_template("header.inc");
if(do_topnav)
	load(topnav_html);
if(do_leftnav)
load(leftnav_html);
if(do_rightnav)
	write_template("rightnav.inc");
write_template("changepw.inc");
if(do_footer)
	write_template("footer.inc");

