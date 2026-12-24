require('sbbsdefs.js', 'MSG_DELETE');
require('xjs.js', 'xjs_compile');
require('text.js', 'Anonymous');
load(settings.web_lib + 'mime-decode.js');
load(settings.web_lib + 'avatars.js');

var avatars = new Avatars();

function listGroups() {
    const response = [];
    msg_area.grp_list.forEach(function (grp) {
        if (grp.sub_list.length < 1) return;
        response.push({
            index: grp.index,
            name: grp.name,
            description: grp.description,
            sub_count: grp.sub_list.length,
            // unread: is_user() ? getGroupUnreadCount(grp.index) : null,
        });
    });
    return response;
}

// Returns an array of objects of "useful" information about subs
function listSubs(group) {
    return msg_area.grp_list[group].sub_list.map(function (e) {
        return {
            index: e.index,
            code: e.code,
            grp_index: e.grp_index,
            grp_name: e.grp_name,
            name: e.name,
            description: e.description,
            can_post: e.can_post,
            is_operator: e.is_operator,
            is_moderated: e.is_moderated,
            scan_ptr: e.scan_ptr,
            scan_cfg: e.scan_cfg,
            // unread: is_user() ? getSubUnreadCount(mb) : null,
            // newest: getNewestMessageInSub(mb),
        };
    });
}

// Only the sysop and the sub-board's operators see who sent an anonymous
// message.  Never save a header after passing it to this.
function hide_anonymous_sender(sub, header) {
    if (!(header.attr&MSG_ANONYMOUS) || user.is_sysop) return;
    if (sub !== 'mail' && msg_area.sub[sub] !== undefined && msg_area.sub[sub].is_operator) return;
    header.from = strip_ctrl(system.text(Anonymous));
    header.from_ext = undefined;
    header.from_net_type = NET_NONE;
    header.from_net_addr = undefined;
}

function getNewestMessageInSub(sub) {

    var mb;
    if (sub instanceof MsgBase) {
        mb = sub;
    } else {
        mb = new MsgBase(sub.code);
        if (!mb.open()) throw new Error(mb.error);
    }
    
    var h;
    var ret;
    for (var m = mb.last_msg; m >= mb.first_msg; m--) {
        h = mb.get_msg_header(m);
        if (h === null) continue;
        hide_anonymous_sender(mb.cfg.code, h);
        ret = {
            from: h.from,
            subject: h.subject,
            date: h.when_written_time,
        };
        break;
    }
    
    if (!(sub instanceof MsgBase)) mb.close();
    
    return ret;

}

function getNewestMessagePerSub(grp) {
    grp = parseInt(grp, 10);
    if (isNaN(grp) || grp < 0 || !msg_area.grp_list[grp]) return [];
    return msg_area.grp_list[grp].sub_list.reduce(function (a, c) {
        const s = getNewestMessageInSub(c);
        if (s !== undefined) a[c.code] = s;
        return a;
    }, {});
}

// Results of getSubUnreadCount() by sub code, for as long as this script runs.
// A long-running caller (lib/events/forum.js) rescans every sub on a timer;
// a sub whose message base and scan pointer haven't changed isn't recounted.
var sub_unread_cache = {};

function getSubUnreadCount(sub) {

    var ret = {
        scanned: 0,
        total: 0,
    };

    var mb;
    if (sub instanceof MsgBase) {
        mb = sub;
    } else {
        if (msg_area.sub[sub] === undefined) return ret;
        mb = new MsgBase(sub);
        if (!mb.open()) throw new Error(mb.error);
    }

    const code = mb.cfg.code;
    const scan_ptr = msg_area.sub[code].scan_ptr;
    const scan_cfg = msg_area.sub[code].scan_cfg;
    const key = [mb.last_msg, mb.total_msgs, scan_ptr, scan_cfg].join(',');
    const cached = sub_unread_cache[code];
    if (cached !== undefined && cached.key === key) {
        if (!(sub instanceof MsgBase)) mb.close();
        return cached.count;
    }

    const sy = scan_cfg&SCAN_CFG_YONLY;
    const sn = scan_cfg&SCAN_CFG_NEW;
    // The index 'to' field is a CRC-16 of the lower-cased recipient name
    const to_crc = (sy && !sn) ? [crc16_calc(user.alias.toLowerCase()), crc16_calc(user.name.toLowerCase())] : null;
    const index = scan_ptr < mb.last_msg ? (mb.get_index() || []) : [];
    for (var i = index.length - 1; i >= 0; i--) {
        var idx = index[i];
        if (idx.number <= scan_ptr) break; // index is in ascending number order
        if (idx.attr&(MSG_DELETE|MSG_NODISP|MSG_VOTE)) continue;
        ret.total++;
        if (sn) {
            ret.scanned++;
        } else if (to_crc !== null && to_crc.indexOf(idx.to) >= 0) {
            var h = mb.get_msg_header(idx.number); // CRCs collide; check the name
            if (h !== null && (h.to_ext === user.number || h.to === user.alias || h.to === user.name)) ret.scanned++;
        }
    }

    if (!(sub instanceof MsgBase)) mb.close();

    sub_unread_cache[code] = { key: key, count: ret };
    return ret;

}

function getSubUnreadCounts(group) {
    return msg_area.grp_list[group].sub_list.reduce(function (a, c) {
        a[c.code] = getSubUnreadCount(c.code);
        return a;
    }, {});
}

function getGroupUnreadCount(group) {
    var ret = {
        scanned : 0,
        total : 0
    };
    if (msg_area.grp_list[group] === undefined) return ret;
    msg_area.grp_list[group].sub_list.forEach(function (sub) {
        var count = getSubUnreadCount(sub.code);
        ret.scanned += count.scanned;
        ret.total += count.total;
    });
    return ret;
}

function getGroupUnreadCounts() {
    return msg_area.grp_list.reduce(function (a, c) {
        a[c.index] = getGroupUnreadCount(c.index);
        return a;
    }, {});
}

function getUnreadInThread(sub, thread, mkeys) {
    if (typeof thread == 'number') {
        var threads = getMessageThreads(sub, settings.max_messages);
        if (threads.thread[thread] === undefined) return 0;
        thread = threads.thread[thread];
    }
    var count = 0;
    if (!mkeys) mkeys = Object.keys(thread.messages);
    mkeys.forEach(function (m) {
        if (thread.messages[m].number > msg_area.sub[sub].scan_ptr) count++;
    });
    return count;
}

function getThreadVoteTotals(thread, mkeys) {
    if (!mkeys) mkeys = Object.keys(thread.messages); // Not sure why it doesn't just do this already - does anything else call getThreadVoteTotals?
    return mkeys.reduce(function (a, c, i) {
        if (thread.messages[c].upvotes > 0) {
            if (i == 0) a.up.p++;
            a.up.t++;
        }
        if (thread.messages[c].downvotes > 0) {
            if (i == 0) a.down.p++;
            a.down.t++;
        }
        a.total = a.up.t + a.down.t;
        return a;
    }, { up: { p: 0, t: 0 }, down: { p: 0, t: 0 }, total: 0 });
}

// Called from lib/events/forum.js to scan a sub for updates
// Very similar to listThreads, but the reply is smaller and there is no paging/offset
function getThreadStats(sub, guest) {
    const threads = getMessageThreads(sub, settings.max_messages);
    const ret = {
        sub: sub.code,
        scan_cfg: sub.scan_cfg,
    };
    threads.order.forEach(function (e) {
        const thread = threads.thread[e];
        const mkeys = Object.keys(thread.messages);
        ret[e] = {
            id: e,
            last: {
                from: thread.messages[mkeys[mkeys.length - 1]].from,
                when_written_time: thread.messages[mkeys[mkeys.length - 1]].when_written_time,
            },
            messages: mkeys.length,
            unread: guest ? 0 : getUnreadInThread(sub, thread, mkeys),
            votes: getThreadVoteTotals(thread, mkeys),
        };
    });
    return ret;
}

function listThreads(sub, count, after) {

    count = parseInt(count, 10);
    if (isNaN(count) || count < 1) return false;

    var threads = getMessageThreads(sub, settings.max_messages);
    var offset = 0;
    if (after) offset = threads.order.indexOf(after) + 1;

    var msgs;
    var thread;
    var stop = Math.min(threads.order.length, offset + count);
    var ret = { total: threads.order.length, threads : [] };
    for (var n = offset; n < stop; n++) {
        thread = threads.thread[threads.order[n]];
        msgs = Object.keys(thread.messages);
        ret.threads.push({
            id: thread.id,
            subject: thread.subject,
            first: thread.messages[msgs[0]],
            last: thread.messages[msgs[msgs.length - 1]],
            messages: msgs.length,
            sub: sub,
            unread: is_user() ? getUnreadInThread(sub, thread) : 0,
            votes: getThreadVoteTotals(thread),
        });
    }

    return ret;

}

function getVotesInThread(sub, thread) {
    var ret = { t : { u : 0, d : 0 }, m : {} };
    if (msg_area.sub[sub] === undefined) return ret;
    if (typeof thread === 'number') {
        var threads = getMessageThreads(sub, settings.max_messages);
        if (threads.thread[thread] === undefined) return ret;
        thread = threads.thread[thread];
    }
    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return ret;
    Object.keys(thread.messages).forEach(function (m) {
        if (thread.messages[m].upvotes > 0 || thread.messages[m].downvotes > 0) {
            ret.t.up += thread.messages[m].upvotes;
            ret.t.down += thread.messages[m].downvotes;
            ret.m[thread.messages[m].number] = {
                u: thread.messages[m].upvotes,
                d: thread.messages[m].downvotes,
                v: msgBase.how_user_voted(thread.messages[m].number, msgBase.cfg.settings&SUB_NAME ? user.name : user.alias),
            };
        }
    });
    msgBase.close();
    return ret;
}

function getVotesInThreads(sub) {
    var threads = getMessageThreads(sub, settings.max_messages);
    var ret = {};
    Object.keys(threads.thread).forEach(function (t) {
        Object.keys(threads.thread[t].messages).forEach(function (m, i) {
            if (threads.thread[t].messages[m].upvotes < 1 && threads.thread[t].messages[m].downvotes < 1) return;
            if (ret[t] === undefined) {
                ret[t] = { p: { u: 0, d: 0 }, t: { u: 0, d: 0 } };
                if (i < 1) {
                    ret[t].p.u = threads.thread[t].messages[m].upvotes;
                    ret[t].p.d = threads.thread[t].messages[m].downvotes;
                }
            }
            ret[t].t.u += threads.thread[t].messages[m].upvotes;
            ret[t].t.d += threads.thread[t].messages[m].downvotes;
        });
    });
    return ret;
}

function getUserPollData(sub, id) {
    var ret = {
        answers: 0,
        tally: [],
        show_results: false,
    };
    if (msg_area.sub[sub] === undefined || !msg_area.sub[sub].can_read) return ret;
    id = parseInt(id);
    if (isNaN(id)) return ret;
    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return ret;
    var header = msgBase.get_msg_header(id);
    if (header === null || !(header.attr&MSG_POLL) || header.attr&MSG_DELETE) {
        msgBase.close();
        return ret;
    }
    var tally = getPollTally(sub, id);
    if (tally === null) {
        // Not in the threads (e.g. older than max_messages): only
        // get_all_msg_headers() assembles a poll's tally
        var headers = msgBase.get_all_msg_headers();
        for (var h in headers) {
            if (headers[h].number === id) {
                tally = headers[h].tally;
                break;
            }
        }
    }
    if (tally && Array.isArray(tally)) ret.tally = tally;
    ret.answers = msgBase.how_user_voted(header.number, msgBase.cfg.settings&SUB_NAME ? user.name : user.alias);
    msgBase.close();
    var pollAttr = header.auxattr&POLL_RESULTS_MASK;
    if (header.from === user.alias || header.from === user.name) {
        ret.show_results = true;
    } else if (pollAttr === POLL_RESULTS_CLOSED && header.auxattr&POLL_CLOSED) {
        ret.show_results = true;
    } else if (pollAttr === POLL_RESULTS_OPEN) {
        ret.show_results = true;
    } else if (pollAttr === POLL_RESULTS_VOTERS && ret.answers > 0) {
        ret.show_results = true;
    }
    return ret;
}

// Returns the headers of the non-deleted mail to or from the current user, in
// index order. Reads the index once and then only the matching headers, rather
// than looking up every message number between first_msg and last_msg.
function get_user_mail_headers(msg_base) {
    const headers = [];
    const index = msg_base.get_index();
    if (!index) return headers;
    const unum = user.number & 0xffff; // the index to/from fields are 16-bit
    for (var i = 0; i < index.length; i++) {
        var idx = index[i];
        if (idx.attr&MSG_DELETE) continue;
        if (idx.to != unum && idx.from != unum) continue;
        var h = msg_base.get_msg_header(true, idx.offset);
        if (h === null || h.number != idx.number) h = msg_base.get_msg_header(idx.number); // index changed since read
        if (h === null || h.attr&MSG_DELETE) continue;
        headers.push(h);
    }
    return headers;
}

function getMailHeaders(sent, ascending) {
    if (sent !== undefined && sent && user.security.restrictions&UREST_READ_SENT_MAIL) return []; // They'll just see nothing.  Provide actual feedback?  Does anyone use REST K?
    var headers = [];
    var msgBase = new MsgBase('mail');
    if (!msgBase.open()) return headers;
    const mail = get_user_mail_headers(msgBase);
    for (var m = 0; m < mail.length; m++) {
        var h = mail[m];
        if ((sent !== undefined && sent) && h.from_ext != user.number) continue;
        if ((sent === undefined || !sent) && h.to_ext != user.number) continue;
        if (sent === undefined || !sent) hide_anonymous_sender('mail', h);
        headers.push(h);
    }
    msgBase.close();
    if (ascending === undefined || !ascending) headers.reverse(); // not sure why the double !checks re: ascending and sent
    return headers;
}

function is_spam(header) {
    return (header.attr&MSG_SPAM || (header.subject.search(/^SPAM:/) > -1));
}

function get_mail_headers(filter, ascending) {
    const ret = {
        headers: [],
        sent: { read: 0, unread: 0 },
        spam: { read: 0, unread: 0 },
        inbox: { read: 0, unread: 0 },
    };
    if (filter == 'sent' && user.security.restrictions&UREST_READ_SENT_MAIL) return ret; // I don't remember what this is for.
    const msg_base = new MsgBase('mail');
    if (!msg_base.open()) return ret;
    const mail = get_user_mail_headers(msg_base);
    for (var n = 0; n < mail.length; n++) {
        var h = mail[n];
        if (h.from_ext == user.number) {
            h.attr&MSG_READ ? ret.sent.read++ : (ret.sent.unread++);
            if (filter == 'sent') ret.headers.push(h);
        }
    	if (h.to_ext == user.number) {
            if (is_spam(h)) {
                h.attr&MSG_READ ? ret.spam.read++ : (ret.spam.unread++);
                if (filter == 'spam') ret.headers.push(h);
            } else {
                h.attr&MSG_READ ? ret.inbox.read++ : (ret.inbox.unread++);
                if (filter == 'inbox') ret.headers.push(h);
            }
        }
    }
    msg_base.close();
    if (filter != 'sent') {
        ret.headers.forEach(function (h) {
            hide_anonymous_sender('mail', h);
        });
    }
    if (ascending) ret.headers.reverse();
    return ret;
}

function mimeDecode(header, body, code) {
    const ret = {
        type: '',
        body: [],
    };
    const msg = mime_decode(header, body, code);
    if (msg.inlines) {
        ret.inlines = msg.inlines.map(function (e) {
            return format(
                '<a href="./api/attachments.ssjs?sub=%s&amp;msg=%s&amp;cid=%s" target="_blank">%s</a>',
                code, header.number, e, e
            );
        });
    }
    if (msg.attachments) {
        ret.attachments = msg.attachments.map(function (e) {
            return format(
                '<a href="./api/attachments.ssjs?sub=%s&amp;msg=%s&amp;filename=%s" target="_blank">%s</a>',
                code, header.number, e, e
            );
        });
    }
    ret.type = msg.type;
    ret.body = msg.body;
    return ret;
}

function getMailBody(number) {

    var ret = {
        type: '',
        body: ''
    };

    number = Number(number);
    if (isNaN(number) || number < 0) return ret;

    var msgBase = new MsgBase('mail');
    if (!msgBase.open()) return ret;
    var header = msgBase.get_msg_header(false, number, false);
    if (header !== null && (header.to_ext == user.number || header.from_ext == user.number)) {
        const body = msgBase.get_msg_body(false, header);
        const pt_body = msgBase.get_msg_body(false, header, false, false, true, true);
        if (header.to_ext == user.number && (header.attr^MSG_READ)) {
            header.attr|=MSG_READ;
            msgBase.put_msg_header(false, number, header);
        }
    }
    msgBase.close();
    if (!body) return ret;

    var decoded = mimeDecode(header, body, 'mail');
    ret.type = decoded.type;
    ret.body = formatMessage(pt_body == body ? decoded.body : pt_body); // See above re: pt_body
    ret.inlines = decoded.inlines;
    ret.attachments = decoded.attachments;
    if (user.is_sysop) {
        ret.buttons = [
            format(xjs_eval(settings.web_components + 'twit-button.xjs', true), number, number, header.from, header.from_net_addr),
        ];
    }

    return ret;
}

function addTwit(str) {
    const f = new File(system.ctrl_dir + 'twitlist.cfg');
    if (!f.open('a')) {
        log(LOG_ERR, 'Failed to add ' + str + ' to twitlist');
        return;
    }
    f.writeln(str);
    f.close();
}

// Returns the user's signature, or an empty String
function getSignature() {
    var fn = format('%s/user/%04d.sig', system.data_dir, user.number);
    if (!file_exists(fn)) return '';
    var f = new File(fn);
    f.open('r');
    if (js.global.utf8_encode) {
    	var signature = utf8_encode(f.read());
    } else {
        var signature = ascii_str(f.read());
    }
    f.close();
    return signature;
}

// Post a messge to 'sub'
// Called by postNew/postReply, not directly
function postMessage(sub, header, body) {
    var ret = false;
    if (user.alias === settings.guest ||
        msg_area.sub[sub] === undefined ||
        !msg_area.sub[sub].can_post ||
        typeof header.to !== 'string' ||
        header.to === '' ||
        typeof header.from !== 'string' ||
        typeof header.subject !== 'string' ||
        typeof body !== 'string' ||
        body === ''
    ) {
        return ret;
    }
    try {
        if (msg_area.sub[sub].settings&SUB_NAME) {
            if (user.name === '') return ret;
            header.from = user.name;
        }
        body = lfexpand(body);
        var msgBase = new MsgBase(sub);
        if(msgBase.open()) {
			header.ftn_charset = "UTF-8 4";
			header.auxattr = MSG_HFIELDS_UTF8;
			ret = msgBase.save_msg(header, word_wrap(body));
			msgBase.close();
		}
    } catch (err) {
        log(err);
    }
    if (ret) user.posted_message();
    return ret;
}

// Post a message to the mail sub, if this user can do so
// Called by postNew/postReply, not directly
// The sender name for netmail of type 'net_type': the alias or the real name,
// per the NetMail "Use Aliases" settings, as the Terminal Server chooses it
function netmailFromName(net_type) {
    var settings = net_type === NET_FIDO ? msg_area.fido_netmail_settings : msg_area.inet_netmail_settings;
    if (net_type === NET_QWK
        || (settings & NMAIL_ALIAS)
        || (user.security.restrictions & UREST_REAL_NAME)
        || !user.name) {
        return user.alias;
    }
    return user.name;
}

function postMail(header, body) {
    // Lazy ARS checks; we could check the *type* of email being sent, I guess.
    if (user.security.restrictions&UREST_EMAIL || user.security.restrictions&UREST_SEND_NETMAIL) {
        return false;
    }
    if (typeof header.to !== 'string' || typeof header.subject !== 'string' || typeof body !== 'string') {
        return false;
    }
    var ret = false;
    if (user.number < 1 || user.alias === settings.guest) return ret;
    var na = header.to_net_type || netaddr_type(header.to_net_addr);
    header.to_net_type = na;
    if (na === NET_NONE) {
        var un = system.matchuser(header.to);
        if (un === 0) return false; // Should actually inform about this
        header.to_ext = un;
    } else {
        header.from = netmailFromName(na);
    }
    var msgBase = new MsgBase('mail');
    if (msgBase.open()) {
		header.ftn_charset = "UTF-8 4";
		header.auxattr = MSG_HFIELDS_UTF8;
        ret = msgBase.save_msg(header, lfexpand(body));
        msgBase.close();
    }
    if (ret) user.sent_email();
    return ret;
}

// Post a new (non-reply) message to 'sub'
function postNew(sub, to, subject, body) {
    if (typeof sub !== 'string' ||
        typeof to !== 'string' ||
        to === '' ||
        typeof subject !== 'string' ||
        subject === '' ||
        typeof body !== 'string' ||
        body === ''
    ) {
        return false;
    }
    var header = {
        to : to,
        from : user.alias,
        from_ext : user.number,
        subject : subject
    };
    if (sub === 'mail') {
	header.to_ext = system.matchuser(to);
	if (header.to_ext === 0)
		header.to_net_addr = header.to;
        return postMail(header, body);
    } else {
        return postMessage(sub, header, body);
    }
}

// Add a new message to 'sub' in reply to parent message 'pid'
function postReply(sub, body, pid) {
    var ret = false;
    if (typeof sub !== 'string' || typeof body !== 'string' || typeof pid !== 'number') return ret;
    try {
        var msgBase = new MsgBase(sub);
        msgBase.open();
        var pHeader = msgBase.get_msg_header(pid);
        msgBase.close();
        if (pHeader === null) return ret;
        // As in the Terminal Server, only the sysop may reply to anonymous mail
        if (sub === 'mail' && pHeader.attr&MSG_ANONYMOUS && !user.is_sysop) return ret;
        const own = pHeader.from == user.alias;
        hide_anonymous_sender(sub, pHeader);
        var header = {
            to: own ? pHeader.to : pHeader.from,
            from: user.alias,
            from_ext: user.number,
            subject: pHeader.subject,
            thread_id: pHeader.thread_id === undefined ? pHeader.number : pHeader.thread_id,
            thread_back: pHeader.number,
        };
        if (sub === 'mail') {
            if (!own && pHeader.replyto_net_type && system.check_netmail_addr(pHeader.replyto_net_addr)) {
                header.to_net_addr = pHeader.replyto_net_addr;
            } else if (typeof pHeader.from_net_addr !== 'undefined') {
                header.to_net_addr = pHeader.from_net_addr;
                header.to_net_type = pHeader.from_net_type;
            }
            ret = postMail(header, body);
        } else {
            ret = postMessage(sub, header, body);
        }
    } catch (err) {
        log(err);
    }
    return ret;
}

function postPoll(sub, subject, votes, results, answers, comments) {

    if (user.alias == settings.guest || user.security.restrictions&UREST_VOTE) return false;
    if (typeof msg_area.sub[sub] === 'undefined' || !msg_area.sub[sub].can_post) return false;
    if (typeof subject !== 'string' || subject.length < 1) return false;
    if (!Array.isArray(answers) || answers.length < 2) return false;

    votes = parseInt(votes);
    if (isNaN(votes) || votes < 1 || votes > 15) return false;
    if (votes > answers) votes = answers;

    results = parseInt(results);
    if (isNaN(results) || results < 0 || results > 3) return false;

    var header = {
        attr: MSG_POLL,
        subject: subject.substr(0, LEN_TITLE),
        from: msg_area.sub[sub].settings&SUB_AONLY ? 'Anonymous' : (msg_area.sub[sub].settings&SUB_NAME ? user.name : user.alias),
        from_ext: user.number,
        to: 'All',
        field_list: [],
        auxattr: (results<<POLL_RESULTS_SHIFT) | MSG_HFIELDS_UTF8,
        votes: votes
    };

    if (Array.isArray(comments)) {
        comments.forEach(function (e) {
            header.field_list.push({
                type: SMB_COMMENT,
                data: e.substr(0, LEN_TITLE),
            });
        });
    }

    answers.forEach(function (e) {
        header.field_list.push({
            type: SMB_POLL_ANSWER,
            data: e.substr(0, LEN_TITLE),
        });
    });

    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return false;
    var ret = msgBase.add_poll(header);
    msgBase.close();

    if (ret) user.posted_message();
    return ret;

}

// Delete a message if
// - This is the mail sub, and the message was sent by or to this user
// - This is another sub on which the user is an operator
function deleteMessage(sub, number) {
    number = parseInt(number);
    if (msg_area.sub[sub] === undefined && sub !== 'mail') return false;
    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return false;
    var header = msgBase.get_msg_header(number);
    if (header === null) return false;
    if (sub === 'mail' && (header.to_ext == user.number || header.from_ext == user.number)) {
        var ret = msgBase.remove_msg(number);
    } else if (sub !== 'mail' && msg_area.sub[sub].is_operator) {
        var ret = msgBase.remove_msg(number);
    } else {
        var ret = false;
    }
    msgBase.close();
    return ret;
}

function deleteMail(numbers) {
    if (numbers === undefined || !Array.isArray(numbers)) return false;
    var msgBase = new MsgBase('mail');
    if (!msgBase.open()) return false;
    numbers.forEach(function (e) {
        e = parseInt(e);
        if (isNaN(e) || e < msgBase.first_msg || e > msgBase.last_msg) return;
        var header = msgBase.get_msg_header(e);
        if (header === null) return;
        if (header.to_ext == user.number || header.from_ext == user.number) {
            msgBase.remove_msg(e);
        }
    });
    msgBase.close();
    return true;
}

function voteMessage(sub, number, up) {
    if (typeof msg_area.sub[sub] === 'undefined' && sub !== 'mail') return false;
    if (user.alias == settings.guest || user.security.restrictions&UREST_VOTE) return false;
    if (msg_area.sub[sub].settings&SUB_NOVOTING) return false;
    number = parseInt(number);
    if (isNaN(number)) return false;
    up = parseInt(up);
    if (isNaN(up) || up < 0 || up > 1) return false;
    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return false;
    var header = msgBase.get_msg_header(number);
    if (header === null || header.attr&MSG_POLL) {
        msgBase.close();
        return false;
    }
    var uv = msgBase.how_user_voted(header.number, msgBase.cfg.settings&SUB_NAME ? user.name : user.alias);
    if (uv === 0) {
        var vh = {
            from: msgBase.cfg.settings&SUB_NAME ? user.name : user.alias,
            from_ext: user.number,
            from_net_type: NET_NONE,
            thread_back: header.number,
            attr: up ? MSG_UPVOTE : MSG_DOWNVOTE,
        };
        var ret = msgBase.vote_msg(vh);
    }
    msgBase.close();
    return ret;
}

function submitPollAnswers(sub, number, answers) {
    if (typeof msg_area.sub[sub] === 'undefined') return false;
    if (msg_area.sub[sub].settings&SUB_NOVOTING) return false;
    if (user.alias == settings.guest || user.security.restrictions&UREST_VOTE) return false;
    number = parseInt(number);
    if (isNaN(number)) return false;
    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return false;
    var ret = false;
    var header = msgBase.get_msg_header(number);
    if (header !== null && header.attr&MSG_POLL && !(header.auxattr&POLL_CLOSED) && answers.length > 0 && (answers.length <= header.votes || (answers.length == 1 && header.votes == 0))) {
        var uv = msgBase.how_user_voted(number, msgBase.cfg.settings&SUB_NAME ? user.name : user.alias);
        if (uv === 0) {
            var a = 0;
            answers.forEach(function (e) {
                e = parseInt(e);
                if (isNaN(e) || e < 0 || e > 15) return;
                a|=(1<<e);
            });
            ret = msgBase.vote_msg({
                from: msgBase.cfg.settings&SUB_NAME ? user.name : user.alias,
                from_ext: user.number,
                from_net_type: NET_NONE,
                thread_back: number,
                attr: MSG_VOTE,
                votes: a,
            });
        }
    }
    msgBase.close();
    return ret;
}

// Deuce's URL-ifier
function linkify(body) {
    urlRE = /(?:https?|ftp|telnet|ssh|gopher|rlogin|news):\/\/[^\s'"'<>()]*|[-\w.+]+@(?:[-\w]+\.)+[\w]{2,6}/gi;
    body = body.replace(urlRE, function (str) {
        var ret = '';
        var p = 0;
        var link = str.replace(/\.*$/, '');
        var linktext = link;
        if (link.indexOf('://') === -1) link = 'mailto:' + link;
        return ('<a class="ulLink" href="' + link + '">' + linktext + '</a>' + str.substr(linktext.length));
    });
    return body;
}

// Somewhat modified version of Deuce's "magical quoting stuff" from v3
function quotify(body) {

    var blockquote_start = '<blockquote>';
    var blockquote_end = '</blockquote>';

    var quote_depth=0;
    var prefixes = [];

    const ret = body.split(/\r?\n/).reduce(function (a, c) {
        var line = '';
        var line_prefix = '';
        var m = c.match(/^((?:\s?[^\s]{0,3}&gt;\s?)+)/);
        if (m !== null) {
            var p;
            var broken = false;            
            var new_prefixes = m[1].match(/\s?[^\s]{0,3}&gt;\s?/g);
            line = c;
            // If the new length is smaller than the old one, close the extras
            for (p = new_prefixes.length; p < prefixes.length; p++) {
                if (quote_depth < 1) continue;
                line_prefix = line_prefix + blockquote_end;
                quote_depth--;
            }
            for (p in new_prefixes) {
                // Remove prefix from start of line
                line = line.substr(new_prefixes[p].length);
                if (prefixes[p] === undefined) {
                    /* New depth */
                    line_prefix = line_prefix + blockquote_start;
                    quote_depth++;
                } else if (broken) {
                    line_prefix = line_prefix + blockquote_start;
                    quote_depth++;
                } else if (prefixes[p].replace(/^\s*(.*?)\s*$/, '$1') != new_prefixes[p].replace(/^\s*(.*?)\s*$/, '$1')) {
                    // Close all remaining old prefixes and start one new one
                    for (var o = p; o < prefixes.length && o < new_prefixes.length; o++) {
                        if (quote_depth > 0) {
                            line_prefix = blockquote_end + line_prefix;
                            quote_depth--;
                        }
                    }
                    line_prefix = blockquote_start + line_prefix;
                    quote_depth++;
                    broken = true;
                }
            }
            prefixes = new_prefixes.slice();
            line = line_prefix + line;
        } else {
            for (p = 0; p < prefixes.length; p++) {
                if (quote_depth < 1) continue;
                line_prefix = line_prefix + blockquote_end;
                quote_depth--;
            }
            prefixes = [];
            line = line_prefix + c;
        }
        return a + line + '\r\n';
    }, '');

    if (quote_depth !== 0) {
        for (;quote_depth > 0; quote_depth--) {
            ret += blockquote_end;
        }
    }

    return ret.replace(/\<\/blockquote\>\r\n<blockquote\>/g, '\r\n');

}

// Format message body for the web
function formatMessage(body, ansi, exascii) {

    // Workaround for html_encode(body, true, false, false, false);
    // which causes a crash if body is empty
    if (body === '') return body;

    if (typeof ansi === 'boolean' && ansi) {

        body = html_encode(body, true, false, true, true);
        body = body.replace(/\r?\n+(<\/span>)?$/,'$1');
        body = linkify(body);

        // Get the last line
        var body_m = body.match(/\n([^\n]*)$/);
        if (body_m !== null) {
            body = '<pre>'+body;
            body_m[1] = body_m[1].replace(/&[^;]*;/g,".");
            body_m[1] = body_m[1].replace(/<[^>]*>/g,"");
            var lenremain = 80 - body_m[1].length;
            while (lenremain > 0) {
                body += '&nbsp;';
                lenremain--;
            }
            body += '</pre>';
        } else {
            /* If we couldn't get the last line, add a line of 80 columns */
            var line = "";
            for (n = 0; n < 80; n++) {
                line += '&nbsp;';
            }
            body = '<pre>' + body + line + "</pre>";
        }

    } else {

        // Strip CTRL-A
        body = body.replace(/\1./g,'');
        // Strip ANSI
        body = body.replace(/\x1b\[[\x30-\x3f]*[\x20-\x2f]*[\x40-\x7e]/g,'');
        body = body.replace(/\x1b[\x40-\x7e]/g,'');
        // Strip unprintable control chars (NULL, BEL, DEL, ESC)
        body = body.replace(/[\x00\x07\x1b\x7f]/g,'');

        // Format for the web
        body = word_wrap(body, body.length);
        body = html_encode(body, exascii, false, false, false);
        body = quotify(body);
        body = linkify(body);
        body = body.replace(/\r\n$/,'');
        body = body.replace(/(\r?\n)/g, "<br>$1");

    }

    return body;

}

function setScanCfg(sub, cfg) {

    var opts = [
        0,
        SCAN_CFG_NEW,
        SCAN_CFG_YONLY
    ];

    if (msg_area.sub[sub] === undefined) return false;

    cfg = parseInt(cfg);
    if (isNaN(cfg) || cfg < 0 || cfg > 2) return false;

    if (cfg === 2) opts[cfg]|=SCAN_CFG_NEW;

    msg_area.sub[sub].scan_cfg = opts[cfg];
    return true;

}

// Bump when the structure built by buildMessageThreads() changes
var THREAD_CACHE_VERSION = 2;

// A sub's threads are cached in data/webv4/threads/<code>.json, keyed on
// the state of the message base files: the first line is the key, the rest
// is the threads object. Nothing per-user is cached (see countUnread()), so
// anonymous senders are hidden after the threads are read (see
// getMessageThreads()).
function threadCache(sub, max) {
    const base = msg_area.sub[sub].data_dir + msg_area.sub[sub].code.toLowerCase();
    const dir = system.data_dir + 'webv4/threads/';
    const fn = dir + msg_area.sub[sub].code.toLowerCase() + '.json';
    const mtime = [file_date(base + '.shd'), file_date(base + '.sid')];
    const key = [
        THREAD_CACHE_VERSION,
        max || 0,
        settings.forum_no_spam ? 1 : 0,
        mtime[0], file_size(base + '.shd'),
        mtime[1], file_size(base + '.sid'),
    ].join(' ');
    // File times have one-second resolution (and hosts sharing the base
    // may disagree on the time), so a base modified within the last few
    // seconds could change again without changing the key
    const age = time() - Math.max(mtime[0], mtime[1]);

    return {
        read: function () {
            const f = new File(fn);
            if (!f.open('r')) return null;
            var threads = null;
            try {
                if (f.readln() === key) threads = JSON.parse(f.read());
            } catch (err) {
                threads = null;
            }
            f.close();
            if (!threads || !threads.thread || !threads.order) return null;
            return threads;
        },
        write: function (threads) {
            if (age < 5) return;
            if (!file_isdir(dir) && !mkpath(dir)) return;
            // Remove temporary files left by writes that never finished
            directory(fn + '.*.tmp').forEach(function (e) {
                if (time() - file_date(e) > 600) file_remove(e);
            });
            const tmp = fn + '.' + Date.now() + '.' + random(1000000) + '.tmp';
            const f = new File(tmp);
            if (!f.open('w')) return;
            // One thread at a time: a single JSON.stringify() of a large
            // sub's threads can exhaust the JS heap
            f.writeln(key);
            f.write('{"thread":{');
            var first = true;
            for (var t in threads.thread) {
                f.write((first ? '' : ',') + JSON.stringify(t) + ':' + JSON.stringify(threads.thread[t]));
                first = false;
            }
            f.write('},"order":' + JSON.stringify(threads.order) + '}');
            const ok = f.error === 0;
            f.close();
            if (!ok) {
                file_remove(tmp);
                return;
            }
            if (!file_rename(tmp, fn)) {
                // Windows won't rename over an existing file
                file_remove(fn);
                if (!file_rename(tmp, fn)) file_remove(tmp);
            }
        },
    };
}

function countUnread(sub, threads) {
    if (!is_user()) return;
    const scan_ptr = msg_area.sub[sub].scan_ptr;
    for (var t in threads.thread) {
        var thread = threads.thread[t];
        thread.unread = 0;
        for (var m in thread.messages) {
            if (thread.messages[m].number > scan_ptr) thread.unread++;
        }
    }
}

function getMessageThreads(sub, max) {

    if (msg_area.sub[sub] === undefined || !msg_area.sub[sub].can_read) {
        return { thread: {}, order: [] };
    }

    const cache = threadCache(sub, max);
    var threads = cache.read();
    if (!threads) {
        threads = buildMessageThreads(sub, max);
        if (!threads) return { thread: {}, order: [] };
        cache.write(threads);
    }
    countUnread(sub, threads);
    for (var t in threads.thread) {
        for (var m in threads.thread[t].messages) {
            hide_anonymous_sender(sub, threads.thread[t].messages[m]);
        }
    }
    lastMessageThreads = { sub: sub, max: max, threads: threads };
    return threads;

}

// The threads most recently returned by getMessageThreads(), for
// getPollTally(); callers may modify them, so they are not returned again
var lastMessageThreads = null;

// A poll's tally, from the sub's threads (get_msg_header() doesn't provide it)
function getPollTally(sub, number) {
    const last = lastMessageThreads;
    const threads = (last && last.sub === sub && last.max === settings.max_messages)
        ? last.threads
        : getMessageThreads(sub, settings.max_messages);
    for (var t in threads.thread) {
        var msg = threads.thread[t].messages[number];
        if (msg !== undefined) return msg.tally || [];
    }
    return null;
}

// Returns null if the sub's message base can't be opened
function buildMessageThreads(sub, max) {

    var threads = {
        thread: {},
        order: [],
    };
    var subjects = {};

    function addToThread(thread_id, header, subject) {
        if (subject !== undefined) subjects[subject] = thread_id;
        if (header.when_written_time > threads.thread[thread_id].newest) {
            threads.thread[thread_id].newest = header.when_written_time;
        }
        threads.thread[thread_id].messages[header.number] = {
            attr: header.attr,
            auxattr: header.auxattr,
            number: header.number,
            from: header.is_utf8 ? header.from : utf8_encode(header.from),
            from_ext: header.from_ext,
            from_net_addr: header.from_net_addr,
            to: header.is_utf8 ? header.to : utf8_encode(header.to),
            when_written_time: header.when_written_time,
            upvotes: (header.attr&MSG_POLL ? 0 : (header.upvotes || 0)),
            downvotes: (header.attr&MSG_POLL ? 0 : (header.downvotes || 0)),
            is_utf8: header.is_utf8
        };
        if (header.attr&MSG_POLL) {
            header.field_list.sort(function (a, b) {
                if (a.type === 0x62) return -1;
                if (b.type === 0x62) return 1;
                return 0;
            });
            threads.thread[thread_id].messages[header.number].poll_comments = [];
            threads.thread[thread_id].messages[header.number].poll_answers = [];
            header.field_list.forEach(function (e) {
                if (e.type === SMB_COMMENT) {
                    threads.thread[thread_id].messages[header.number].poll_comments.push(e);
                } else if (e.type === SMB_POLL_ANSWER) {
                    threads.thread[thread_id].messages[header.number].poll_answers.push(e);
                }
            });
            threads.thread[thread_id].messages[header.number].votes = header.votes;
            threads.thread[thread_id].messages[header.number].tally = header.tally || [];
            threads.thread[thread_id].messages[header.number].subject = header.subject;
        } else {
            threads.thread[thread_id].votes.up += (header.upvotes || 0);
            threads.thread[thread_id].votes.down += (header.downvotes || 0);
        }
    }

    // The newest 'count' messages, in ascending number order
    function getSomeMessageHeaders(msgBase, count) {
        const index = msgBase.get_index() || [];
        const newest = [];
        for (var i = index.length - 1; i >= 0 && newest.length < count; i--) {
            if (index[i].attr&(MSG_DELETE|MSG_VOTE)) continue;
            var header = msgBase.get_msg_header(index[i].number);
            if (header === null || header.attr&MSG_DELETE) continue;
            if (settings.forum_no_spam && is_spam(header)) continue;
            newest.push(header);
        }
        var headers = {};
        for (var n = newest.length - 1; n >= 0; n--) {
            headers[newest[n].number] = newest[n];
        }
        return headers;
    }

    var msgBase = new MsgBase(sub);
    if (!msgBase.open()) return null;
    if ((typeof max == 'number' && max > 0) || typeof msgBase.get_all_msg_headers != 'function') {
        var headers = getSomeMessageHeaders(msgBase, max);
    } else {
        var headers = msgBase.get_all_msg_headers();
    }
    msgBase.close();
    if (!headers) return null;

    Object.keys(headers).forEach(function (h) {

        if (headers[h] === null || headers[h].attr&MSG_DELETE) {
            delete headers[h];
            return;
        }

        if (settings.forum_no_spam && is_spam(headers[h])) {
            delete headers[h];
            return;
        }

        if (sub === 'mail' &&
            headers[h].to !== user.alias &&
            headers[h].to !== user.name &&
            headers[h].to_ext !== user.number &&
            headers[h].from !== user.alias &&
            headers[h].from !== user.name &&
            headers[h].from_ext !== user.number
        ) {
            delete headers[h];
            return;
        }

        var subject = headers[h].subject.replace(/^(re:\s*)*/ig, '');

        if (subjects[subject] !== undefined) {
            addToThread(subjects[subject], headers[h]);
        } else if (headers[h].thread_id !== 0) {
            if (threads.thread[headers[h].thread_id] === undefined) {
                threads.thread[headers[h].thread_id] = {
                    id: headers[h].thread_id,
                    newest: 0,
                    subject: headers[h].subject,
                    messages: {},
                    votes: {
                        up: 0,
                        down: 0
                    },
                    unread: 0
                };
            }
            addToThread(headers[h].thread_id, headers[h], subject);
        } else if (headers[h].thread_back !== 0) {
            if (threads.thread[headers[h].thread_back] !== undefined) {
                addToThread(headers[h].thread_back, headers[h], subject);
            } else {
                var threaded = false;
                for (var t in threads.thread) {
                    if (threads.thread[t].messages[headers[h].thread_back] !== undefined) {
                        addToThread(t, headers[h], subject);
                        threaded = true;
                        break;
                    }
                }
                if (!threaded) {
                    threads.thread[headers[h].thread_back] = {
                        id: headers[h].thread_back,
                        newest: 0,
                        subject: headers[h].subject,
                        messages: {},
                        votes: {
                            up: 0,
                            down: 0
                        },
                        unread: 0
                    };
                    addToThread(headers[h].thread_back, headers[h], subject);
                }
            }
        } else {
            threads.thread[headers[h].number] = {
                id: headers[h].number,
                newest: 0,
                subject: headers[h].subject,
                messages: {},
                votes: {
                    up: 0,
                    down: 0
                },
                unread: 0
            };
            addToThread(headers[h].number, headers[h], subject);
        }

        delete headers[h];

    });

    threads.order = Object.keys(threads.thread).sort(function (a, b) {
        return threads.thread[b].newest - threads.thread[a].newest;
    });

    return threads;

}

function getMessageThread(sub, thread, count, after, reload) {

    thread = parseInt(thread, 10);
    if (isNaN(thread)) return [];
    count = parseInt(count, 10);
    if (isNaN(count)) return [];

    const t = getMessageThreads(sub, settings.max_messages).thread[thread];
    const mkeys = Object.keys(t.messages);
    var m; // Current message
    var r = 0; // Messages returned
    var n = 0; // Index into t.messages
    if (after) {
        var i = mkeys.indexOf(after);
        if (reload) {
            if (i >= 0) count += i + 1;
        } else {
            if (i < 0) return [];
            n = i + 1;
        }
    }

    const msgBase = new MsgBase(sub);

    return function threadIterator() {
        if (r >= count || n >= mkeys.length) {
            if (msgBase.is_open) msgBase.close();
            return null; // Done
        }
        if (!msgBase.is_open && !msgBase.open()) {
            throw new Error('Failed to open ' + sub);
        }
        m = t.messages[mkeys[n]];
        const body = msgBase.get_msg_body(m.number);
        if (body === null) {
            n++;
            return threadIterator();
        }
        if (r == 0) m.subject = t.subject;
        m.body = formatMessage(body);
        n++;
        r++;
        return m;
    }

}

function cleanSubject(subject) {
    return subject.replace(/^(re:\s*)*/ig, '');
}

var forum = {

    getThreadList: function getThreadList(sub) {

        const threads = {};
        const subjects = {}; // Map of "clean" subjects to threads
        const messages = {}; // Map of messsage numbers to threads

        function addThread(h, s) {
            threads[h.thread_id] = {
                first_message: {
                    from: h.from,
                    from_net_addr: h.from_net_addr,
                    from_net_type: h.from_net_type,
                    tags: h.tags,
                    to: h.to,
                    to_net_addr: h.to_net_addr,
                    to_net_type: h.to_net_type,
                    subject: h.subject,
                    when_written_time: h.when_written_time,
                },
                messages: 1,
                votes: {
                    parent: {
                        up: h.upvotes,
                        down: h.downvotes,
                    },
                    total: {
                        up: h.upvotes,
                        down: h.downvotes,
                    }
                }
            };
            subjects[s] = h.thread_id;
            messages[h.thread_id] = h.thread_id;
        }

        function addToThread(t, h, s, m) {
            threads[t].messages++;
            threads[t].last_message = {
                from: h.from,
                when_written_time: h.when_written_time,
            };
            threads[t].votes.total.up += h.upvotes;
            threads[t].votes.total.down += h.downvotes;
            if (subjects[s] === undefined) subjects[s] = t;
            messages[m] = t;
        }

        const mb = new MsgBase(sub);
        if (!mb.open()) return threads;
        const headers = mb.get_all_msg_headers();
        mb.close();

        var s; // "clean" subject of current message
        for (var h in headers) {
            if (headers[h] === null) continue; // Unnecessary? Does get_all_message_headers exclude empty slots?
            if (headers[h].attr&MSG_DELETE) continue;
            hide_anonymous_sender(sub, headers[h]);
            s = cleanSubject(headers[h].subject);
            // If we don't yet have a thread for this message's thread_id:
            if (threads[headers[h].thread_id] === undefined) {
                // If this message's thread_id points to a message that belongs to another thread:
                if (messages[headers[h].thread_id] !== undefined) {
                    // The record in messages[] for that message tells us which thread it belongs to
                    addToThread(messages[headers[h].thread_id], headers[h], s, h);
                // If this message's "clean" subject has been seen before:
                } else if (subjects[s] !== undefined) {
                    // The record in subjects[] for this subject tells us which thread shares this subject
                    addToThread(subjects[s], headers[h], s, h);
                // This is the first message in a new thread
                } else {
                    addThread(headers[h], s);
                }
            // We have a thread for this message's thread_id:
            } else {
                addToThread(headers[h].thread_id, headers[h], s, h);
            }
        }

        return threads;

    },

    getThread: function getThread(sub, id, onMessage) {

        id = parseInt(id, 10);
        if (isNaN(id) || id < 0) return;

        const mb = new MsgBase(sub);
        if (!mb.open()) return;

        if (id < mb.first_msg || id > mb.last_msg) {
            mb.close();
            return;
        }
        
        var b;
        var s;
        const subjects = [];
        const messages = [];

        const headers = mb.get_all_msg_headers();
        
        for (var h in headers) {

            if (headers[h] === null) continue; // Unnecessary? Does get_all_message_headers exclude empty slots?
            if (headers[h].attr&MSG_DELETE) continue;
            hide_anonymous_sender(sub, headers[h]);

            s = cleanSubject(headers[h].subject);
            if (headers[h].thread_id !== id && messages.indexOf(headers[h].thread_id) < 0 && subjects.indexOf(s) < 0) continue;
            messages.push(parseInt(h, 10));
            if (subjects.indexOf(s) < 0) subjects.push(s);

            b = mb.get_msg_body(parseInt(h, 10));
            if (b === null) continue; // Not sure if this is a holdover from early vote msg days. Is body ever null on a real message?

            onMessage({
                body: b, // Do we use formatMessage here, or let the browser handle that? Leaning toward client-side formatting.
                from: headers[h].from,
                from_net_addr: headers[h].from_net_addr,
                from_net_type: headers[h].from_net_type,
                number: parseInt(h, 10),
                subject: headers[h].subject,
                tags: headers[h].tags,
                thread_id: headers[h].thread_id, // for debug; remove this line at some point
                thread_back: headers[h].thread_back,
                thread_next: headers[h].thread_next,
                thread_first: headers[h].thread_first,
                to: headers[h].to,
                to_net_addr: headers[h].to_net_addr,
                to_net_type: headers[h].to_net_type,
                votes: {
                    up: headers[h].upvotes,
                    down: headers[h].downvotes,
                },
                when_written_time: headers[h].when_written_time,
            });

        }

        mb.close();

    }

};

forum;