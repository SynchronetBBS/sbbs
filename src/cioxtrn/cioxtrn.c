#include <Windows.h>
#include <stdio.h>
#include "genwrap.h"
#include "ciolib.h"
#include "ansi_cio.h"
#include "../doors/termgfx/keymode.h"

HANDLE				console_output;
HANDLE				console_input;
int					terminate=0;
int					input_thread_running=0;
int					output_thread_running=0;
struct text_info ti;

enum key_modifier {
	 CIO_MOD_SHIFT
	,CIO_MOD_CONTROL
	,CIO_MOD_ALT
};

int					shift=0;
int					alt=0;
int					ctrl=0;
int					force_redraw=0;
int					display_top=1;
int					all_keys=0;		/* to the program: no hot keys or doorway mode */
int					term_cols=0;	/* when known, the terminal isn't asked */
int					term_rows=0;
volatile LONG		initialized=0;
HANDLE				init_event;

/* Stolen from win32cio.c */
struct keyvals {
	int	VirtualKeyCode
		,Key
		,Shift
		,CTRL
		,ALT;
};

/* Get this from win32cio.c */
CIOLIBEXPORTVAR const struct keyvals keyval[];

int read_keys(void);

SHORT char_key(int ch)
{
	if(ch==3)	/* Not VK_CANCEL */
		return 0x0200 | 'C';
	return VkKeyScan(ch);
}

/* ciolib discards what it has read when it finishes initializing, and then
 * waits forever for it to be used. So don't read past the size report before then.
 */
int read_terminal(void)
{
	static char report[32];
	static size_t report_pos;
	static int reported;
	int ch;

	if(term_cols && !reported) {
		if(!report_pos)
			sprintf(report, "\033[%d;%dR", term_rows, term_cols);
		ch=report[report_pos++];
	}
	else {
		if(reported && !initialized)
			WaitForSingleObject(init_event, INFINITE);
		if(all_keys && (reported || !term_cols))
			return read_keys();
		ch=ansi_readbyte_cb();
		if(ch<0 && term_cols && feof(stdin))
			ExitProcess(1);	/* The BBS is gone: end the program too */
	}
	if(ch=='R')
		reported=1;
	return ch;
}

/* A key that ciolib can't represent, for input_thread() */
struct extra_key {
	WORD	key;
	BYTE	ascii;
	BYTE	mods;	/* TERMGFX_MOD_* */
};
#define EXTRA_KEYS		64
#define EXTRA_KEY_CODE	0x0100	/* What getch() returns for one */

#define ALT_TIMEOUT		50		/* Esc and a key are Alt-key when this close (ms) */
#define SEQ_TIMEOUT		500		/* For the rest of a sequence (ms) */

struct extra_key	extra_keys[EXTRA_KEYS];
unsigned			extra_head=0;
unsigned			extra_tail=0;

enum { KEYMODE_NONE, KEYMODE_EVDEV, KEYMODE_KITTY };
volatile LONG		keymode_wanted=KEYMODE_NONE;
int					keymode=KEYMODE_NONE;

unsigned char		unread[128];	/* Decoded, for ciolib */
size_t				unread_len=0;
size_t				unread_pos=0;

void unread_bytes(const char *str, size_t len)
{
	if(unread_pos==unread_len)
		unread_pos=unread_len=0;
	if(len>sizeof(unread)-unread_len)
		len=sizeof(unread)-unread_len;
	memcpy(unread+unread_len, str, len);
	unread_len+=len;
}

void send_key(int key, int ascii, int mods)
{
	struct extra_key *extra=&extra_keys[extra_head%EXTRA_KEYS];

	if(extra_head-extra_tail>=EXTRA_KEYS)
		return;
	extra->key=key;
	extra->ascii=ascii;
	extra->mods=mods;
	extra_head++;
	unread_bytes("\0\1", 2);	/* EXTRA_KEY_CODE */
}

void send_char(int ch, int mods)
{
	SHORT s;

	/* Not the Ctrl-letter equivalent */
	if(ch==8 || ch==9 || ch==13 || ch==27) {
		send_key(ch, ch, mods);		/* Same values as VK_BACK, etc. */
		return;
	}
	s=char_key(ch);
	if(s==-1)
		return;
	if(s & 0x0100)
		mods|=TERMGFX_MOD_SHIFT;
	if(s & 0x0200)
		mods|=TERMGFX_MOD_CTRL;
	send_key(s & 0xff, ch, mods);
}

/* Returns the next byte from the BBS, -1 if there's none in time */
int next_byte(DWORD timeout)
{
	static unsigned char buf[256];
	static DWORD len;
	static DWORD pos;
	HANDLE in=GetStdHandle(STD_INPUT_HANDLE);
	DWORD start=GetTickCount();
	DWORD avail;

	while(pos==len) {
		if(timeout!=INFINITE) {
			if(!PeekNamedPipe(in, NULL, 0, NULL, &avail, NULL))
				return -1;
			if(!avail) {
				if(GetTickCount()-start>=timeout)
					return -1;
				SLEEP(1);
				continue;
			}
		}
		pos=len=0;
		if(!ReadFile(in, buf, sizeof(buf), &len, NULL) || !len) {
			len=0;
			if(term_cols)
				ExitProcess(1);	/* The BBS is gone: end the program too */
			return -1;
		}
	}
	return buf[pos++];
}

/* Everything but Alt with a character arrives as translated input too */
void physical_keys(const char *par, int pressed)
{
	static int held;
	int code;
	int mod;
	char *p;

	while(*par) {
		code=strtol(par, &p, 10);
		if(p==par)
			break;
		par=*p==';' ? p+1 : p;
		/* The right Alt key may be AltGr */
		mod=code==100 ? 0 : termgfx_evdev_modifier(code);
		if(mod) {
			if(pressed)
				held|=mod;
			else
				held&=~mod;
			continue;
		}
		if(!pressed || !(held&TERMGFX_MOD_ALT) || code<2 || code>53 || code==14 || code==15 || code==28)
			continue;
		if(termgfx_evdev_ascii(code, FALSE))
			send_char(termgfx_evdev_ascii(code, held&TERMGFX_MOD_SHIFT), held);
	}
}

void kitty_key(int key, int mods)
{
	/* Keypad, from 57399 */
	static const char keypad[]="0123456789./*-+\r=";
	/* From 57417 */
	static const BYTE keypad_nav[]={VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_PRIOR
		, VK_NEXT, VK_HOME, VK_END, VK_INSERT, VK_DELETE};
	char ch;

	if(key>=57417 && key<57417+(int)sizeof(keypad_nav)) {
		send_key(keypad_nav[key-57417], 0, mods);
		return;
	}
	if(key>=57399 && key<57399+(int)sizeof(keypad)-1)
		key=keypad[key-57399];
	if(key<=0 || key>0x7f)
		return;
	if(key==0x7f)
		key=8;
	if(mods&TERMGFX_MOD_CTRL) {
		if(key==' ' || (key>='@' && key<=0x7e)) {
			ch=key & 0x1f;
			/* As without this protocol, for Ctrl-C's sake */
			if(mods==TERMGFX_MOD_CTRL && ch && ch!=10 && ch!=27)
				unread_bytes(&ch, 1);
			else
				send_char(ch, mods);
			return;
		}
	}
	send_char(mods&TERMGFX_MOD_SHIFT ? toupper(key) : key, mods);
}

/* Returns FALSE if ciolib should have a go at it */
int control_sequence(char *par, char final)
{
	char *p;
	int key;
	int event;
	int mod;
	int mods=0;
	int len=strlen(par);

	if(*par=='=' && (final=='K' || final=='k')) {
		physical_keys(par+1, final=='K');
		return TRUE;
	}
	if(*par=='<' && final=='c') {
		for(p=par; (p=strchr(p, ';'))!=NULL; ) {
			if(strtol(p+1, &p, 10)==8)
				keymode_wanted=KEYMODE_EVDEV;
		}
		return TRUE;
	}
	if(*par=='?' && final=='u') {
		if(keymode_wanted==KEYMODE_NONE)
			keymode_wanted=KEYMODE_KITTY;
		return TRUE;
	}
	if(*par && !isdigit(*par))
		return FALSE;

	key=termgfx_kitty_parse(par, len, &mod, &event);
	if(termgfx_kitty_shift(mod))
		mods|=TERMGFX_MOD_SHIFT;
	if(termgfx_kitty_alt(mod))
		mods|=TERMGFX_MOD_ALT;
	if(termgfx_kitty_ctrl(mod))
		mods|=TERMGFX_MOD_CTRL;
	if(final=='u' && *par) {
		if(event!=3)
			kitty_key(key, mods);
		return TRUE;
	}
	/* ciolib knows the ones without modifiers */
	if(strchr(par, ';')==NULL && !(keymode_wanted==KEYMODE_KITTY && !*par && strchr("PQS", final)))
		return FALSE;
	if(event==3)
		return TRUE;
	switch(final) {
		case 'A': key=VK_UP; break;
		case 'B': key=VK_DOWN; break;
		case 'C': key=VK_RIGHT; break;
		case 'D': key=VK_LEFT; break;
		case 'F': key=VK_END; break;
		case 'H': key=VK_HOME; break;
		case 'P': key=VK_F1; break;
		case 'Q': key=VK_F2; break;
		case 'S': key=VK_F4; break;
		case '~':
			if(key==1 || key==7)
				key=VK_HOME;
			else if(key==2)
				key=VK_INSERT;
			else if(key==3)
				key=VK_DELETE;
			else if(key==4 || key==8)
				key=VK_END;
			else if(key==5)
				key=VK_PRIOR;
			else if(key==6)
				key=VK_NEXT;
			else if(key>=11 && key<=15)
				key=VK_F1+key-11;
			else if(key>=17 && key<=21)
				key=VK_F6+key-17;
			else if(key==23 || key==24)
				key=VK_F11+key-23;
			else
				return FALSE;
			break;
		default:
			return FALSE;
	}
	send_key(key, 0, mods);
	return TRUE;
}

/* Decodes the keys that ciolib doesn't, passing it the rest */
int read_keys(void)
{
	static int	next=-1;
	char		seq[64]="\033";
	size_t		len;
	DWORD		start;
	int			together;
	int			ch;

	while(unread_pos==unread_len) {
		ch=next>=0 ? next : next_byte(INFINITE);
		next=-1;
		if(ch<0)
			return ch;
		if(ch==0) {		/* Ctrl-Space or Ctrl-@ */
			send_char(0, 0);
			continue;
		}
		if(ch!=27)
			return ch;

		start=GetTickCount();
		ch=next_byte(SEQ_TIMEOUT);
		together=GetTickCount()-start<ALT_TIMEOUT;
		if(ch=='[' || ch=='O') {
			len=1;
			seq[len++]=ch;
			next=next_byte(ALT_TIMEOUT);
			if(next>=0) {
				while(next>=0 && len<sizeof(seq)-1) {
					ch=next;
					seq[len++]=ch;
					next=-1;
					if(seq[1]=='O' || ch<' ' || ch>='@')
						break;
					next=next_byte(SEQ_TIMEOUT);
				}
				seq[len]=0;
				if(ch>='@' && seq[1]=='[') {
					seq[len-1]=0;
					if(control_sequence(seq+2, ch))
						continue;
					seq[len-1]=ch;
				}
				if(ch>='@')
					unread_bytes(seq, len);
				else {
					send_char(27, 0);
					unread_bytes(seq+1, len-1);
				}
				continue;
			}
		}
		if(ch>0 && ch<0x80 && ch!=27 && together)
			send_char(ch==0x7f ? 8 : ch, TERMGFX_MOD_ALT);
		else {
			send_char(27, 0);
			next=ch;
		}
	}
	return unread[unread_pos++];
}

int write_terminal(const unsigned char *str, size_t len)
{
	if(term_cols && !initialized)	/* The size query */
		return 1;
	return ansi_writestr_cb(str, len);
}

void frobkey(int press, int release, int scan, int key, int ascii)
{
	INPUT_RECORD		ckey;
	DWORD d;
	SHORT s;

	ckey.EventType=KEY_EVENT;
	ckey.Event.KeyEvent.dwControlKeyState=0;
	if(alt)
		ckey.Event.KeyEvent.dwControlKeyState |= LEFT_ALT_PRESSED;
	if(ctrl)
		ckey.Event.KeyEvent.dwControlKeyState |= LEFT_CTRL_PRESSED;
	if(shift)
		ckey.Event.KeyEvent.dwControlKeyState |= SHIFT_PRESSED;
	ckey.Event.KeyEvent.wRepeatCount=1;
	ckey.Event.KeyEvent.wVirtualKeyCode=key;	/* ALT key */
	ckey.Event.KeyEvent.wVirtualScanCode=scan;
	ckey.Event.KeyEvent.uChar.AsciiChar=ascii;
	if(press) {
		ckey.Event.KeyEvent.bKeyDown=TRUE;
		d=0;
		while(!d) {
			if(!WriteConsoleInput(console_input, &ckey, 1, &d))
				d=0;
		}
	}
	if(release) {
		ckey.Event.KeyEvent.bKeyDown=FALSE;
		d=0;
		while(!d) {
			if(!WriteConsoleInput(console_input, &ckey, 1, &d))
				d=0;
		}
	}
}

void toggle_modifier(enum key_modifier modify)
{
	int *mod;
	WORD key;

	switch(modify) {
		case CIO_MOD_SHIFT:
			mod=&shift;
			key=VK_SHIFT;
			break;
		case CIO_MOD_CONTROL:
			mod=&ctrl;
			key=VK_CONTROL;
			break;
		case CIO_MOD_ALT:
			mod=&alt;
			key=VK_MENU;
			break;
	}
	*mod=!(*mod);
	frobkey((*mod), !(*mod), MapVirtualKey(key, 0), key, 0);
}

void set_keymode(int mode)
{
	const char *str="";

	/* Ordinary typing still arrives as text, so the caller's keyboard layout applies */
	if(mode==KEYMODE_EVDEV)
		str="\033[=1h";
	else if(mode==KEYMODE_KITTY)
		str="\033[>1u";
	else if(keymode==KEYMODE_EVDEV)
		str="\033[=1l";
	else if(keymode==KEYMODE_KITTY)
		str="\033[<u";
	if(*str)
		write_terminal((const unsigned char *)str, strlen(str));
	keymode=mode;
}

BOOL WINAPI ctrl_handler(DWORD type)
{
	/* For the program, not this process */
	return type==CTRL_C_EVENT || type==CTRL_BREAK_EVENT;
}

void input_thread(void *args)
{
	int					key=-1;
	int					lastkey;
	INPUT_RECORD		ckey;
	int i;
	DWORD d;
	SHORT s;
	struct extra_key *extra;

	input_thread_running=1;
	while(!terminate) {
		if(kbhit()) {
			lastkey=key;
			key=getch();
			if(key==0 || key == 0xe0) {
				key|=getch()<<8;
				if (key == CIO_KEY_LITERAL_E0)
					key = 0xe0;
			}
			if(all_keys && key==EXTRA_KEY_CODE) {
				extra=&extra_keys[extra_tail%EXTRA_KEYS];
				if(((extra->mods&TERMGFX_MOD_SHIFT)!=0) != (shift!=0))
					toggle_modifier(CIO_MOD_SHIFT);
				if(((extra->mods&TERMGFX_MOD_CTRL)!=0) != (ctrl!=0))
					toggle_modifier(CIO_MOD_CONTROL);
				if(((extra->mods&TERMGFX_MOD_ALT)!=0) != (alt!=0))
					toggle_modifier(CIO_MOD_ALT);
				frobkey(TRUE, TRUE, MapVirtualKey(extra->key, 0), extra->key, extra->ascii);
				extra_tail++;
				goto RELEASE;
			}
			if(key==1 && !all_keys) {
				toggle_modifier(CIO_MOD_ALT);
				if(alt)
					continue;
			}
			if(key==18 && !all_keys) {	/* CTRL-R */
				if(lastkey != 18) {
					force_redraw=1;
					continue;
				}
			}
			if(key==26 && !all_keys) {	/* CTRL-Z */
				force_redraw=1;
				display_top=!display_top;
				if(lastkey != 26)
					continue;
			}
			if(key==3 && GetConsoleMode(console_input, &d) && (d&ENABLE_PROCESSED_INPUT)) {
				/* WriteConsoleInput() doesn't raise the signal, and the
				 * signal doesn't discard a partly typed line, but Esc does
				 */
				if(d&ENABLE_LINE_INPUT)
					frobkey(TRUE, TRUE, MapVirtualKey(VK_ESCAPE, 0), VK_ESCAPE, 27);
				GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0);
				continue;
			}
			if(key==0x7f)	/* DEL, not Ctrl-Backspace */
				key=8;
			if(key==8 || key==9 || key==10 || key==13 || key==27) {
				s=VkKeyScan(key);

				/* No translation */
				if(s==-1)
					continue;

				if(ctrl)
					toggle_modifier(CIO_MOD_CONTROL);
				if(shift)
					toggle_modifier(CIO_MOD_SHIFT);

				frobkey(TRUE, TRUE, MapVirtualKey(s & 0xff, 0), s&0xff, key);
			}
			else if(key < 256) {
				s=char_key(key);

				/* No translation */
				if(s==-1)
					continue;

				/* Make the mod states match up... */
				/* Wish I had a ^^ operator */
				if(((s & 0x0100) == 0x0100) != (shift != 0))
					toggle_modifier(CIO_MOD_SHIFT);
				if(((s & 0x0200) == 0x0200) != (ctrl != 0))
					toggle_modifier(CIO_MOD_CONTROL);
				/* ALT is handled via CTRL-A, not here */
				/* if(((s & 0x0400) == 0x0400) != (alt != 0))
					toggle_modifier(CIO_MOD_ALT); */

				frobkey(TRUE, TRUE, MapVirtualKey(s & 0xff, 0), s&0xff, key);
			}
			else {
				/* Check if CTRL or ALT are "pressed" */
				for(i=0;keyval[i].Key;i++) {
					if(keyval[i].Key==key)
						break;
					if(keyval[i].Shift==key) {
						/* Release the CTRL key */
						if(ctrl)
							toggle_modifier(CIO_MOD_CONTROL);
						/* Press the SHIFT key */
						if(!shift)
							toggle_modifier(CIO_MOD_SHIFT);
						break;
					}
					if(keyval[i].CTRL==key) {
						/* Release the shift key */
						if(shift)
							toggle_modifier(CIO_MOD_SHIFT);
						/* Press the CTRL key */
						if(!ctrl)
							toggle_modifier(CIO_MOD_CONTROL);
						break;
					}
					if(keyval[i].ALT==key) {
						/* Release the shift key */
						if(shift)
							toggle_modifier(CIO_MOD_SHIFT);
						/* Release the CTRL key */
						if(ctrl)
							toggle_modifier(CIO_MOD_CONTROL);
						/* Press the ALT key */
						if(!alt)
							toggle_modifier(CIO_MOD_ALT);
						break;
					}
				}
				frobkey(TRUE, TRUE, key>>8, MapVirtualKey(key>>8, 1), 0);
			}
RELEASE:
			if(alt)
				toggle_modifier(CIO_MOD_ALT);
			if(ctrl)
				toggle_modifier(CIO_MOD_CONTROL);
			if(shift)
				toggle_modifier(CIO_MOD_SHIFT);
		}
		else
			SLEEP(1);
	}
	input_thread_running=0;
}

void output_thread(void *args)
{
	SMALL_RECT			screen_area;
	CHAR_INFO			*from_screen;
	unsigned char		*write_buf;
	unsigned char		*current_screen;
	CONSOLE_SCREEN_BUFFER_INFO console_output_info;
	COORD				size;
	COORD				pos;
	int i,j;
	int last_display_top=display_top;
	int last_pass;
	/* ASCII look-alikes of the CP437 characters below space */
	static const char lookalike[]=" @@*****o#o%&dn*><|!PS_|^v><L-^v";

	GetConsoleScreenBufferInfo(console_output, &console_output_info);
	pos.X=0;
	pos.Y=0;
	size.X=ti.screenwidth;
	size.Y=ti.screenheight;

	from_screen=(CHAR_INFO *)malloc(sizeof(CHAR_INFO)*ti.screenheight*ti.screenwidth);
	write_buf=(unsigned char *)malloc(2*ti.screenheight*ti.screenwidth);
	current_screen=(unsigned char *)malloc(2*ti.screenheight*ti.screenwidth);
	puttext_can_move=1;

	output_thread_running=1;
	do {
		last_pass=terminate;
		if(keymode_wanted!=keymode)
			set_keymode(keymode_wanted);
		SLEEP(10);

		/* Read the console screen buffer */
		if(display_top) {
			if(!last_display_top)
				force_redraw=1;
			last_display_top=1;
			screen_area.Left=console_output_info.srWindow.Left;
			screen_area.Right=console_output_info.srWindow.Left+ti.screenwidth-1;
			screen_area.Top=console_output_info.srWindow.Top;
			screen_area.Bottom=console_output_info.srWindow.Top+ti.screenheight-1;
		}
		else {
			if(last_display_top)
				force_redraw=1;
			last_display_top=0;
			screen_area.Left=console_output_info.srWindow.Right-ti.screenwidth+1;
			screen_area.Right=console_output_info.srWindow.Right;
			screen_area.Top=console_output_info.srWindow.Bottom-ti.screenheight+1;
			screen_area.Bottom=console_output_info.srWindow.Bottom;
		}
		ReadConsoleOutput(console_output, from_screen, size, pos, &screen_area);

		/* Translate to a ciolib buffer */
		j=0;
		for(i=0; i<ti.screenwidth*ti.screenheight; i++) {
			write_buf[j]=from_screen[i].Char.AsciiChar;
			if(all_keys && write_buf[j]<' ')
				write_buf[j]=lookalike[write_buf[j]];
			j++;
			write_buf[j++]=from_screen[i].Attributes & 0xff;
		}

		if(force_redraw) {
			clrscr();
			puttext(1,1,ti.screenwidth,ti.screenheight,write_buf);
			force_redraw=0;
		}
		else {
			/* Compare against the current screen */
			gettext(1,1,ti.screenwidth,ti.screenheight,current_screen);
			if(memcmp(current_screen,write_buf,2*ti.screenwidth*ti.screenheight))
				puttext(1,1,ti.screenwidth,ti.screenheight,write_buf);
		}

		/* Update cursor position and read console size */
		if(GetConsoleScreenBufferInfo(console_output, &console_output_info))
			gotoxy(console_output_info.dwCursorPosition.X+1,console_output_info.dwCursorPosition.Y+1);
	} while(!last_pass);
	output_thread_running=0;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE pinst, char *cmd, int cshow)
{
	PROCESS_INFORMATION	process_info;
	STARTUPINFO			startup_info;
	COORD				size;
	SMALL_RECT			screen_area;
	SMALL_RECT			tiny={0,0,0,0};
	HANDLE				ntvdm;
	HANDLE				job;
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
	DWORD d;
	SECURITY_ATTRIBUTES	sec_attrib;

	/* Command-line arguments */
	for(;;cmd++) {
		if(!(*cmd))
			goto USAGE;
		if(*cmd=='-' || *cmd=='/') {
			/* Command line argument... */
			cmd++;
			switch(*cmd) {
				case 't':
				case 'T':
					display_top=1;
					break;
				case 'b':
				case 'B':
					display_top=0;
					break;
				case 'k':
				case 'K':
					all_keys=1;
					break;
				case 's':
				case 'S':
					term_cols=strtol(cmd+1, &cmd, 10);
					if(*cmd!='x')
						goto USAGE;
					term_rows=strtol(cmd+1, &cmd, 10);
					if(term_cols<1 || term_cols>999 || term_rows<1 || term_rows>999)
						goto USAGE;
					cmd--;
					break;
				default:
					goto USAGE;
			}
		}
		else
			if(!isspace(*cmd))
				break;
	}

	init_event=CreateEvent(NULL, TRUE, FALSE, NULL);
	ciolib_ansi_readbyte_cb=read_terminal;
	ciolib_ansi_writestr_cb=write_terminal;
	initciolib(CIOLIB_MODE_ANSI);
	initialized=1;
	SetEvent(init_event);
	if(all_keys) {		/* Before clearing the screen, in case they're displayed */
		write_terminal("\033[<0c", 5);	/* SyncTERM? */
		write_terminal(termgfx_keymode_query_kitty, strlen(termgfx_keymode_query_kitty));
	}
	if(term_cols)
		write_terminal("\033[0m\033[2J\033[H", 11);
	if(!all_keys)
		ansi_ciolib_setdoorway(1);
	gettextinfo(&ti);
	FreeConsole();

	if(!AllocConsole()) {
		ansi_ciolib_setdoorway(0);
		return(1);
	}

	SetConsoleCtrlHandler(NULL, FALSE);	/* Don't have the program inherit ignoring Ctrl-C */
	SetConsoleCtrlHandler(ctrl_handler, TRUE);

	memset(&sec_attrib,0,sizeof(sec_attrib));
	sec_attrib.nLength=sizeof(sec_attrib);
	sec_attrib.bInheritHandle=TRUE;

	console_output=CreateFile("CONOUT$", GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sec_attrib, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0L);
	if(console_output==INVALID_HANDLE_VALUE) {
		printf("CONOUT Error: %u\r\n",GetLastError());
		ansi_ciolib_setdoorway(0);
		return(1);
	}
	console_input=CreateFile("CONIN$", GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sec_attrib, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0L);
	if(console_input==INVALID_HANDLE_VALUE) {
		printf("CONIN Error: %u\r\n",GetLastError());
		ansi_ciolib_setdoorway(0);
		return(1);
	}

	size.X=ti.screenwidth;
	size.Y=ti.screenheight;
	screen_area.Left=0;
	screen_area.Right=size.X-1;
	screen_area.Top=0;
	screen_area.Bottom=size.Y-1;

	SetConsoleCP(437);
	SetConsoleOutputCP(437);

	/* Size console to size: the window must never be larger than the buffer */
	SetConsoleWindowInfo(console_output, TRUE, &tiny);
	SetConsoleScreenBufferSize(console_output, size);
	SetConsoleWindowInfo(console_output, TRUE, &screen_area);

	memset(&startup_info, 0, sizeof(startup_info));
	startup_info.cb=sizeof(startup_info);
	startup_info.hStdInput=console_input;
	startup_info.hStdOutput=console_output;
	startup_info.hStdError=console_output;
	startup_info.dwFlags = STARTF_USESTDHANDLES;

	if(!CreateProcess(NULL	/* Read name from command line */
			, cmd
			, NULL
			, NULL
			, TRUE	/* Inherit Handles */
			, CREATE_SEPARATE_WOW_VDM | CREATE_SUSPENDED
			, NULL
			, NULL
			, &startup_info
			, &process_info
			)) {
		printf("Error: %u\r\n",GetLastError());
		ansi_ciolib_setdoorway(0);
		return(1);
	}
	/* If this process is terminated, end the program (and its children) too */
	job=CreateJobObject(NULL, NULL);
	memset(&limits, 0, sizeof(limits));
	limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
	AssignProcessToJobObject(job, process_info.hProcess);
	ResumeThread(process_info.hThread);
	CloseHandle(process_info.hThread);
	ntvdm=OpenProcess(PROCESS_TERMINATE, FALSE, process_info.dwProcessId);

	/* Handle input */
	_beginthread(input_thread,0,NULL);
	/* Handle output */
	_beginthread(output_thread,0,NULL);

	while(1) {
		if(GetExitCodeProcess(process_info.hProcess, &d)) {
			if(d != STILL_ACTIVE) {
				/* What the program started and left running may continue */
				limits.BasicLimitInformation.LimitFlags=0;
				SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
				terminate=1;
				while(input_thread_running || output_thread_running)
					SLEEP(1);
				TerminateProcess(ntvdm,0);
				CloseHandle(ntvdm);
				CloseHandle(console_output);
				CloseHandle(console_input);
				CloseHandle(process_info.hProcess);
				FreeConsole();
				if(!all_keys)
					ansi_ciolib_setdoorway(0);
				set_keymode(KEYMODE_NONE);
				suspendciolib();
				return(d);
			}
		}
		SLEEP(1);
	}

USAGE:
	puts(	"\r\nUsage:"
			"\r\ncioxtrn [ -t | -b ] [ -k ] [ -s<cols>x<rows> ] <command>"
			"\r\n"
			"\r\n-t and -b select default behaviour if the console window is resized."
			"\r\n-t Displays the top of the window"
			"\r\n-b displays the bottom of the window"
			"\r\n-k passes all keys to the program: no hot keys (Ctrl-A, Ctrl-R, Ctrl-Z)"
			"\r\n   or doorway mode"
			"\r\n-s sets the terminal size, instead of asking the terminal"
			"\r\n"
			"\r\n<command> is the command to execute with redirected IO");
	return(0);
}

int CIOLIB_main(int argc, char **argv, char **env)
{
	printf("I'm sorry, this program is currently broken.\r\n");
	exit(1);
	return(1);
}
