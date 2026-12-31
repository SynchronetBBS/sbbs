/* Synchronet Control Panel (GUI Borland C++ Builder Project for Win32) */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html		    *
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

//---------------------------------------------------------------------
#include <vcl.h>
#pragma hdrstop

#include "MainFormUnit.h"
#include "TextFileEditUnit.h"
#include "TelnetCfgDlgUnit.h"
#include "soundCfgDlgUnit.h"
#include "ProxyCfgDlgUnit.h"
#include <stdio.h>			// sprintf()
#include <mmsystem.h>		// sndPlaySound()
//---------------------------------------------------------------------
#pragma resource "*.dfm"
TTelnetCfgDlg *TelnetCfgDlg;
//--------------------------------------------------------------------- 
__fastcall TTelnetCfgDlg::TTelnetCfgDlg(TComponent* AOwner)
	: TForm(AOwner)
{
}
//---------------------------------------------------------------------
static AnsiString duration_or_disabled(double value)
{
    char str[64];

    if(value == 0)
        return "Disabled";
    return duration_to_str(value, str, sizeof str);
}
//---------------------------------------------------------------------
static AnsiString port_or_disabled(uint16_t port)
{
    if(port == 0)
        return "Disabled";
    return AnsiString((int)port);
}
//---------------------------------------------------------------------
// Parses each entry's port the way xpms_add_list() does
static bool interfaces_have_port(AnsiString interfaces, int port)
{
    str_list_t list = strListSplitCopy(NULL, interfaces.c_str(), ",");
    bool found = false;

    for(size_t i = 0; list != NULL && list[i] != NULL && !found; i++) {
        char* host = list[i];
        SKIP_WHITESPACE(host);
        char* p = strrchr(host, ':');
        if(strchr(host, '[') == NULL && p != NULL && strchr(host, ':') != p)
            p = NULL;
        if(host[0] == '[') {
            char* p2 = strrchr(host, ']');
            if(p2 > p)
                p = NULL;
        }
        if(p != NULL && atoi(p + 1) == port)
            found = true;
    }
    strListFree(&list);
    return found;
}
//---------------------------------------------------------------------
void __fastcall TTelnetCfgDlg::FormShow(TObject *Sender)
{
    char str[256];

    if(MainForm->bbs_startup.telnet_interfaces==NULL)
        TelnetInterfaceEdit->Text="<ANY>";
    else {
        strListCombine(MainForm->bbs_startup.telnet_interfaces, str, sizeof(str)-1, ",");
        TelnetInterfaceEdit->Text=AnsiString(str);
    }

    if(MainForm->bbs_startup.rlogin_interfaces==NULL)
        RLoginInterfaceEdit->Text="<ANY>";
    else {
        strListCombine(MainForm->bbs_startup.rlogin_interfaces, str, sizeof(str)-1, ",");
        RLoginInterfaceEdit->Text=AnsiString(str);
    }

    if(MainForm->bbs_startup.ssh_interfaces==NULL)
        SshInterfaceEdit->Text="<ANY>";
    else {
        strListCombine(MainForm->bbs_startup.ssh_interfaces, str, sizeof(str)-1, ",");
        SshInterfaceEdit->Text=AnsiString(str);
    }
    SshConnTimeoutEdit->Text = duration_to_str(MainForm->bbs_startup.ssh_connect_timeout, str, sizeof str);
    SFTPMaxInactivityEdit->Text = duration_or_disabled(MainForm->bbs_startup.max_sftp_inactivity);

	TelnetPortEdit->Text=AnsiString((int)MainForm->bbs_startup.telnet_port);
	RLoginPortEdit->Text=AnsiString((int)MainForm->bbs_startup.rlogin_port);
	SshPortEdit->Text=AnsiString((int)MainForm->bbs_startup.ssh_port);

	FirstNodeEdit->Text=AnsiString((int)MainForm->bbs_startup.first_node);
	LastNodeEdit->Text=AnsiString((int)MainForm->bbs_startup.last_node);
    if(MainForm->bbs_startup.max_concurrent_connections == 0)
        MaxConConEdit->Text="N/A";
    else
        MaxConConEdit->Text=AnsiString((int)MainForm->bbs_startup.max_concurrent_connections);
    AutoStartCheckBox->Checked=MainForm->SysAutoStart;
    LogFileCheckBox->Checked=MainForm->TelnetLogFile;
    CmdLogCheckBox->Checked=MainForm->bbs_startup.options&BBS_OPT_DEBUG_TELNET;
    TelnetGaCheckBox->Checked
    	=!(MainForm->bbs_startup.options&BBS_OPT_NO_TELNET_GA);
    TelnetUsernameCheckBox->Checked
        = (MainForm->bbs_startup.options & BBS_OPT_TELNET_USERNAME) != 0;
	XtrnMinCheckBox->Checked=MainForm->bbs_startup.options&BBS_OPT_XTRN_MINIMIZED;
    AutoLogonCheckBox->Checked=MainForm->bbs_startup.options&BBS_OPT_AUTO_LOGON;
    HostnameCheckBox->Checked
        =!(MainForm->bbs_startup.options&BBS_OPT_NO_HOST_LOOKUP);
    DosSupportCheckBox->Checked
        =!(MainForm->bbs_startup.options&BBS_OPT_NO_DOS);

    RLoginEnabledCheckBox->Checked
        =MainForm->bbs_startup.options&BBS_OPT_ALLOW_RLOGIN;
    SshEnabledCheckBox->Checked
        =MainForm->bbs_startup.options&BBS_OPT_ALLOW_SSH;
    SFTPEnabledCheckBox->Checked
        =MainForm->bbs_startup.options&BBS_OPT_ALLOW_SFTP;

    EventsCheckBox->Checked
        =!(MainForm->bbs_startup.options&BBS_OPT_NO_EVENTS);
    EventLogLevelComboBox->ItemIndex = MainForm->bbs_startup.event_log_level;
    EventsLogFileCheckBox->Checked
        = !(MainForm->bbs_startup.options & BBS_OPT_NO_EVENT_LOG_FILE);
    QWKEventsCheckBox->Checked
        = !(MainForm->bbs_startup.options & BBS_OPT_NO_QWK_EVENTS);
    NewDayEventsCheckBox->Checked
        = !(MainForm->bbs_startup.options & BBS_OPT_NO_NEWDAY_EVENTS);

    MaxClientsErrorCheckBox->Checked = MainForm->bbs_startup.max_clients_error;
    LoginArsEdit->Text = AnsiString(MainForm->bbs_startup.login_ars);
    TermWidthEdit->Text = AnsiString(MainForm->bbs_startup.default_term_width);
    TermHeightEdit->Text = AnsiString(MainForm->bbs_startup.default_term_height);
    Pet40PortEdit->Text = port_or_disabled(MainForm->bbs_startup.pet40_port);
    Pet80PortEdit->Text = port_or_disabled(MainForm->bbs_startup.pet80_port);
    SshAnyAuthCheckBox->Checked
        = (MainForm->bbs_startup.options & BBS_OPT_SSH_ANYAUTH) != 0;
    SshGroup14CheckBox->Checked = !(MainForm->bbs_startup.options & BBS_OPT_NO_SSH_GROUP14);
    SshPqKexOnlyCheckBox->Checked = (MainForm->bbs_startup.options & BBS_OPT_SSH_PQ_KEX_ONLY) != 0;
    SshLegacySha1CheckBox->Checked = (MainForm->bbs_startup.options & BBS_OPT_SSH_LEGACY_SHA1) != 0;
    SshHmacCheckBox->Checked = !(MainForm->bbs_startup.options & BBS_OPT_NO_SSH_HMAC);
    SshErrorLevelComboBox->ItemIndex = MainForm->bbs_startup.ssh_error_level;

    SessionInactivityEdit->Text = duration_or_disabled(MainForm->bbs_startup.max_session_inactivity);
    LoginInactivityEdit->Text = duration_or_disabled(MainForm->bbs_startup.max_login_inactivity);
    NewUserInactivityEdit->Text = duration_or_disabled(MainForm->bbs_startup.max_newuser_inactivity);
    DumbTermInactivityEdit->Text = duration_or_disabled(MainForm->bbs_startup.max_dumbterm_inactivity);
    if(MainForm->bbs_startup.max_concurrent.filter_threshold == 0)
        MaxConConFilterEdit->Text = "Off";
    else
        MaxConConFilterEdit->Text
            = AnsiString((int)MainForm->bbs_startup.max_concurrent.filter_threshold);
    MaxConConFilterDurationEdit->Text
        = duration_to_str(MainForm->bbs_startup.max_concurrent.filter_duration, str, sizeof str);
    MaxConConFilterSilentCheckBox->Checked = MainForm->bbs_startup.max_concurrent.filter_silent;

    RLoginEnabledCheckBoxClick(Sender);
    SshEnabledCheckBoxClick(Sender);
    MaxConConFilterEditChange(Sender);
    EventsCheckBoxClick(Sender);
    PetsciiStatusUpdate(Sender);
    PageControl->ActivePage=GeneralTabSheet;
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::OKBtnClick(TObject *Sender)
{
    iniFreeStringList(MainForm->bbs_startup.telnet_interfaces);
    MainForm->bbs_startup.telnet_interfaces = strListSplitCopy(NULL, TelnetInterfaceEdit->Text.c_str(), ",");

    iniFreeStringList(MainForm->bbs_startup.rlogin_interfaces);
    MainForm->bbs_startup.rlogin_interfaces = strListSplitCopy(NULL, RLoginInterfaceEdit->Text.c_str(), ",");

    iniFreeStringList(MainForm->bbs_startup.ssh_interfaces);
    MainForm->bbs_startup.ssh_interfaces = strListSplitCopy(NULL, SshInterfaceEdit->Text.c_str(), ",");
    MainForm->bbs_startup.ssh_connect_timeout = parse_duration(SshConnTimeoutEdit->Text.c_str());
    MainForm->bbs_startup.max_sftp_inactivity = parse_duration(SFTPMaxInactivityEdit->Text.c_str());

    MainForm->bbs_startup.telnet_port=TelnetPortEdit->Text.ToIntDef(23);
    MainForm->bbs_startup.rlogin_port=RLoginPortEdit->Text.ToIntDef(513);
    MainForm->bbs_startup.ssh_port=SshPortEdit->Text.ToIntDef(22);

    MainForm->bbs_startup.first_node=FirstNodeEdit->Text.ToIntDef(1);
    MainForm->bbs_startup.last_node=LastNodeEdit->Text.ToIntDef(1);
    MainForm->bbs_startup.max_concurrent_connections=MaxConConEdit->Text.ToIntDef(0);

    MainForm->SysAutoStart=AutoStartCheckBox->Checked;
    MainForm->TelnetLogFile=LogFileCheckBox->Checked;
	if(TelnetGaCheckBox->Checked==false)
    	MainForm->bbs_startup.options|=BBS_OPT_NO_TELNET_GA;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_NO_TELNET_GA;
    if(TelnetUsernameCheckBox->Checked)
        MainForm->bbs_startup.options |= BBS_OPT_TELNET_USERNAME;
    else
        MainForm->bbs_startup.options &= ~BBS_OPT_TELNET_USERNAME;
    if(XtrnMinCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_XTRN_MINIMIZED;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_XTRN_MINIMIZED;
    if(EventsCheckBox->Checked==true)
        MainForm->bbs_startup.options&=~BBS_OPT_NO_EVENTS;
    else
        MainForm->bbs_startup.options|=BBS_OPT_NO_EVENTS;
    if(EventLogLevelComboBox->ItemIndex >= 0)
        MainForm->bbs_startup.event_log_level = EventLogLevelComboBox->ItemIndex;
    if(EventsLogFileCheckBox->Checked)
        MainForm->bbs_startup.options &= ~BBS_OPT_NO_EVENT_LOG_FILE;
    else
        MainForm->bbs_startup.options |= BBS_OPT_NO_EVENT_LOG_FILE;
    if(QWKEventsCheckBox->Checked)
        MainForm->bbs_startup.options &= ~BBS_OPT_NO_QWK_EVENTS;
    else
        MainForm->bbs_startup.options |= BBS_OPT_NO_QWK_EVENTS;
    if(NewDayEventsCheckBox->Checked)
        MainForm->bbs_startup.options &= ~BBS_OPT_NO_NEWDAY_EVENTS;
    else
        MainForm->bbs_startup.options |= BBS_OPT_NO_NEWDAY_EVENTS;
    if(DosSupportCheckBox->Checked==true)
        MainForm->bbs_startup.options&=~BBS_OPT_NO_DOS;
    else
        MainForm->bbs_startup.options|=BBS_OPT_NO_DOS;

    if(AutoLogonCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_AUTO_LOGON;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_AUTO_LOGON;
    if(CmdLogCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_DEBUG_TELNET;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_DEBUG_TELNET;
	if(HostnameCheckBox->Checked==false)
    	MainForm->bbs_startup.options|=BBS_OPT_NO_HOST_LOOKUP;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_NO_HOST_LOOKUP;

	if(RLoginEnabledCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_ALLOW_RLOGIN;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_ALLOW_RLOGIN;

	if(SshEnabledCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_ALLOW_SSH;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_ALLOW_SSH;

	if(SFTPEnabledCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_ALLOW_SFTP;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_ALLOW_SFTP;
	if(SshAnyAuthCheckBox->Checked==true)
    	MainForm->bbs_startup.options|=BBS_OPT_SSH_ANYAUTH;
    else
	    MainForm->bbs_startup.options&=~BBS_OPT_SSH_ANYAUTH;
    if (SshGroup14CheckBox->Checked)
        MainForm->bbs_startup.options &= ~BBS_OPT_NO_SSH_GROUP14;
    else
        MainForm->bbs_startup.options |= BBS_OPT_NO_SSH_GROUP14;
    if (SshPqKexOnlyCheckBox->Checked)
        MainForm->bbs_startup.options |= BBS_OPT_SSH_PQ_KEX_ONLY;
    else
        MainForm->bbs_startup.options &= ~BBS_OPT_SSH_PQ_KEX_ONLY;
    if (SshLegacySha1CheckBox->Checked)
        MainForm->bbs_startup.options |= BBS_OPT_SSH_LEGACY_SHA1;
    else
        MainForm->bbs_startup.options &= ~BBS_OPT_SSH_LEGACY_SHA1;
    if (SshHmacCheckBox->Checked)
        MainForm->bbs_startup.options &= ~BBS_OPT_NO_SSH_HMAC;
    else
        MainForm->bbs_startup.options |= BBS_OPT_NO_SSH_HMAC;
    if(SshErrorLevelComboBox->ItemIndex >= 0)
        MainForm->bbs_startup.ssh_error_level = SshErrorLevelComboBox->ItemIndex;

    MainForm->bbs_startup.max_clients_error = MaxClientsErrorCheckBox->Checked;
    SAFECOPY(MainForm->bbs_startup.login_ars, LoginArsEdit->Text.Trim().c_str());
    int cols = TermWidthEdit->Text.ToIntDef(0);
    if(cols >= TERM_COLS_MIN && cols <= TERM_COLS_MAX)
        MainForm->bbs_startup.default_term_width = cols;
    int rows = TermHeightEdit->Text.ToIntDef(0);
    if(rows >= TERM_ROWS_MIN && rows <= TERM_ROWS_MAX)
        MainForm->bbs_startup.default_term_height = rows;
    MainForm->bbs_startup.pet40_port = Pet40PortEdit->Text.ToIntDef(0);
    MainForm->bbs_startup.pet80_port = Pet80PortEdit->Text.ToIntDef(0);

    MainForm->bbs_startup.max_session_inactivity
        = (uint16_t)parse_duration(SessionInactivityEdit->Text.c_str());
    MainForm->bbs_startup.max_login_inactivity
        = (uint16_t)parse_duration(LoginInactivityEdit->Text.c_str());
    MainForm->bbs_startup.max_newuser_inactivity
        = (uint16_t)parse_duration(NewUserInactivityEdit->Text.c_str());
    MainForm->bbs_startup.max_dumbterm_inactivity
        = (uint16_t)parse_duration(DumbTermInactivityEdit->Text.c_str());
    MainForm->bbs_startup.max_concurrent.filter_threshold
        = MaxConConFilterEdit->Text.ToIntDef(0);
    MainForm->bbs_startup.max_concurrent.filter_duration
        = (uint)parse_duration(MaxConConFilterDurationEdit->Text.c_str());
    MainForm->bbs_startup.max_concurrent.filter_silent
        = MaxConConFilterSilentCheckBox->Checked;

    MainForm->SaveIniSettings(Sender);
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::RLoginEnabledCheckBoxClick(TObject *Sender)
{
    RLoginPortEdit->Enabled = RLoginEnabledCheckBox->Checked;
    RLoginInterfaceEdit->Enabled = RLoginEnabledCheckBox->Checked;
    PetsciiStatusUpdate(Sender);
    RLoginIPallowButton->Enabled = RLoginEnabledCheckBox->Checked;
    RLoginPortLabel->Enabled = RLoginEnabledCheckBox->Checked;
    RLoginInterfaceLabel->Enabled = RLoginEnabledCheckBox->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::RLoginIPallowButtonClick(TObject *Sender)
{
	char filename[MAX_PATH+1];

    sprintf(filename,"%srlogin.cfg"
    	,MainForm->cfg.ctrl_dir);
	Application->CreateForm(__classid(TTextFileEditForm), &TextFileEditForm);
	TextFileEditForm->Filename=AnsiString(filename);
    TextFileEditForm->Caption="Allowed IP addresses for RLogin";
	TextFileEditForm->ShowModal();
    delete TextFileEditForm;
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::SshEnabledCheckBoxClick(TObject *Sender)
{
    SshPortEdit->Enabled = SshEnabledCheckBox->Checked;
    SshInterfaceEdit->Enabled = SshEnabledCheckBox->Checked;
    PetsciiStatusUpdate(Sender);
    SshPortLabel->Enabled = SshEnabledCheckBox->Checked;
    SshInterfaceLabel->Enabled = SshEnabledCheckBox->Checked;
	SshConnectTimeoutLabel->Enabled = SshEnabledCheckBox->Checked;
	SshConnTimeoutEdit->Enabled = SshEnabledCheckBox->Checked;
	SFTPEnabledCheckBox->Enabled = SshEnabledCheckBox->Checked;
	SFTPEnabledCheckBoxClick(Sender);
	SshAnyAuthCheckBox->Enabled = SshEnabledCheckBox->Checked;
	SshPqKexOnlyCheckBox->Enabled = SshEnabledCheckBox->Checked;
	SshLegacySha1CheckBox->Enabled = SshEnabledCheckBox->Checked;
	SshHmacCheckBox->Enabled = SshEnabledCheckBox->Checked;
	SshGroup14CheckBox->Enabled = SshEnabledCheckBox->Checked && !SshPqKexOnlyCheckBox->Checked;
	SshErrorLevelLabel->Enabled = SshEnabledCheckBox->Checked;
	SshErrorLevelComboBox->Enabled = SshEnabledCheckBox->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::ConfigureSoundButtonClick(TObject *Sender)
{
    SoundCfgDlg->sound = &MainForm->bbs_startup.sound;
    SoundCfgDlg->Caption = "Terminal Server Sound Configuration";
    SoundCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::ProxyButtonClick(TObject *Sender)
{
    ProxyCfgDlg->options = &MainForm->bbs_startup.options;
    ProxyCfgDlg->ip_header = NULL;
    ProxyCfgDlg->trust = MainForm->bbs_startup.proxy_trust;
    ProxyCfgDlg->trust_size = sizeof MainForm->bbs_startup.proxy_trust;
    ProxyCfgDlg->Caption = "Terminal Server Reverse Proxy";
    ProxyCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TTelnetCfgDlg::MaxConConFilterEditChange(TObject *Sender)
{
    bool enabled = MaxConConFilterEdit->Text.ToIntDef(0) > 0;

    MaxConConFilterDurationLabel->Enabled = enabled;
    MaxConConFilterDurationEdit->Enabled = enabled;
    MaxConConFilterSilentCheckBox->Enabled = enabled;
}
//---------------------------------------------------------------------------
void __fastcall TTelnetCfgDlg::SFTPEnabledCheckBoxClick(TObject *Sender)
{
    bool enabled = SshEnabledCheckBox->Checked && SFTPEnabledCheckBox->Checked;

    SFTPMaxInactivityLabel->Enabled = enabled;
    SFTPMaxInactivityEdit->Enabled = enabled;
}
//---------------------------------------------------------------------------
void __fastcall TTelnetCfgDlg::EventsCheckBoxClick(TObject *Sender)
{
    bool enabled = EventsCheckBox->Checked;

    EventLogLevelLabel->Enabled = enabled;
    EventLogLevelComboBox->Enabled = enabled;
    EventsLogFileCheckBox->Enabled = enabled;
    QWKEventsCheckBox->Enabled = enabled;
    NewDayEventsCheckBox->Enabled = enabled;
}
//---------------------------------------------------------------------------
void __fastcall TTelnetCfgDlg::PetsciiStatusUpdate(TObject *Sender)
{
    int port[2] = { Pet40PortEdit->Text.ToIntDef(0), Pet80PortEdit->Text.ToIntDef(0) };
    AnsiString missing;
    int count = 0;

    for(int i = 0; i < 2; i++) {
        if(port[i] < 1)
            continue;
        if(interfaces_have_port(TelnetInterfaceEdit->Text, port[i])
            || (RLoginEnabledCheckBox->Checked && interfaces_have_port(RLoginInterfaceEdit->Text, port[i]))
            || (SshEnabledCheckBox->Checked && interfaces_have_port(SshInterfaceEdit->Text, port[i])))
            continue;
        if(count++)
            missing += " and ";
        missing += AnsiString(port[i]);
    }
    if(count == 0)
        PetsciiStatusLabel->Caption = "";
    else
        PetsciiStatusLabel->Caption = AnsiString(count > 1 ? "Add ports " : "Add port ")
            + missing + " to Interfaces (IPs) above";
    PetsciiStatusLabel->Font->Color = clMaroon;
}
//---------------------------------------------------------------------
