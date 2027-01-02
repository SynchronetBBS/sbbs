/* Synchronet node class. Use sbbs_api.h when the node is not needed. */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This program is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU General Public License				*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU General Public License for more details: gpl.txt or			*
 * http://www.fsf.org/copyleft/gpl.html										*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#ifndef SBBS_H_
#define SBBS_H_

#include "sbbs_api.h"

#define SAFECOPY_UTF8(dst, src) do { if(utf8_str_is_valid(src)) utf8_strlcpy(dst, src, sizeof dst); else SAFECOPY(dst, src); } while(0)

#if defined(__cplusplus)
#include "ansi_parser.h"
extern "C" {
/*
 * MSVC (correctly) warns that flexible arrays are not part of C++
 * Since these are used in this header, disable the warning
 */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4200)
#endif
#include "sftp.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}
#endif

/* Synchronet Node Instance class definition */
#if defined(__cplusplus) && defined(JAVASCRIPT)

#include "cached_mail_count.h"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <unordered_map>

// How a Terminal Server client is connected
enum class term_transport { telnet, rlogin, ssh, raw };

// What telnet_gate() has connected the user to: GATEWAY_* in sbbsdefs.js, so don't renumber
enum class term_gateway { none = 0, telnet = 1, rlogin = 2, raw = 3 };

struct term_transport_info {
	const char* name;               // for client.protocol, bbs.connection and the user record: don't change
	ushort      node_connection;    // NODE_CONNECTION_*
};
const term_transport_info& get_transport_info(term_transport);
unsigned count_set_bits(long val);

class Terminal;
struct lightbar;
struct marquee;
struct hint_field;

enum marquee_style {
	MARQUEE_LOOP,       // right to left, the start following the end in after a gap
	MARQUEE_BOUNCE,     // back and forth
	MARQUEE_TICKER,     // right to left, leaving the field before coming back in at the right
};

enum sftp_dir_tree {
	SFTP_DTREE_FULL,
	SFTP_DTREE_SHORT,
	SFTP_DTREE_VIRTUAL
};

typedef struct sftp_dirdes {
	bool is_static;
	enum sftp_dir_tree tree;
	union {
		struct {
			int lib;
			int dir;
			int32_t idx;
		} filebase;
		struct {
			int32_t idx;
			void *mapping;
		} rootdir;
	} info;
} *sftp_dirdescriptor_t;

typedef struct sftp_filedes {
	char *local_path;    // Needed to get size and record transfer
	uint32_t idx_offset; // TODO: Not needed?  idx_number is likely better
	uint32_t idx_number; // Used when recording transfer
	int fd;              // File descriptor
	int dir;             // Used to record the transfer and to indicate if it's a filebase file
	bool created;        // Basically indicates it's an "upload"
} *sftp_filedescriptor_t;

#define TIMEOUT_MUTEX_FILE      (12 * 60 * 60)

#define PROGRESS_INTERVAL 500 // milliseconds between progress meter updates

class sbbs_t
{

public:

	sbbs_t(ushort node_num, union xp_sockaddr *addr, size_t addr_len, const char* host_name, SOCKET
		,scfg_t*, char* text[], client_t* client_info, bool is_event_thread = false);
	sbbs_t(const qwkjob_host_t*, scfg_t*, const char* temp_dir);
	~sbbs_t();

	bbs_startup_t*	startup;
	const qwkjob_host_t* job_host = nullptr;
	qwkjob_host_t	js_qwkjob_host{};	// for this instance's scripts
	bbs_startup_t	job_startup{};

	bool	init(void);
	bool	init_job(uint usernum);
	bool	alloc_area_arrays(void);
	bool	terminated = false;

	client_t client{};
	std::atomic<SOCKET> client_socket{INVALID_SOCKET};
	std::atomic<SOCKET> client_socket_dup{INVALID_SOCKET};
	union xp_sockaddr	client_addr{};
	char	client_name[128]{};
	char	client_ident[128]{};
	char	client_ipaddr[INET6_ADDRSTRLEN]{};
	char	local_addr[INET6_ADDRSTRLEN]{};
	struct ssh_node *ssh = nullptr;
	std::string ssh_banner;	// Listener messages deferred until the SSH shell is ready
	std::atomic<bool> ssh_io_ready{false};
	bool init_ssh();
	bool answer_ssh();
	bool drain_ssh(int timeout);
	bool close_ssh_shell(bool keep_sftp);
	void stop_ssh();
	void free_ssh();
	int ssh_write(const uint8_t *, size_t);
	bool write_sftp_channel(const uint8_t *, size_t);
	int ssh_read(uint8_t *, size_t, bool &activity);
	sftps_state_t sftp_state = nullptr;
	user_t sftp_user{}; // Authenticated SFTP principal for paths and access checks.
	char *sftp_cwd = nullptr;
#define NUM_SFTP_FILEDES 10
	sftp_filedescriptor_t sftp_filedes[NUM_SFTP_FILEDES] {};
#define NUM_SFTP_DIRDES 4
	sftp_dirdescriptor_t sftp_dirdes[NUM_SFTP_DIRDES] {};

	std::atomic<bool> ssh_mode{false};
	std::atomic<bool> term_output_disabled{};
	std::atomic<SOCKET> passthru_socket{INVALID_SOCKET};
	std::atomic<bool> passthru_socket_active{false};
	void   passthru_socket_activate(bool);
	std::atomic<bool> passthru_thread_running{false};

	scfg_t	cfg{};
	struct mqtt* mqtt = nullptr;
	Terminal *term{nullptr};
	std::atomic<uint32_t> input_term_flags{0}; // term's flags, for the input thread (which must not use 'term')

	int 	rioctl(ushort action); // remote i/o control
	std::atomic<bool> rio_abortable{false};

	RingBuf	inbuf{};
	RingBuf	outbuf{};
	bool	WaitForOutbufEmpty(int timeout) { return WaitForEvent(outbuf.empty_event, timeout) == WAIT_OBJECT_0; }
	bool	WaitForOutbufDrained(int timeout);	// outbuf empty *and* output_thread's linear buffer transmitted
	bool	flush_output(int timeout) { return online && WaitForOutbufEmpty(timeout); }
	HANDLE	input_thread=nullptr;
	pthread_mutex_t	input_thread_mutex;
	std::atomic<bool> input_thread_mutex_created{false};

	#define OUTCOM_RETRY_DELAY		80		// milliseconds
	int		outcom_max_attempts =	1000;	// 80 seconds
	int 	_outcom(uchar ch); 	   // send character, without retry (on buffer full condition)
	int		outcom(uchar ch);		// send character, with retry
	bool	outcom_all(const uchar* buf, size_t len); // send all, uninterrupted by other output, with retry
	int 	incom(unsigned int timeout=0);		   // receive character
	int 	kbincom(unsigned int timeout=0);	   // " " or return keyboard buffer
	int		translate_input(int ch);
	void	translate_input(uchar* buf, size_t);

	void	spymsg(const char *msg);		// send message to active spies

	int		putcom(const char *str, size_t len=0);  // Send string
	void	hangup(bool keep_sftp = false);
	void	wait_for_sftp();

	uchar	telnet_local_option[0x100]{};
	uchar	telnet_remote_option[0x100]{};
	/* A request_telnet_opt() request sent to the client and not yet answered */
	struct telnet_request {
		std::atomic<uchar> ack{0};	// the answer that would agree to it, 0 if none is pending
		int64_t sent = 0;			// when (xp_fast_timer64_ms)
	};
	telnet_request telnet_local_pending[0x100];
	telnet_request telnet_remote_pending[0x100];
	std::mutex telnet_opt_mutex;	// for the options, their pending requests, and telnet_user
	bool	telnet_opt_answered(uchar cmd, uchar opt);
	/* Telnet commands for output_thread() to send, between other output */
	std::string telnet_cmd_queue;
	std::mutex telnet_cmd_queue_mutex;
	std::atomic<bool> telnet_cmd_queued{false};
	bool	queue_telnet_cmd(const std::string& cmd);
	void	send_telnet_cmd(uchar cmd, uchar opt);
	bool	request_telnet_opt(uchar cmd, uchar opt, unsigned waitforack=0);

	uchar	telnet_cmd[256]{};
	uint	telnet_cmdlen = 0;
	uint	telnet_cmd_overflow = 0;	/* Bytes discarded of a sub-negotiation too long for telnet_cmd */
	uint	telnet_cmds_received = 0;
	std::atomic<term_gateway> gateway{term_gateway::none};
	std::atomic<bool> telnet_passthru{false};	/* The user's Telnet commands are for the remote system (TG_PASSTHRU) */
	uint	telnet_mode(void);	/* TELNET_MODE_*, for scripts */
	/* 	input_thread() writes to these variables: */
	uchar	telnet_last_rxch = 0;
	char	telnet_location[128]{};
	char	telnet_terminal[TELNET_TERM_MAXLEN+1]{};
	char	telnet_user[LEN_ALIAS+1]{};	/* User name sent by the client (USER environment variable) */
	std::atomic<int> telnet_rows{0};
	std::atomic<int> telnet_cols{0};
	std::atomic<int> telnet_speed{0};

	xpevent_t	telnet_ack_event;

	time_t	event_time = 0;				// Time of next exclusive event
	const char*	event_code = "";			// Internal code of next exclusive event
	bool	is_event_thread = false;
	std::atomic<bool> event_thread_running{false};
	std::atomic<bool> event_thread_stop{false};	// Stop the events thread after its current event (recycle/shutdown)
	std::atomic<bool> output_thread_running{false};
	std::atomic<bool> output_thread_busy{false};	// output_thread has data in its linear buffer not yet sent
	std::atomic<bool> input_thread_running{false};
	std::atomic<bool> terminate_output_thread{false};
	char*	event_running_filename(char* str, size_t sz, int event) {
		snprintf(str, sz, "%sevent.%s.running", cfg.data_dir, cfg.event[event]->code);
		return str;
	}

	JSRuntime*		js_runtime = nullptr;
	JSContext*		js_cx = nullptr;
	JSObject*		js_glob = nullptr;
	JSRuntime*		js_hotkey_runtime = nullptr;
	JSContext*		js_hotkey_cx = nullptr;
	JSObject*		js_hotkey_glob = nullptr;
	js_callback_t	js_callback{};
	int				js_execfile(const char *fname, const char* startup_dir = NULL
						,JSObject* scope = NULL, JSContext* cx = NULL, JSObject* glob = NULL);
	int				js_execxtrn(const char *fname, const char* startup_dir);
	JSContext*		js_init(JSRuntime**, JSObject**, const char* desc);
	void			js_cleanup(void);
	bool			js_create_user_objects(JSContext*, JSObject* glob);

	char	syspage_semfile[MAX_PATH+1]{};	/* Sysop page semaphore file */
	char 	menu_dir[128]{};	/* Over-ride default menu dir */
	char 	menu_file[128]{};	/* Over-ride menu file */

	user_t	useron{}; 		/* User currently online */
	node_t	thisnode{};		/* Node information */
	smb_t	smb{};			/* Currently active message base */
	link_list_t smb_list{};
#define SMB_STACK_PUSH	true
#define SMB_STACK_POP	false
	int 	smb_stack(smb_t* smb, bool push);

	enum { user_not_logged_in, user_registering, user_logged_in, user_logged_on } user_login_state{};
	bool	useron_is_guest() { return user_is_guest(&useron); }
	bool	useron_is_sysop() { return user_is_sysop(&useron) || (sys_status & SS_TMPSYSOP); }

	char	rlogin_name[LEN_ALIAS+1]{};
	char	rlogin_pass[LEN_PASS+1]{};
	char	rlogin_term[TELNET_TERM_MAXLEN+1]{};	/* RLogin passed terminal type/speed (e.g. "xterm/57600") */
	// Available only until the login module's first login() call or its return.
	struct pending_login_t {
		int  number;
		char alias[LEN_ALIAS + 1];
	} pending_login{};

	FILE	*logfile_fp = nullptr;

	int 	nodefile = -1;	/* File handle for node.dab */
	pthread_mutex_t	nodefile_mutex;
	int		node_ext = -1;	/* File handle for node.exb */
	size_t	batup_total();
	size_t	batdn_total();
	int64_t	batdn_bytes();
	int64_t	batdn_cost();
	uint	batdn_time();

	/********************************/
	/* Text Configuration Variables */
	/********************************/
	char 	*text[TOTAL_TEXT]{};			/* Text from text.dat/text.ini */
	char 	*text_sav[TOTAL_TEXT]{};		/* Text from text.dat/text.ini */
	bool	text_replaced[TOTAL_TEXT]{};
	std::unordered_map<std::string, int> text_id_map{};
	char	yes_key(void) { return toupper((uchar)*text[Yes]); }
	char	no_key(void) { return toupper((uchar)*text[No]); }
	char	quit_key(void);
	void	set_cmd_keys(const char* keys);
	const char* cmd_keys(void) { return cmd_keys_declared ? cur_cmd_keys : ""; }
	void	add_quit_key(char* keys, size_t size);
	bool	is_quit_key(char ch) { return ch != 0 && ch == quit_key(); }
	char	cur_cmd_keys[128]{};
	bool	cmd_keys_declared = false;
	char	cur_quit_key = 0;
	char	all_key(void) { return toupper((uchar)*text[All]); }
	char	list_key(void) { return toupper((uchar)*text[List]); }
	char	next_key(void) { return toupper((uchar)*text[Next]); }
	char	prev_key(void) { return toupper((uchar)*text[Previous]); }
	char	upload_key(void) { return toupper((uchar)*text[Upload]); }
	char	download_key(void) { return toupper((uchar)*text[Download]); }
	char	configure_key(void) { return toupper((uchar)*text[Configure]); }
	char	select_key(void) { return toupper((uchar)*text[Select]); }
	char	pointers_key(void) { return toupper((uchar)*text[Pointers]); }

	char 	dszlog[127]{};	/* DSZLOG environment variable */
	int     keybuftop=0, keybufbot=0;    /* Keyboard input buffer pointers (for ungetkey) */
	char    keybuf[KEY_BUFSIZE]{};    /* Keyboard input buffer */
	size_t	keybuf_space(void);
	size_t	keybuf_level(void);

	std::atomic<term_transport> transport{term_transport::telnet};	/* Set by set_transport() only */
	std::atomic<bool> rlogin_auto_login{false};	/* An RLogin client that sent a user name (or hasn't yet been found not to) */
	bool	telnet_active(void) { return transport == term_transport::telnet; }	/* Telnet commands and escaping are in use */
	bool	auto_login(void) { return rlogin_auto_login || transport == term_transport::ssh; }	/* User name came with the connection */
	std::atomic<bool> sftp_session{false};	/* Only SFTP is left of (or was requested for) an SSH session */
	void	set_transport(term_transport);
	int	transport_status(void);	/* The SS_* flags that scripts can't change */
	void	set_sftp_session(bool sftp_logon);
	void	set_dialup_rate(uint rate);
	ushort	node_connection_type(void) { return sftp_session ? NODE_CONNECTION_SFTP : node_connection; }
	ushort	node_connection = NODE_CONNECTION_TELNET;	/* Set by set_transport() and set_dialup_rate() only */
	char	connection[LEN_CONNECTION+1];	/* Connection Description (set by set_transport(), etc.) */
	uint	cur_rate=0;		/* Current Connection (DCE) Rate */
	uint	cur_cps=10000;	/* Current Average Download CPS */
	off_t	xfer_bytes = 0;		/* Size of the most recent file transfer */
	time_t	xfer_elapsed = -1;	/* Duration of that transfer in seconds, -1 if unknown */
	char	xfer_prot[sizeof(prot_t::name)]{};	/* Protocol used for that transfer */
	uint	dte_rate=0;		/* Current COM Port (DTE) Rate */
	time_t 	getkey_last_activity=0;		/* User inactivity timeout reference */
	uint 	timeleft_warn=0;/* low timeleft warning flag */
	std::atomic<uint> socket_inactive{0}; // Socket inactivity counter (watchdog), in seconds, incremented by input_thread()
	std::atomic<uint> max_socket_inactivity{0};	// Socket inactivity limit (in seconds), enforced by input_thread()
	std::atomic<bool> socket_inactivity_warning_sent{false};
	uint	curatr = LIGHTGRAY;     /* Last Attributes requested by attr() */
	uint	attr_stack[64]{};	/* Saved attributes (stack) */
	int 	attr_sp = 0;	/* Attribute stack pointer */
	uint	saved_pcb_attr{LIGHTGRAY};
	uint	mneattr_low = LIGHTGRAY;
	uint	mneattr_high = LIGHTGRAY;
	uint	mneattr_cmd = LIGHTGRAY;
	bool	mnebar_ctrl_a = false;	/* last mnemonics() prompt had its own Ctrl-A attributes */
	int		mnebar_pmode = 0;	/* P_* mode of the last mnemonics() prompt */
	uint	rainbow[LEN_RAINBOW + 1]{};
	bool	rainbow_wrap = true;
	int		rainbow_index = -1;
	int		rainbow_len() { int len = 0; for (len = 0; len < LEN_RAINBOW; ++len) if (rainbow[len] == 0) break; return len; }
	bool	msghdr_tos = false;	/* Message header was displayed at Top of Screen */
	int 	autoterm=0;		/* Auto-detected terminal type */
	int		mouse_detected = -1;	// Terminal reported mouse tracking support: 1 = yes, 0 = no, -1 = no report
	bool	login_mouse = true;	// Use the mouse before a user has logged in, if the terminal reported support
	bool	screen_mouse_off = false;	// After login: don't use the mouse until the screen is cleared
	size_t	unicode_zerowidth=0;
	char	terminal[TELNET_TERM_MAXLEN+1]{};	// <- answer() writes to this
	uint	line_delay=0;	/* Delay duration (ms) after each line sent */
	uint	console = 0;	/* Defines current Console settings */
	bool	cond_taken = false;	// An @IF@/@ELSEIF@ branch was taken in the current block
	char 	wordwrap[TERM_COLS_MAX + 1]{};	/* Word wrap buffer */
	time_t	now=0,			/* Used to store current time in Unix format */
			last_sysop_auth=0,/* Time sysop was last authenticated */
			answertime=0, 	/* Time call was answered */
			logontime=0,	/* Time user logged on */
			starttime=0,	/* Time stamp to use for time left calcs */
			ns_time=0,		/* File new-scan time */
			last_ns_time=0;	/* Most recent new-file-scan this call */
	uint	logon_number = 0;	/* System logon number of this logon (0 if not counted) */
	uint    timeon() { int result = (int)(time(&now) - logontime); if (result < 0) result = 0; return result; }
	uint    timeused() { int result = (int)(time(&now) - starttime); if (result < 0) result = 0; return result; }
	uint    useron_minutes_today() { return useron.ttoday + (timeon() / 60); }
	uint    useron_minutes_total() { return useron.timeon + (timeon() / 60); }
	uchar 	action = NODE_MAIN;		/* Current action of user */
	std::atomic<int> online{0}; 	/* Remote/Local or not online */
	std::atomic<int> sys_status{0};	/* System Status */
	subscan_t* subscan = nullptr;	/* User sub configuration/scan info */

	cached_mail_count mail_waiting{&cfg, &useron, false, 0};
	cached_mail_count mail_read{&cfg, &useron, false, MSG_READ};
	cached_mail_count mail_unread{&cfg, &useron, false, ~MSG_READ};
	cached_mail_count mail_pending{&cfg, &useron, true, 0};
	cached_mail_count spam_waiting{&cfg, &useron, false, MSG_SPAM};

	int64_t	logon_ulb=0,	/* Upload Bytes This Call */
			logon_dlb=0;	/* Download Bytes This Call */
	uint	logon_uls=0,	/* Uploads This Call */
			logon_dls=0;	/* Downloads This Call */
	uint	logon_posts=0,	/* Posts This Call */
			logon_emails=0,	/* Emails This Call */
			logon_fbacks=0;	/* Feedbacks This Call */
	uchar	logon_ml = 0;	/* Security level of the user upon logon */

	uint 	main_cmds = 0;		/* Number of Main Commands this call */
	uint 	xfer_cmds = 0;		/* Number of Xfer Commands this call */
	uint	posts_read = 0; 	/* Number of Posts read this call */
	bool 	autohang = false;	/* Used for auto-hangup after transfer */
	size_t 	logcol = 1; 		/* Current column of log file */
	uint 	criterrs = 0;		/* Critical error counter */

	int 	curgrp = 0;				/* Current group */
	int*	cursub = nullptr;		/* Current sub-board for each group */
	int		curlib = 0; 			/* Current library */
	int*	curdir = nullptr;		/* Current directory for each library */
	int*	usrgrp = nullptr;		/* Real group numbers */
	int		usrgrps = 0;			/* Number groups this user has access to */
	int		usrgrp_total = 0;		/* Total number of groups */
	int	*	usrlib = nullptr;		/* Real library numbers */
	int		usrlibs = 0;			/* Number of libs this user can access */
	int		usrlib_total = 0;		/* Total number of libraries */
	int**	usrsub = nullptr;		/* Real sub numbers */
	int*	usrsubs = nullptr;		/* Num of subs with access for each grp */
	int**	usrdir = nullptr;		/* Real dir numbers */
	int*	usrdirs = nullptr;		/* Num of dirs with access for each lib */
	int		cursubnum = INVALID_SUB;	/* For ARS */
	int		curdirnum = INVALID_DIR;	/* For ARS */
	struct dupe_cache* upload_dupe_cache{nullptr};	/* Set during a batch upload: directory indexes read once per batch (see uploadfile) */
	uint 	timeleft = 60 * 10;	/* Number of seconds user has left online */

	int current_subnum() {	if (SMB_IS_OPEN(&smb)) return smb.subnum; return usrgrps ? usrsub[curgrp][cursub[curgrp]] : INVALID_SUB; }

	char 	*comspec = nullptr;	/* Pointer to environment variable COMSPEC */
	char 	cid[LEN_CID+1]{}; /* Caller ID (IP Address) of current caller */
	char 	*noaccess_str = nullptr;	/* Why access was denied via ARS */
	int 	noaccess_val = 0;	/* Value of parameter not met in ARS */
	int		errorlevel = 0;	/* Error level of external program */

	csi_t	main_csi{};		/* Main Command Shell Image */
	char    optext[256]{}; // See bbs.optext property and OPTEXT @-code

	const smbmsg_t*	current_msg = nullptr;	/* For message header @-codes */
	const char*	current_msg_subj = nullptr;
	const char*	current_msg_from = nullptr;
	const char*	current_msg_to = nullptr;
	uint32_t current_msg_number = 0;
	file_t*	current_file = nullptr;

			/* Global command shell variables */
	int		global_str_vars = 0;
	char **	global_str_var = nullptr;
	uint32_t *	global_str_var_name = nullptr;
	int		global_int_vars = 0;
	int32_t *	global_int_var = nullptr;
	uint32_t *	global_int_var_name = nullptr;
	char *	sysvar_p[MAX_SYSVARS]{};
	uint	sysvar_pi = 0;
	long	sysvar_l[MAX_SYSVARS]{};
	uint	sysvar_li = 0;

			/* Command Shell Methods */
	int		exec(csi_t *csi);
	int		exec_function(csi_t *csi);
	int		exec_misc(csi_t *csi, const char *path);
	int		exec_net(csi_t *csi);
	int		exec_msg(csi_t *csi);
	int		exec_file(csi_t *csi);
	int		exec_bin(const char *mod, csi_t *csi, const char* startup_dir=NULL);
	bool	find_module_file(const char* name, const char* startup_dir, bool js_only, char* path, size_t);
	bool	module_exists(const char* cmdline);
	int		exec_mod(const struct loadable_module*, bool* invoked = nullptr, const char* fmt = nullptr, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 4, 5)))
#endif
	;
	str_list_t mod_callstack{};

	/* Terminal audio session state (termaudio_cache.cpp). The client's C;S
	   cache lives on its own disk and outlives the session, so these track
	   what this session has already put there. */
	str_list_t audio_cache_names{};
	str_list_t audio_warned{};
	str_list_t audio_name_memo{};     /* "size TAB mtime TAB name TAB path" */
	bool       audio_cache_listed{false};
	unsigned   audio_next_slot{0};
	unsigned   audio_next_chan{0};
	/* Cache name of the music looping on the music channel, empty if none
	   (or unknown, e.g. after a door that may have changed it) */
	char       audio_music_name[TERMAUDIO_MAX_CACHE_NAME]{};
	bool       midi_queried{false};   /* see term_midi() */
	bool       midi_available{false};

	bool recv_apc_reply(char* buf, size_t bufsz, size_t* len, unsigned timeout_ms);
	bool term_midi(void);
	void audio_warn_once(const char* path, const char* reason);
	void audio_cache_list(void);
	bool audio_cache_file(const char* path, char* cachename, size_t cnsz
	                      , uint32_t maxsize);
	void audio_play(const char* cachename, bool music, float db);
	bool audio_enabled(void);
	void audio_flush_all(void);
	void audio_flush_music(unsigned fade_ms);
	void audio_music_volume(float db);
	bool sound_path(const char* fname, char* path, size_t size);
	bool play_sound(const char* fname, bool music, float db);
	bool play_notes(const char* notes);
	void lightbar_sound(int text_id);
	bool palette_fade(unsigned level, unsigned ms);
	void palette_settle(void);
	bool palette_pulse(int color, unsigned period_ms = 1500);
	void palette_pulse_entry(int entry, unsigned period_ms = 1500);
	void palette_pulse_step(void);
	bool marquee_animates(void);
	bool marquee(const char* text, unsigned width, unsigned period = 0, int hold = -1, enum marquee_style style = MARQUEE_LOOP, bool utf8 = false, int align = 0);
	void marquee_step(void);
	bool animate_atcode(const char* code, unsigned x, unsigned y, uint atr, unsigned interval);
	bool animated_value(const struct marquee& m, std::string& value);
	// Recording the characters drawn (in CP437) and their attributes, for a glint
	bool        glint_capturing = false;
	unsigned    glint_x = 0;
	unsigned    glint_y = 0;
	std::string glint_text;
	std::vector<uint> glint_attrs;
	unsigned    glint_period = 0;       // of an @GLINT@ block being recorded
	int         glint_hold = -1;
	uint        glint_color(void) { return cfg.color[clr_glint] ? cfg.color[clr_glint] : (WHITE | HIGH); }
	bool        sparkle_capturing = false;  // the recording is for a sparkle
	uint        sparkle_color(void) { return cfg.color[clr_sparkle] ? cfg.color[clr_sparkle] : (WHITE | HIGH); }
	bool glint_start(void);
	bool animation(void);
	bool pulsing(uint fg);
	uint highlight_fg(uint color, uint bg);
	uint glint_highlight(uint atr, uint color);
	uint glint_neighbor(uint atr);
	bool glint_end(uint glint_attr, unsigned period = 0, int hold = -1);
	bool sparkle_end(uint sparkle_attr, unsigned period = 0, int hold = -1);
	bool glint_recorded(struct marquee& m, bool blanks = false);
	void sparkle_step(struct marquee& m);
	int  unused_color(bool next = false);
	int  pulse_unused_color(unsigned period_ms = 1500, bool next = false, bool current = false);
	unsigned pulse_next = 0;    // pulse_colors[] index unused_color(next) starts from
	unsigned putmsg_depth = 0;
	bool text_displayed = false;    // anything visible of the text or file putmsg() or printfile() is displaying
	bool text_included = false;     // the next text or file displayed is a part of the current one (e.g. @INCLUDE@)
	struct text_displayed_scope {
		bool& displayed;
		bool  saved;
		text_displayed_scope(bool& d, bool& included) : displayed(d), saved(d) {
			if (!included)
				displayed = false;
			included = false;
		}
		~text_displayed_scope() { displayed = displayed || saved; }
	};
	// The layout of the text putmsg() is displaying, set by @WIDTH:n@, @MARGIN:l[,r]@,
	// @ALIGN:...@ and @BLOCK:...@ (#1506)
	struct putmsg_layout {
		enum alignment { LEFT, CENTER, RIGHT, JUSTIFY };
		uint      width = 0;        // most columns of text, 0 = no limit
		uint      margin_left = 0;
		uint      margin_right = 0;
		alignment align = LEFT;
		bool      block_center = false;
		size_t    block_width = 0;  // the widest line of the block measured so far
		bool      block_set = false; // an @BLOCK:...@ was read (@BLOCK:LEFT@ places a box at the left)
		bool      block_right = false; // the block (or a box) is at the right
		uint      frame_left = 0;   // inside a box (#1507): the screen column of its inner column
		uint      frame_cols = 0;   // inside a box: the inner column's width, 0 = not in a box
		bool active() const {
			return width != 0 || margin_left != 0 || margin_right != 0 || align != LEFT || block_center || block_right
			       || frame_cols != 0;
		}
	} layout;
#define BOX_PATTERN_MAX 16 // the most characters in a @BOX@ border pattern
#define BOX_INSIDE_MAX 8 // the most Ctrl-A attribute codes in a @BOX@ inside attribute
	// The text in a box's top or bottom line, set by @BOX:HEAD[:align[:ends]]@,
	// @BOX:FOOT[:align[:ends]]@ or putmsg_boxed()
	struct putmsg_box_label {
		putmsg_box_label(int alignment) : align(alignment) {}
		std::string text;
		int         align;          // LEFT, CENTER or RIGHT
		char        ends[3] = "";   // the characters around it ("": those that suit the style)
		bool        no_ends = false; // there are none
		uint        margin = 1;     // columns of the line between it and the corner it's aligned to
		uint        width = 0;      // the text's columns, measured when the box opens
	};
	struct putmsg_box_labels {
		putmsg_box_label head{putmsg_layout::LEFT};
		putmsg_box_label foot{putmsg_layout::RIGHT};
	};
	// The box putmsg() is drawing around its text, set by @BOX[:FULL][:style[:padding]]@
	// and ended by @BOX:OFF@ (#1507)
	struct putmsg_box {
		bool          active = false;
		int           style = 0;        // index into the box styles
		uint          padding = 1;      // columns between each side and the text
		uint          left = 0;         // the screen column of the left border
		uint          width = 0;        // the box's columns, borders included
		uint          attr = LIGHTGRAY; // the border attribute
		uint          inside_attr = LIGHTGRAY; // the fill, padding and normal text attribute
		bool          line_open = false; // the current line's left border is drawn
		bool          last_blank = false; // the last line ended was blank, for Ctrl-A ?
		bool          disabled = false; // no box can be drawn (printfile()'s line-at-a-time display)
		char          chars[BOX_PATTERN_MAX + 1] = ""; // a pattern style's border characters
		uint          row = 0;          // the box's current row, its top border being 0
		uint          lines = 0;        // the rows of text, measured when the box opened
		putmsg_layout outer;            // the layout outside the box
		putmsg_box_label foot{putmsg_layout::RIGHT}; // for its bottom line, or the bar after the text if there's no box
		int           foot_mode = 0;    // the mode to display it in
		char          bar = '\xC4';     // the bar it's displayed in, if there's no box
	} box;
	// A box for putmsg() to open around its text (putmsg_boxed())
	struct putmsg_box_request {
		putmsg_box_labels labels;
		int  style;
		uint padding;
		int  align;     // the box's place: a putmsg_layout::alignment (LEFT, CENTER or RIGHT)
		int  text_align; // the text's: a putmsg_layout::alignment
		bool full;      // as wide as there's room for
		bool opened;    // set: the box was drawn
	};
	char	putmsg(const char *str, int mode, int org_cols, JSObject* obj, putmsg_box_request*);
	bool pause_on_until_input = false;
	void end_login_pause() {
		if (pause_on_until_input) {
			pause_on_until_input = false;
			sys_status &= ~SS_PAUSEON;
		}
	}
	bool cache_sound(const char* fname);
	void	clearvars(csi_t *bin);
	void	freevars(csi_t *bin);
	char**	getstrvar(csi_t *bin, uint32_t name);
	int32_t* getintvar(csi_t *bin, uint32_t name);
	char*	copystrvar(csi_t *csi, char *p, char *str);
	void	skipto(csi_t *csi, uchar inst);
	bool	ftp_cmd(csi_t* csi, SOCKET ctrl_sock, const char* cmdsrc, char* rsp);
	bool	ftp_put(csi_t* csi, SOCKET ctrl_sock, char* src, char* dest);
	bool	ftp_get(csi_t* csi, SOCKET ctrl_sock, char* src, char* dest, bool dir=false);
	SOCKET	ftp_data_sock(csi_t* csi, SOCKET ctrl_sock, SOCKADDR_IN*);

	bool	select_shell(user_t*);
	bool	select_editor(user_t*);

	bool	set_shell(const char* code);
	void	set_default_shell(void);
	bool	set_editor(const char* code);

	void	sys_info(void);
	void	user_info(void);
	void	xfer_policy(void);

	char*	xfer_prot_menu(enum XFER_TYPE, user_t* user = nullptr, char* buf = nullptr, size_t size = 0, const char* extra_keys = nullptr);
	void	node_stats(uint node_num);
	void	sys_stats(void);
	void	logonlist(const char* args = "");
	bool	spy(uint node_num);

	void	reset_logon_vars(void);

	uint	finduser(const char* str, bool silent_failure = false);

	int 	sub_op(int subnum);
	bool	can_view_deleted_msgs(int subnum);
	int		dir_op(int dirnum);
	bool	subnum_is_valid(int subnum) { return ::subnum_is_valid(&cfg, subnum); }
	bool	dirnum_is_valid(int dirnum) { return ::dirnum_is_valid(&cfg, dirnum); }
	char*	dir_name(int dirnum) { return ::dir_name(&cfg, dirnum); }
	char*	lib_name(int dirnum) { return ::lib_name(&cfg, dirnum); }
	char*	sub_name(int subnum) { return ::sub_name(&cfg, subnum); }
	char*	grp_name(int subnum) { return ::grp_name(&cfg, subnum); }

	void	getmsgptrs(void);
	void	putmsgptrs(void);
	void	reinit_msg_ptrs(void);
	void	getusrsubs(void);
	void	getusrdirs(void);
	int		getusrsub(int subnum);
	int		getusrgrp(int subnum);
	int		getusrdir(int dirnum);
	int		getusrlib(int dirnum);
	bool	getuseron(int line, const char* function, const char *source, uint usernum = 0);

	bool	putuserstr(int usernumber, enum user_field, const char *str);
	bool	putuserdatetime(int usernumber, enum user_field, time_t t);
	bool	putuserflags(int usernumber, enum user_field, uint32_t flags);
	bool	putuserhex32(int usernumber, enum user_field, uint32_t value);
	bool	putuserdec32(int usernumber, enum user_field, uint32_t value);
	bool	putuserdec64(int usernumber, enum user_field, uint64_t value);
	bool	putusermisc(int usernumber, uint32_t value);
	bool	putuserchat(int usernumber, uint32_t value);
	bool	putuserqwk(int usernumber, uint32_t value);
	bool	putuserdat(user_t*);

	uint	finduserstr(uint usernumber, enum user_field, const char* str
				,bool del=false, bool next=false);
	uint	gettimeleft(bool handle_out_of_time=true);
	bool	gettimeleft_inside = false;

	/* str.cpp */
	char	format_text_buf[256]{};
	char*	format_text(int /* enum text */, ...);
	char*	format_text(enum text, smbmsg_t*, ...);
	int		get_text_num(const char* id);
	const char* get_text(const char* id);
	bool	load_user_text(void);
	bool	replace_text(const char* path);
	void	revert_text(void);
	char*	server_host_name(void);
	char*	timestr(time_t);
	char*	timestr_fit(time_t, const char* fmt, const char* arg = nullptr);
	const char* datetime_str(time_t, const char* fmt, char* str, size_t maxlen, uint cols, const char* zone = nullptr);
	char*	datestr(time_t, char* str = nullptr);
	char*	unixtodstr(time_t, char* str = nullptr);
	char	timestr_output[60]{};
	char	datestr_output[60]{};
	char*	age_of_posted_item(char* buf, size_t max, time_t);
	void	userlist(int mode);
	size_t	gettmplt(char *outstr, const char *tmplt, int mode);
	void	sif(char *fname, char *answers, int len);	/* Synchronet Interface File */
	void	sof(char *fname, char *answers, int len);
	void	create_sif_dat(char *siffile, char *datfile);
	void	read_sif_dat(char *siffile, char *datfile);
	void	printnodedat(uint number, node_t* node);
	bool	inputnstime32(time32_t *dt);
	bool	inputnstime(time_t *dt);
	bool	chkpass(char *pass, user_t* user, bool unique = false);
	std::string newuser_val_hdr(bool realname_given);
	bool	choose_password(char* pass, size_t size, bool expired);
	bool	set_password(char* pass, size_t size, bool expired);
	char *	cmdstr(const char *instr, const char *fpath, const char *fspec, char *outstr, size_t outlen, int mode);
	char *	cmdstr(const char *instr, const char *fpath, const char *fspec, char *outstr, int mode = EX_UNSPECIFIED); // outstr, when not NULL, must hold sizeof(cmdstr_output)
	char	cmdstr_output[512]{};
	char*	ultoac(uint32_t, char*, char sep=',');
	char*	u64toac(uint64_t, char*, char sep=',');
	int		protnum(char prot, enum XFER_TYPE xfer_type = XFER_DOWNLOAD);
	const char* protname(char prot, enum XFER_TYPE xfer_type = XFER_DOWNLOAD);

	void	subinfo(int subnum);
	void	dirinfo(int dirnum);
	bool	trashcan(const char *insearch, const char *name, struct trash* trash = NULL);
	void	trashcan_msg(const char* name);
	void	time_bank(void);
	bool	change_user(const char* username = nullptr);

	/* putmsg.cpp */
	char	putmsg(const char *str, int mode, int org_cols = 0, JSObject* obj = NULL);
	bool	putmsg_boxed(const char* text, const char* style = NULL, uint padding = 1, int mode = P_NONE
	                     , const char* alignment = NULL, const char* text_alignment = NULL
	                     , const putmsg_box_labels* labels = NULL, bool full = false);
	static bool box_label_ends(const char* str, char ends[3]);
	static int box_style_index(const char* name, size_t len = SIZE_MAX);
	static const char* box_style_name(int index);
	static int box_alignment(const char* word);
	char	putmsgfrag(const char* str, int& mode, unsigned org_cols = 0, JSObject* obj = NULL);
	bool	would_scroll(const char* str, int mode, unsigned org_cols);
	bool	noscroll_stopped = false; // P_NOSCROLL: the bottom of the screen was reached
	size_t	widest_line(const char* str, int mode);
	uint	layout_width(uint cols, uint* left = nullptr, uint* area = nullptr);
	char*	wrap_text(char* str, int mode, unsigned org_cols);
	void	apply_layout_codes(const char* str, putmsg_layout* layout);
	bool	box_open(const char* text, int style, uint padding, int mode, putmsg_box_labels* labels, bool full);
	bool	box_start(const char* text, int style, uint padding, const char* chars, const char* inside, int mode
	                  , putmsg_box_labels* labels, bool full);
	uint	box_label_fit(putmsg_box_label* label, int mode, char line, uint corners, uint max_box);
	bool	box_take_foot(const char* text, putmsg_box_label* foot, std::string* rest);
	void	box_unboxed(const putmsg_box_labels& labels, int style, int mode);
	void	box_label_bar(putmsg_box_label label, char line, int mode);
	void	box_border_char(char);
	void	box_close_shown(int mode = 0);
	void	box_line_start(void);
	void	box_line_end(void);
	void	box_close(int mode = 0);
	size_t	conditional_code(const char* p, bool* hide, bool* taken);
	bool	putnmsg(int node_num, const char*);
	bool	putsmsg(int user_num, const char*);
	ANSI_Parser ansiParser{};

	/* writemsg.cpp */
	void	automsg(void);
	bool	writemsg(const char *str, const char *top, char *subj, int mode, int subnum
				,const char *to, const char* from, const char** editor=NULL, const char** charset=NULL);
	char*	quotes_fname(int xedit, char* buf, size_t len);
	char*	msg_tmp_fname(int xedit, char* fname, size_t len);
	bool	msgabort(bool clear = false);
	void	clearabort();
	void	email_sec();
	bool	email(int usernumber, const char *top = NULL, const char *title = NULL
				, int mode = WM_NONE, smb_t* resmb = NULL, smbmsg_t* remsg = NULL);
	bool	forwardmsg(smb_t*, smbmsg_t*, const char* to, const char* subject = NULL, const char* comment = NULL);
	void	removeline(char *str, char *str2, char num, char skip);
	uint	msgeditor(char *buf, const char *top, char *title, uint max_lines, uint max_line_len, const char* quotes = nullptr);
	bool	editfile(char *path, uint max_lines = 10000, int wmode = WM_NONE, const char* to = NULL, const char* from = NULL, const char* subj = NULL, const char* msgarea = NULL, bool clean_quotes = true);
	ushort	chmsgattr(const smbmsg_t*);
	bool	quotemsg(smb_t*, smbmsg_t*, bool tails = false);
	bool	quote_lines(FILE* quotes, str_list_t* quoted);
	bool	editmsg(smb_t*, smbmsg_t*);
	void	editor_inf(int xeditnum, const char *to, const char* from, const char *subj, int mode
				,const char* msgarea, const char* tagfile = NULL);
	bool	copyfattach(uint to, uint from, const char* subj);
	bool	movemsg(smbmsg_t* msg, int subnum);
	int		process_edited_text(char* buf, FILE* stream, int mode, unsigned* lines, unsigned maxlines);
	int		process_edited_file(const char* src, const char* dest, int mode, unsigned* lines, unsigned maxlines);
	void	editor_info_to_msg(smbmsg_t*, const char* editor, const char* charset);
	char	editor_details[128]{};

	/* postmsg.cpp */
	bool	postmsg(int subnum, int wm_mode = WM_NONE, smb_t* resmb = NULL, smbmsg_t* remsg = NULL);
	bool	notify(const char* subject, bool strip_ctrl = false, const char* text = NULL, const char* replyto = NULL);

	/* mail.cpp */
	int		delmail(uint usernumber,int which);
	void	telluser(smbmsg_t* msg);
	int		delallmail(uint usernumber, int which, bool permanent=true, int lm_mode = 0);

	/* getmsg.cpp */
	int		loadmsg(smbmsg_t *msg, uint number);
	bool	msg_subject_matches(const idxrec_t& idx, const smbmsg_t& msg);
	void	show_msgattr(const smbmsg_t*);
	void	show_msghdr(smb_t*, const smbmsg_t*, const char *subj = NULL, const char* from = NULL, const char* to = NULL);
	void	show_msghdr_field(const smbmsg_t*, uint index, const char* field, int pmode);
	bool	show_msg(smb_t*, smbmsg_t*, int p_mode = 0, post_t* post = NULL);
	bool	msgtotxt(smb_t*, smbmsg_t*, const char *fname, bool header = true, uint gettxt_mode = GETMSGTXT_ALL, bool append = true);
	bool	savemsgtotxt(smb_t*, smbmsg_t*, const char* property_section);
	const char* msghdr_text(const smbmsg_t*, uint index, bool can_utf8 = true);
	char	msghdr_utf8_text[(MAX_TEXTDAT_ITEM_LEN * 3) + 1]{}; // every CP437 char is at most 3 bytes in UTF-8
	const char* msghdr_field(const smbmsg_t*, const char* str, char* buf, size_t buflen, bool can_utf8);
	const char* msghdr_field(const smbmsg_t*, const char* str, char* buf = NULL, bool can_utf8 = false);
	int		local_replyto(const smbmsg_t*);
	bool	inet_replyto(const smbmsg_t*);
	char	msgghdr_field_cp437_str[128]{};
	void	list_msg(const smbmsg_t*, uint fmt, uint num, const char* from, const char* to
			, char flag, bool anonymous = false);
	uint	getlastmsg(int subnum, uint32_t *ptr, time_t *t);
	time_t	getmsgtime(int subnum, uint ptr);
	int		getmsgnum(int subnum, time_t t);
	void	download_msg_attachments(smb_t*, smbmsg_t*, bool del, bool use_default_prot = false);

	/* readmail.cpp */
	int		readmail(uint usernumber, int which, int lm_mode = 0, bool listmsgs = true);
	int		searchmail(mail_t*, int start, int msgss, int which, const char *search, const char* order);

	/* bulkmail.cpp */
	bool	bulkmail(uchar *ar);
	int		bulkmailhdr(smb_t*, smbmsg_t*, uint usernum, bool* added);

	/* con_out.cpp */
	int		bputs(const char *str, int mode = 0);	/* BBS puts function */
	void	wrap_before_word(const char *str, int mode, bool mnemonic = false, bool atcodes = false);
	unsigned wrap_indent = 0;	// P_WORDWRAP or Ctrl-A \: the column a continued line starts at
	struct wrap_indent_scope {	// Restores wrap_indent (e.g. set by Ctrl-A |) when a string is done
		unsigned& indent;
		unsigned  saved;
		explicit wrap_indent_scope(unsigned& i) : indent(i), saved(i) {}
		~wrap_indent_scope() { indent = saved; }
	};
	int		bputs(int mode, const char* str) { return bputs(str, mode); }
	size_t	rputs(const char *str, size_t len = SIZE_MAX);	/* BBS raw puts function */
	size_t	xtrn_out(const char *str, size_t len);	/* External program output */
	int		bprintf(const char *fmt, ...)			/* BBS printf function */
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 2, 3)))			// 1 is 'this'
#endif
	;
	int		bprintf(int mode, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 3, 4)))			// 1 is 'this', 2 is 'mode'
#endif
	;
	int		rprintf(const char *fmt, ...)			/* BBS raw printf function */
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 2, 3)))			// 1 is 'this'
#endif
	;
	int		term_printf(const char *fmt, ...)			/* BBS direct-comm printf function */
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 2, 3)))			// 1 is 'this'
#endif
	;
	int		outchar(char ch);				/* Output a char - check echo and emu.  */
	int		cls(bool autopause = true);	// Clear the screen
	bool	pause_enabled();		// Check if screen pausing is enabled
	bool	check_pause();			// Check line counter (lncntr) and pause() if appropriate
	enum newline_pause {
		NEWLINE_PROCEED,		// Output the new-line (after a pause, if one was due)
		NEWLINE_PAUSE_AFTER,	// Output the new-line, then pause
		NEWLINE_ABORTED,		// Aborted at the pause: don't output the new-line
	};
	newline_pause pause_before_newline();	// Pause if due, before a new-line on the last row
	bool	aborted_at_pause(char ch);	// Pause before output of 'ch' on a full screen: true if aborted there
	void	reset_pause();			// Reset line counter: next auto-pause is a full screen away
	void	pause_before_clear();	// Pause if there is unread text on the screen
	int		outcp(enum unicode_codepoint, char cp437_fallback);
	int		outcp(enum unicode_codepoint, const char* cp437_fallback = NULL);
	void	wide(const char*);
	// These are user settings, not terminal properties.
	char*	term_rows(user_t*, char* str, size_t);
	char*	term_cols(user_t*, char* str, size_t);
	char*	term_type(user_t*, int term, char* str, size_t);
	const char* term_type(int term_supports = -1);
	const char* term_charset(int term_supports = -1);
	bool	update_nodeterm(void);
	int		backfill(const char* str, float pct, int full_attr, int empty_attr);
	void	progress(const char* str, int count, int total, int interval = PROGRESS_INTERVAL);
	double	last_progress = 0;
	int		petscii_to_ansibbs(unsigned char);
	size_t	print_utf8_as_cp437(const char*, size_t);
	int		attr(uint);				/* Change text color/attributes */
	void	ctrl_a(char);			/* Performs Ctrl-Ax attribute changes */
	bool	ctrl_a_attr(char, uint&);
	char*	auto_utf8(const char*, int& mode);
	void	getdimensions();
	size_t term_out(const char *str, size_t len = SIZE_MAX);
	size_t term_out(int ch);
	size_t cp437_out(const char *str, size_t len = SIZE_MAX);
	size_t cp437_out(int ch);

	/* getstr.cpp */
	size_t	getstr_offset = 0;
	bool	getstr_wrapped = false; // the last getstr(K_WORDWRAP) returned at the right margin
	size_t	getstr(char *str, size_t length, int mode, const str_list_t history = NULL, size_t fieldlen = 0);
	size_t	getstr_width(const char* str, size_t len);
	int		getnum(uint max, uint dflt=0, char* navkey = nullptr);

	/* getkey.cpp */
	char	getkey(int mode = K_NONE);
	char	getkey_wait(int mode);
	int		spin_style = -1;		// the spinning cursor's text (SpinningCursor0 + n), kept while the user navigates
	char	getkey_last = 0;		// the key getkey() last returned
	int		getkeys(const char *str, uint max, int mode = K_UPPER);
	bool	ungetkey(char ch, bool insert = false);		/* Places 'ch' into the input buffer    */
	bool	ungetkeys(const char* str, bool insert = false);
	char	question[MAX_TEXTDAT_ITEM_LEN+1]{};
	void	question_prompt(const char* fmt, int mode);
	bool	yesno(const char *str, int mode = 0);
	bool	noyes(const char *str, int mode = 0);
	bool	confirm(const char* str, bool dflt, int mode = 0) { return dflt ? yesno(str, mode) : !noyes(str, mode); };
	bool	pause_inside = false;
	bool	pause_after_newline = false;	// pause_before_newline() deferred the pause
	bool	output_noabort = false;	// Displaying P_NOABORT output (e.g. by putmsg)
	bool	pause(bool set_abort = true, bool more = false);
	const char* pause_prompt(bool more);	// The Pause or MorePrompt text
	size_t	pause_prompt_width(bool more);	// Columns it prints, @-codes expanded
	const char*	mnestr = nullptr;
	void	mnemonics(const char *str, int mode = 0);
	void	mnebar_draw(const lightbar&, bool selected);
	void	mnebar_select_default(std::vector<lightbar>&, int& sel);
	bool	show_hint(const char* cmd, const hint_field* field = nullptr);
	bool	mnebar_has_cmd(const std::vector<lightbar>&, char key);
	void	mnebar_move(std::vector<lightbar>&, int& sel, char key);
	bool	mnebar_choose(std::vector<lightbar>&, int& sel, char* ch, int mode);
	bool	mnebar_hover(std::vector<lightbar>&, int& sel);

	/* inkey.cpp */
	bool last_inkey_was_esc{false}; // Used by auto-ANSI detection
	int		inkey(int mode = K_NONE, unsigned int timeout=0);
	int		inkey_char(int mode, unsigned int timeout);
	int		inkey_wait(int mode, unsigned int timeout);
	char	handle_ctrlkey(char ch, int mode=0);

									// Terminal mouse reporting mode (mouse_mode)
#define MOUSE_MODE_OFF		0		// No terminal mouse reporting enabled/expected
#define MOUSE_MODE_X10		(1<<0)	// X10 compatible mouse reporting enabled
#define MOUSE_MODE_NORM		(1<<1)	// Normal tracking mode mouse reporting
#define MOUSE_MODE_BTN		(1<<2)	// Button-event tracking mode mouse reporting
#define MOUSE_MODE_ANY		(1<<3)	// Any-event tracking mode mouse reporting
#define MOUSE_MODE_EXT		(1<<4)	// SGR-encoded extended coordinate mouse reporting
#define MOUSE_MODE_ON		(MOUSE_MODE_NORM | MOUSE_MODE_EXT) // Default mouse "enabled" mode flags

	uint	hot_attr = 0;		// Auto-Mouse hot-spot attribute (when non-zero)
	bool	hungry_hotspots = true;

	stats_t stats{}; // cached statistics

	// Thread-safe std/socket errno description getters
	char	strerror_buf[256]{};
	const char* strerror(int errnum) { return safe_strerror(errnum, strerror_buf, sizeof strerror_buf); }
	const char* socket_strerror(int errnum) { return ::socket_strerror(errnum, strerror_buf, sizeof strerror_buf); }

	/* prntfile.cpp */
	char*	fgetline(char* s, size_t size, int cols, FILE*, int mode);
	bool	printfile(const char* fname, int mode, int org_cols = 0, JSObject* obj = NULL);
	bool	printtail(const char* fname, int lines, int mode, int org_cols = 0, JSObject* obj = NULL);
	bool	menu(const char *code, int mode = 0, JSObject* obj = NULL);
	bool	random_menu(const char *code, int mode = 0, JSObject* obj = NULL);
	bool	menu_exists(const char *code, const char* ext=NULL, char* realpath=NULL);
	bool	menu_exists_in(const char *code, const char* ext, const char* subdir, bool mods, char* realpath);
	struct bool_expr* get_search_string(char* str, size_t maxlen, int kmode);

	int		uselect(bool add, uint n, const char *title, const char *item, const uchar *ar);
	struct uselect_item { std::string name; uint num; };
	std::vector<uselect_item> uselect_items;
	std::string uselect_title;

	int		mselect(const char *title, str_list_t list, unsigned max_selections, const char* item_fmt, const char* selected_str, const char* unselected_str, const char* prompt_fmt);

	void	redrwstr(char *strin, int i, int l, int mode);

	/* atcodes.cpp */
	int		show_atcode(const char *code, uint cols = 0, JSObject* obj = NULL, int mode = 0);
	const char*	atcode(const char* sp, char* str, size_t maxlen, int* pmode = NULL, bool centered = false, uint cols = 0, JSObject* obj = NULL, bool measure = false);
	const char* formatted_atcode(const char* sp, char* str, size_t maxlen, int* pmode = NULL, bool measure = false);
	char* expand_atcodes(const char* src, char* buf, size_t size, const smbmsg_t* msg = NULL, int* pmode = NULL, bool measure = false);

	/* getnode.cpp */
	bool	getsmsg(int usernumber, bool clearline = false);
	bool	show_msgs_mod(const struct loadable_module*, const char* path, uint number, bool clearline);
	bool	getnmsg(bool clearline = false);
	void	whos_online(bool listself); // Lists active nodes
	void	nodelist(void);
	bool	getnodeext(uint number, char * str);
	bool	getnodedat(uint number, node_t * node, bool lock = false);
	void	nodesync(bool clearline = false);
	user_t	nodesync_user{};
	bool	nodesync_inside = false;
	uint	count_nodes(bool self = true);
	void	sync(bool clearline = false) { getnodedat(cfg.node_num, &thisnode); nodesync(clearline); }

	/* putnode.cpp */
	bool	putnodedat(uint number, node_t * node);
	bool	putnodeext(uint number, char * str);
	bool	putnode_downloading(off_t size);
	bool	unlocknodedat(uint number);

	/* login.ccp */
	int		login(const char *user_name, const char *pw_prompt, const char* user_pw = NULL, const char* sys_pw = NULL);
	bool	login_requires_sys_pass();
	void	badlogin(const char* user, const char* passwd, const char* protocol=NULL, xp_sockaddr* addr=NULL, bool delay=true);
	const char*	parse_login(const char*);

	/* answer.cpp */
	bool	answer();

	/* logon.ccp */
	bool	logon();
	bool	logon_process();

	/* logout.cpp */
	void	logout();
	bool	logoff(bool prompt = false);

	/* newuser.cpp */
	bool	newuser(void);					/* Get new user							*/

	/* text_sec.cpp */
	void	text_sec(void);						/* Text sections */

	/* readmsgs.cpp */
	post_t* loadposts(uint32_t *posts, int subnum, uint ptr, int mode, uint *unvalidated_num, uint32_t* visible=NULL);
	int		scanposts(int subnum, int mode, const char* find);	/* Scan sub-board */
	bool	scanposts_inside = false;
	int		listsub(int subnum, int mode, int start, const char* search);
	int		listmsgs(int subnum, int mode, post_t* post, int start, int posts, bool reading = true);
	int		list_fit(int max, int item_lines, int other_lines);
	int		searchposts(int subnum, post_t* post, int start, int msgs, const char* find);
	int		showposts_toyou(int subnum, post_t* post, uint start, int posts, int mode=0);
	void	show_thread(uint32_t msgnum, post_t* post, unsigned curmsg, int thread_depth = 0, uint64_t reply_mask = 0);
	void	dump_msghdr(smbmsg_t*);
	uchar	msg_listing_flag(int subnum, smbmsg_t*, post_t*);
	int64_t get_start_msgnum(smb_t*, int next=0);

	/* chat.cpp */
	void	chatsection(void);
	void	multinodechat(int channel=1);
	void	nodepage(void);
	void	nodemsg(void);
	uint	nodemsg_inside = 0;
	uint	hotkey_inside = 0;
	uchar	lastnodemsg = 0;	/* Number of node last message was sent to */
	char	lastnodemsguser[LEN_ALIAS+1]{};
	void	guruchat(char* line, char* guru, int gurunum, char* last_answer);
	bool	guruexp(char **ptrptr, char *line);
	void	localguru(char *guru, int gurunum);
	void	simulate_type(const char* str, bool with_typos = true, double speed_factor = 1.0);
	bool	chat_llm_session(int gurunum);
	bool	chat_llm_multinode_turn(int gurunum, const char* input);
	bool	sysop_page(void);
	bool	guru_page(void);
	void	privchat(bool forced=false, int node_num=0);
	bool	chan_access(int cnum);
	int		getnodetopage(int all, int telegram);

	/* main.cpp */
	int		lputs(int level, const char* str);
	int		lprintf(int level, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 3, 4)))			// 1 is 'this'
#endif
	;
	int		errprintf(int level, int line, const char* function, const char* file, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 6, 7)))			// 1 is 'this'
#endif
	;
	uint	logonstats(void);
	void	logoffstats(void);
	void    register_login(void);
	int		nopen(char *str, int access);
	int		mv(const char *src, const char *dest, bool copy); /* fast file move/copy function */
	bool	chksyspass(const char* sys_pw = NULL);
	bool	chk_ar(const uchar * str, user_t* user, client_t* client); /* checks access requirements */
	bool	chk_ars(const char * str, user_t* user, client_t* client);
	bool	ar_exp(const uchar ** ptrptr, user_t*, client_t*);
	void	daily_maint(void);
	int64_t	backup(const char* fname, int backup_level, bool rename);

	/* upload.cpp */
	bool	uploadfile(file_t* f, time_t elapsed = -1);
	bool	okay_to_upload(int dirnum);
	bool	upload(int dirnum, const char* fname = nullptr);
	char	upload_lastdesc[LEN_FDESC+1]{};
	bool	bulkupload(int dirnum);

	/* download.cpp */
	void	data_transfer_begin(uchar& local_binary_tx, uchar& remote_binary_tx);
	void	data_transfer_end(uchar local_binary_tx, uchar remote_binary_tx);
	void	downloadedfile(file_t* f, time_t elapsed = -1);
	void	show_xfer_result(file_t* f, off_t bytes, bool upload, time_t elapsed);
	void	notdownloaded(off_t size, time_t elapsed);
	void	downloadedbytes(off_t size, time_t elapsed);
	int		protocol(prot_t* prot, enum XFER_TYPE, const char *fpath, const char *fspec, bool cd, bool autohangup=true, time_t* elapsed=NULL);
	const char*	protcmdline(prot_t* prot, enum XFER_TYPE type);
	void	seqwait(uint devnum);
	void	autohangup(bool success = true);
	enum xfer_result {
		XFER_SUCCESS,
		XFER_FAILED,            /* or canceled, or the reason isn't known */
		XFER_CANCELED,          /* by the receiver */
		XFER_NOT_STARTED,
		XFER_SKIPPED,           /* by the receiver */
		XFER_NOT_ATTEMPTED      /* other files were (the batch ended early) */
	};
	char	xfer_detail[40]{};      /* of the last failure, for the log: blank or " (reason)" */
	enum xfer_result	checkdszlog(const char*);
	enum xfer_result	checkxfer(prot_t*, int error, const char* fpath);
	void	xfer_failure_reason(enum xfer_result);
	void	log_failed_download(file_t*);
	bool	checkprotresult(prot_t*, int error, const char* fpath, enum xfer_result* result = nullptr);
	bool	checkprotresult(prot_t*, int error, file_t*);
	bool	sendfile(file_t*, char prot, bool autohang);
	bool	sendfile(char* fname, char prot=0, const char* description = NULL, bool autohang=true);
	bool	recvfile(char* fname, char prot=0, bool autohang=true, bool* quit=nullptr);

	/* file.cpp */
	void	showfileinfo(file_t*, bool show_extdesc = true, const char* search = nullptr);
	bool	removefcdt(file_t*);
	bool	removefile(smb_t*, file_t*);
	bool	movefile(smb_t*, file_t*, int newdir);
	char *	getfilespec(char *str);
	bool	checkfname(const char *fname);
	bool	addtobatdl(file_t*);
	bool	clearbatdl(void);
	bool	clearbatul(void);
	bool	editfilename(file_t*);
	bool	editfiledesc(file_t*);
	bool	editfileextdesc(file_t*);
	bool	editfileinfo(file_t*);
	int		delfiles(const char *inpath, const char *spec, size_t keep = 0);

	/* listfile.cpp */
	bool	listfile(file_t*, int dirnum, const char *search, const char letter, size_t namelen);
	int		listfiles(int dirnum, const char *filespec, FILE* tofile, int mode);
	int		listfileinfo(int dirnum, const char *filespec, int mode);
	void	listfiletofile(file_t*, FILE*);
	int		batchflagprompt(smb_t*, file_t* bf[], uint row[], int total, int totalfiles, const char* search = nullptr);

	/* bat_xfer.cpp */
	void	batchmenu(void);
	void	batch_add_list(char *list);
	bool	create_batchup_lst(void);
	bool	create_batchdn_lst(bool native);
	bool	batch_upload(void);
	bool	process_batch_upload_queue(void);
	enum xfer_result	batch_download(int xfrprot, int error = 0);
	bool	start_batch_download(void);

	/* tmp_xfer.cpp */
	void	temp_xfer(void);
	const char*	temp_cmd(int& ex_mode);					/* Returns temp file command line */
	uint	create_filelist(const char *name, int mode);

	/* viewfile.cpp */
	int		viewfile(file_t* f, bool extdesc, const char* search = nullptr);
	bool	viewfile(const char* path);
	bool	viewfilecontents(file_t* f);
	bool	removemovefile(file_t* f, bool remove);
	bool	can_view_file(file_t* f);
	int		find_fview(const char* path);

	/* xtrn.cpp */
	int		external(const char* cmdline, int mode, const char* startup_dir=NULL, const char* drop_var=NULL, const char* drop_path=NULL);
	int		xtrn_mode = 0;
	char	term_env[256]{};

	/* xtrn_sec.cpp */
	void	xtrn_sec(const char* section = "");	/* The external program section  */
	bool	xtrndat(const char* name, const char* dropdir, uchar type, uint tleft
				,uint misc, const xtrn_t* xtrn = nullptr);
	bool	exec_xtrn(uint xtrnnum, bool user_event = false);	/* Executes online external program */
	bool	user_event(user_event_t);			/* Executes user event(s) */
	bool	fixed_events(const char* name, const fevent_t*, int mode); /* Executes fixed (system) user events */
	void	moduserdat(uint xtrnnum);
	const char* xtrn_dropdir(const xtrn_t*, char* buf, size_t);
	bool	dos_drop_path(const char* host_path, uint32_t dir_misc, const char* dos_startup_dir, char* buf, size_t);

	/* logfile.cpp */
	void	logentry(const char *code,const char *entry);
	void	log(const char *str);				/* Writes 'str' to node log */
	void	logch(char ch, bool comma);	/* Writes 'ch' to node log */
	void	logline(const char *code,const char *str); /* Writes 'str' on it's own line in log (LOG_INFO level) */
	void	logline(int level, const char *code,const char *str);
	void	llprintf(int level, const char* code, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 4, 5)))			// 1 is 'this', 2 is 'level', 3 is 'code'
#endif
	;
	void	llprintf(const char* code, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
    __attribute__ ((format (printf, 3, 4)))			// 1 is 'this', 2 is 'code'
#endif
	;

	bool	logofflist(void);              /* List of users logon activity */
	bool	errormsg_inside = false;
	void	errormsg(int line, const char* function, const char *source, const char* action, const char *object
				,int access=0, const char *extinfo=NULL);
	bool	hacklog(const char* prot, const char* text);
	bool	fremove(int line, const char* function, const char *source, const char* path, bool log_all_errors = false) {
		int result = xp_remove_file(path);
		if(result != 0 && (log_all_errors == true || errno != ENOENT))
			errormsg(line, function, source, ERR_REMOVE, path);
		return result == 0;
	}

	/* qwk.cpp */
	uint	qwkmail_last = 0;
	void	qwk_sec(void);
	bool	qwk_download(void);
	bool	qwk_upload(void);
	bool	qwk_lock(fmutex_t*);
	str_list_t user_archive_formats(void);
	uint	total_qwknodes = 0;
	struct qwknode {
		char	id[LEN_QWKID+1];
		char	path[MAX_PATH+1];
		time_t	time;
	}* qwknode = nullptr;
	void	update_qwkroute(char *via);
	void	qwk_success(uint msgcnt, char bi, char prepack);
	void	qwksetptr(int subnum, char *buf, int reset);
	void	qwkcfgline(char *buf,int subnum);
	bool	set_qwk_flag(uint flag);
	uint	resolve_qwkconf(uint confnum, int hubnum=-1);
	struct msg_filters {
		str_list_t ip_can;
		str_list_t host_can;
		str_list_t subject_can;
		str_list_t twit_list;
	};
	bool	qwk_msg_filtered(smbmsg_t* msg, msg_filters);
	bool	qwk_vote(str_list_t ini, const char* section, smb_net_type_t, const char* qnet_id, uint confnum, msg_filters, int hubnum);
	bool	qwk_voting(str_list_t* ini, int offset, smb_net_type_t, const char* qnet_id, uint confnum, msg_filters, int hubnum = -1);
	void	qwk_handle_remaining_votes(str_list_t* ini, smb_net_type_t, const char* qnet_id, int hubnum = -1);

	/* pack_qwk.cpp */
	bool	pack_qwk(char *packet, uint *msgcnt, bool prepack, enum qwkjob_result* reason = NULL);

	/* un_qwk.cpp */
	bool	unpack_qwk(char *packet,uint hubnum);

	/* pack_rep.cpp */
	bool	pack_rep(uint hubnum, uint* packed = NULL);

	/* un_rep.cpp */
	bool	unpack_rep(char* repfile=NULL);

	/* msgtoqwk.cpp */
	int		msgtoqwk(smbmsg_t* msg, FILE *qwk_fp, int mode, smb_t*, int conf, FILE* hdrs_dat, FILE* voting_dat = NULL);

	/* qwktomsg.cpp */
	bool	qwk_new_msg(uint confnum, smbmsg_t* msg, char* hdrblk, int offset, str_list_t headers, bool parse_sender_hfields);
	bool	qwk_import_msg(FILE *qwk_fp, char *hdrblk, uint blocks, uint fromhub, smb_t*
				,uint touser, smbmsg_t* msg, bool* dupe);

	/* fido.cpp */
	bool	netmail(const char *into, const char *subj = NULL, int mode = WM_NONE, smb_t* resmb = NULL, smbmsg_t* remsg = NULL, str_list_t cc = NULL);
	void	qwktonetmail(FILE *rep, char *block, char *into, uint fromhub = 0);
	bool	lookup_netuser(char *into);

	bool	inetmail(const char *into, const char *subj = NULL, int mode = WM_NONE, smb_t* resmb = NULL, smbmsg_t* remsg = NULL, str_list_t cc = NULL);
	bool	qnetmail(const char *into, const char *subj = NULL, int mode = WM_NONE, smb_t* resmb = NULL, smbmsg_t* remsg = NULL);

	/* useredit.cpp */
	void	useredit(int usernumber);
	int		searchup(const struct bool_expr*, int usernum);
	int		searchdn(const struct bool_expr*, int usernum);
	void	user_config(user_t* user);
	bool	purgeuser(int usernumber);

	/* ver.cpp */
	void	ver(int p_mode = P_CENTER | P_80COLS, bool verbose = false);

	/* scansubs.cpp */
	void	scansubs(int mode);
	void	scanallsubs(int mode);
	void	new_scan_cfg(uint misc);
	void	new_scan_ptr_cfg(void);

	/* scandirs.cpp */
	void	scanalldirs(int mode);
	void	scandirs(int mode);

	#define nosound()
	#define checkline()

	void	catsyslog(int crash);

	/* telgate.cpp */
	bool	telnet_gate(char* addr, uint mode, unsigned timeout=10 	// See TG_* for mode bits
		,str_list_t send_strings=NULL, char* client_user_name=NULL, char* server_user_name=NULL, char* term_type=NULL);

	/* sftp.cpp */
	bool init_sftp();
	bool sftp_end(void);

};

// Declares a prompt's command keys for its lifetime, then restores the
// previous declaration
class cmd_keys_scope {
	sbbs_t* sbbs;
	char    saved_keys[sizeof(sbbs_t::cur_cmd_keys)];
	bool    saved_declared;
	char    saved_quit_key;
public:
	cmd_keys_scope(sbbs_t* sbbs, const char* keys);
	~cmd_keys_scope();
};

// Marks the output displayed during its lifetime as (not) abortable by the
// user, then restores the previous state
class noabort_scope {
	sbbs_t* sbbs;
	bool    saved;
public:
	noabort_scope(sbbs_t* sbbs, bool noabort) : sbbs(sbbs), saved(sbbs->output_noabort) { sbbs->output_noabort = noabort; }
	~noabort_scope() { sbbs->output_noabort = saved; }
};

#include "terminal.h"

#endif /* __cplusplus && JAVASCRIPT */

#endif /* SBBS_H_ */
