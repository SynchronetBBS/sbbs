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

//---------------------------------------------------------------------------

#include <vcl.h>
#pragma hdrstop

#include "MainFormUnit.h"
#include "WebCfgDlgUnit.h"
#include "TextFileEditUnit.h"
#include "SoundCfgDlgUnit.h"
#include "RateLimitCfgDlgUnit.h"
#include "ProxyCfgDlgUnit.h"
#include "KeepAliveCfgDlgUnit.h"
#include <stdio.h>			// sprintf()
//---------------------------------------------------------------------------
#pragma package(smart_init)
#pragma resource "*.dfm"
TWebCfgDlg *WebCfgDlg;
//---------------------------------------------------------------------------
__fastcall TWebCfgDlg::TWebCfgDlg(TComponent* Owner)
    : TForm(Owner)
{
}
//---------------------------------------------------------------------------
void __fastcall TWebCfgDlg::FormShow(TObject *Sender)
{
    char str[256];

    if(MainForm->web_startup.interfaces==NULL)
        NetworkInterfaceEdit->Text="<ANY>";
    else {
        strListCombine(MainForm->web_startup.interfaces, str, sizeof(str)-1, ",");
        NetworkInterfaceEdit->Text=AnsiString(str);
    }
    if(MainForm->web_startup.tls_interfaces==NULL)
        TlsInterfaceEdit->Text=NetworkInterfaceEdit->Text;
    else {
        strListCombine(MainForm->web_startup.tls_interfaces, str, sizeof(str)-1, ",");
        TlsInterfaceEdit->Text=AnsiString(str);
    }

    if(MainForm->web_startup.max_clients==0)
        MaxClientsEdit->Text="infinite";
    else
        MaxClientsEdit->Text=AnsiString((int)MainForm->web_startup.max_clients);
    MaxInactivityEdit->Text = duration_to_str(MainForm->web_startup.max_inactivity, str, sizeof str);
    MaxConConEdit->Text = AnsiString((int)MainForm->web_startup.max_concurrent_connections);
	PortEdit->Text=AnsiString((int)MainForm->web_startup.port);
    TlsPortEdit->Text=AnsiString((int)MainForm->web_startup.tls_port);
    AutoStartCheckBox->Checked=MainForm->WebAutoStart;
    if(MainForm->web_startup.options&WEB_OPT_ALLOW_TLS)
        TlsEnableCheckBox->Checked = true;
    else
        TlsEnableCheckBox->Checked = false;
    if(MainForm->web_startup.options&WEB_OPT_HSTS_SAFE)
        HSTSEnableCheckBox->Checked = true;
    else
        HSTSEnableCheckBox->Checked = false;
    NoHttpCheckBox->Checked = (MainForm->web_startup.options & WEB_OPT_NO_HTTP) != 0;
    MaxClientsErrorCheckBox->Checked = MainForm->web_startup.max_clients_error;
    LoginArsEdit->Text = AnsiString(MainForm->web_startup.login_ars);

    AuthTypesEdit->Text = AnsiString(MainForm->web_startup.default_auth_list);
    HtmlRootEdit->Text=AnsiString(MainForm->web_startup.root_dir);
    ErrorSubDirEdit->Text=AnsiString(MainForm->web_startup.error_dir);
    CGIDirEdit->Text=AnsiString(MainForm->web_startup.cgi_dir);
    ServerSideJsExtEdit->Text=AnsiString(MainForm->web_startup.ssjs_ext);

    CGIContentEdit->Text=AnsiString(MainForm->web_startup.default_cgi_content);
    CGIMaxInactivityEdit->Text = duration_to_str(MainForm->web_startup.max_cgi_inactivity, str, sizeof str);

    strListCombine(MainForm->web_startup.index_file_name, str, sizeof(str)-1, ",");
    IndexFileEdit->Text=AnsiString(str);

    strListCombine(MainForm->web_startup.cgi_ext, str, sizeof(str)-1, ",");
    CGIExtEdit->Text=AnsiString(str);

    CGICheckBox->Checked=!(MainForm->web_startup.options&WEB_OPT_NO_CGI);

	DebugTxCheckBox->Checked=MainForm->web_startup.options&WEB_OPT_DEBUG_TX;
	DebugRxCheckBox->Checked=MainForm->web_startup.options&WEB_OPT_DEBUG_RX;
    AccessLogCheckBox->Checked=MainForm->web_startup.options&WEB_OPT_HTTP_LOGGING;
    OneHttpLogCheckBox->Checked=MainForm->web_startup.options&WEB_OPT_ONE_HTTP_LOG;
    LogFileCheckBox->Checked=MainForm->WebLogFile;
	LogBaseNameEdit->Text = AnsiString(MainForm->web_startup.logfile_base);
    CustomLogFmtEdit->Text = AnsiString(MainForm->web_startup.custom_log_fmt);

    FileBaseCheckBox->Checked = !(MainForm->web_startup.options & WEB_OPT_NO_FILEBASE);
    FileVPathEdit->Text = AnsiString(MainForm->web_startup.file_vpath_prefix);
    FileIndexScriptEdit->Text = AnsiString(MainForm->web_startup.file_index_script);
    FileVPathVhostsCheckBox->Checked = MainForm->web_startup.file_vpath_for_vhosts;

    VirtualHostsCheckBox->Checked=MainForm->web_startup.options&WEB_OPT_VIRTUAL_HOSTS;
    AccessLogCheckBoxClick(Sender);

    HostnameCheckBox->Checked
        =!(MainForm->web_startup.options&BBS_OPT_NO_HOST_LOOKUP);

    PageControl->ActivePage=GeneralTabSheet;

    CGICheckBoxClick(Sender);
    TlsEnableCheckBoxClick(Sender);
    FileBaseCheckBoxClick(Sender);
}
//---------------------------------------------------------------------------
void __fastcall TWebCfgDlg::OKBtnClick(TObject *Sender)
{
    iniFreeStringList(MainForm->web_startup.interfaces);
    MainForm->web_startup.interfaces = strListSplitCopy(NULL, NetworkInterfaceEdit->Text.c_str(), ",");
    iniFreeStringList(MainForm->web_startup.tls_interfaces);
    MainForm->web_startup.tls_interfaces = strListSplitCopy(NULL, TlsInterfaceEdit->Text.c_str(), ",");
    MainForm->web_startup.max_clients=MaxClientsEdit->Text.ToIntDef(10);
    MainForm->web_startup.max_inactivity = parse_duration(MaxInactivityEdit->Text.c_str());
    MainForm->web_startup.max_concurrent_connections = MaxConConEdit->Text.ToIntDef(0);
    MainForm->web_startup.port=PortEdit->Text.ToIntDef(IPPORT_HTTP);
    MainForm->web_startup.tls_port=TlsPortEdit->Text.ToIntDef(IPPORT_HTTPS);
    MainForm->WebAutoStart=AutoStartCheckBox->Checked;
    if(TlsEnableCheckBox->Checked)
        MainForm->web_startup.options |= WEB_OPT_ALLOW_TLS;
    else
        MainForm->web_startup.options &= ~WEB_OPT_ALLOW_TLS;
    if(HSTSEnableCheckBox->Checked)
        MainForm->web_startup.options |= WEB_OPT_HSTS_SAFE;
    else
        MainForm->web_startup.options &= ~WEB_OPT_HSTS_SAFE;
    if(NoHttpCheckBox->Checked)
        MainForm->web_startup.options |= WEB_OPT_NO_HTTP;
    else
        MainForm->web_startup.options &= ~WEB_OPT_NO_HTTP;
    MainForm->web_startup.max_clients_error = MaxClientsErrorCheckBox->Checked;
    SAFECOPY(MainForm->web_startup.login_ars, LoginArsEdit->Text.Trim().c_str());

    SAFECOPY(MainForm->web_startup.default_auth_list
        ,AuthTypesEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.root_dir
        ,HtmlRootEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.error_dir
        ,ErrorSubDirEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.cgi_dir
        ,CGIDirEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.ssjs_ext
        ,ServerSideJsExtEdit->Text.c_str());
	SAFECOPY(MainForm->web_startup.logfile_base
		,LogBaseNameEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.custom_log_fmt
        ,CustomLogFmtEdit->Text.c_str());

    if(FileBaseCheckBox->Checked)
        MainForm->web_startup.options &= ~WEB_OPT_NO_FILEBASE;
    else
        MainForm->web_startup.options |= WEB_OPT_NO_FILEBASE;
    SAFECOPY(MainForm->web_startup.file_vpath_prefix
        ,FileVPathEdit->Text.c_str());
    SAFECOPY(MainForm->web_startup.file_index_script
        ,FileIndexScriptEdit->Text.c_str());
    MainForm->web_startup.file_vpath_for_vhosts = FileVPathVhostsCheckBox->Checked;

    SAFECOPY(MainForm->web_startup.default_cgi_content
        ,CGIContentEdit->Text.c_str());
    MainForm->web_startup.max_cgi_inactivity
        = parse_duration(CGIMaxInactivityEdit->Text.c_str());

    strListFree(&MainForm->web_startup.index_file_name);
    strListSplitCopy(&MainForm->web_startup.index_file_name,
        IndexFileEdit->Text.c_str(),",");

    strListFree(&MainForm->web_startup.cgi_ext);
    strListSplitCopy(&MainForm->web_startup.cgi_ext,
        CGIExtEdit->Text.c_str(),",");

	if(CGICheckBox->Checked==false)
    	MainForm->web_startup.options|=WEB_OPT_NO_CGI;
    else
	    MainForm->web_startup.options&=~WEB_OPT_NO_CGI;

	if(DebugTxCheckBox->Checked==true)
    	MainForm->web_startup.options|=WEB_OPT_DEBUG_TX;
    else
	    MainForm->web_startup.options&=~WEB_OPT_DEBUG_TX;
	if(DebugRxCheckBox->Checked==true)
    	MainForm->web_startup.options|=WEB_OPT_DEBUG_RX;
    else
	    MainForm->web_startup.options&=~WEB_OPT_DEBUG_RX;
	if(AccessLogCheckBox->Checked==true)
    	MainForm->web_startup.options|=WEB_OPT_HTTP_LOGGING;
    else
	    MainForm->web_startup.options&=~WEB_OPT_HTTP_LOGGING;
	if(OneHttpLogCheckBox->Checked==true)
    	MainForm->web_startup.options|=WEB_OPT_ONE_HTTP_LOG;
    else
	    MainForm->web_startup.options&=~WEB_OPT_ONE_HTTP_LOG;
    MainForm->WebLogFile=LogFileCheckBox->Checked;
	if(HostnameCheckBox->Checked==false)
    	MainForm->web_startup.options|=BBS_OPT_NO_HOST_LOOKUP;
    else
	    MainForm->web_startup.options&=~BBS_OPT_NO_HOST_LOOKUP;
	if(VirtualHostsCheckBox->Checked==true)
    	MainForm->web_startup.options|=WEB_OPT_VIRTUAL_HOSTS;
    else
	    MainForm->web_startup.options&=~WEB_OPT_VIRTUAL_HOSTS;

    MainForm->SaveIniSettings(Sender);
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::AccessLogCheckBoxClick(TObject *Sender)
{
    LogBaseLabel->Enabled=AccessLogCheckBox->Checked;
    LogBaseNameEdit->Enabled=AccessLogCheckBox->Checked;
    CustomLogFmtLabel->Enabled=AccessLogCheckBox->Checked;
    CustomLogFmtEdit->Enabled=AccessLogCheckBox->Checked;
    OneHttpLogCheckBox->Enabled=AccessLogCheckBox->Checked && VirtualHostsCheckBox->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::VirtualHostsCheckBoxClick(TObject *Sender)
{
    AccessLogCheckBoxClick(Sender);
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::CGIEnvButtonClick(TObject *Sender)
{
	char path[MAX_PATH+1];

    iniFileName(path,sizeof(path),MainForm->cfg.ctrl_dir,"cgi_env.ini");
	Application->CreateForm(__classid(TTextFileEditForm), &TextFileEditForm);
	TextFileEditForm->Filename=AnsiString(path);
    TextFileEditForm->Caption="CGI Environment Variables";
	TextFileEditForm->ShowModal();
    delete TextFileEditForm;
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::WebHandlersButtonClick(TObject *Sender)
{
	char path[MAX_PATH+1];

    iniFileName(path,sizeof(path),MainForm->cfg.ctrl_dir,"web_handler.ini");
	Application->CreateForm(__classid(TTextFileEditForm), &TextFileEditForm);
	TextFileEditForm->Filename=AnsiString(path);
    TextFileEditForm->Caption="Web Content Handlers";
	TextFileEditForm->ShowModal();
    delete TextFileEditForm;
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::CGICheckBoxClick(TObject *Sender)
{
    bool enabled=CGICheckBox->Checked;

    CGIDirLabel->Enabled=enabled;
    CGIDirEdit->Enabled=enabled;
    CGIExtLabel->Enabled=enabled;
    CGIExtEdit->Enabled=enabled;
    CGIContentLabel->Enabled=enabled;
    CGIContentEdit->Enabled=enabled;
    CGIMaxInactivityLabel->Enabled=enabled;
    CGIMaxInactivityEdit->Enabled=enabled;
    CGIEnvButton->Enabled=enabled;
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::TlsEnableCheckBoxClick(TObject *Sender)
{
    bool enabled = TlsEnableCheckBox->Checked;

    TlsInterfaceEdit->Enabled = enabled;
    TlsInterfaceLabel->Enabled = enabled;
    TlsPortEdit->Enabled = enabled;
    TlsPortLabel->Enabled = enabled;
    HSTSEnableCheckBox->Enabled = enabled;
    NoHttpCheckBox->Enabled = enabled;
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::ConfigureSoundButtonClick(TObject *Sender)
{
    SoundCfgDlg->sound = &MainForm->web_startup.sound;
    SoundCfgDlg->Caption = "Web Server Sound Configuration";
    SoundCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::RateLimitButtonClick(TObject *Sender)
{
    RateLimitCfgDlg->max_connects = &MainForm->web_startup.max_connects_per_period;
    RateLimitCfgDlg->connect_period = &MainForm->web_startup.connect_rate_limit_period;
    RateLimitCfgDlg->max_requests = &MainForm->web_startup.max_requests_per_period;
    RateLimitCfgDlg->request_period = &MainForm->web_startup.request_rate_limit_period;
    RateLimitCfgDlg->rate_limit = &MainForm->web_startup.rate_limit;
    RateLimitCfgDlg->Caption = "Web Server Rate Limiting";
    RateLimitCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::ProxyButtonClick(TObject *Sender)
{
    ProxyCfgDlg->options = &MainForm->web_startup.options;
    ProxyCfgDlg->ip_header = MainForm->web_startup.proxy_ip_header;
    ProxyCfgDlg->ip_header_size = sizeof MainForm->web_startup.proxy_ip_header;
    ProxyCfgDlg->trust = MainForm->web_startup.proxy_ip_trust;
    ProxyCfgDlg->trust_size = sizeof MainForm->web_startup.proxy_ip_trust;
    ProxyCfgDlg->Caption = "Web Server Reverse Proxy";
    ProxyCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::KeepAliveButtonClick(TObject *Sender)
{
    KeepAliveCfgDlg->idle_timeout = &MainForm->web_startup.keepalive_timeout;
    KeepAliveCfgDlg->max_requests = &MainForm->web_startup.max_keepalive_requests;
    KeepAliveCfgDlg->max_duration = &MainForm->web_startup.max_connection_duration;
    KeepAliveCfgDlg->Caption = "Web Server Keep-Alive Connections";
    KeepAliveCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TWebCfgDlg::FileBaseCheckBoxClick(TObject *Sender)
{
    bool enabled = FileBaseCheckBox->Checked;

    FileVPathLabel->Enabled = enabled;
    FileVPathEdit->Enabled = enabled;
    FileIndexScriptLabel->Enabled = enabled;
    FileIndexScriptEdit->Enabled = enabled;
    FileVPathVhostsCheckBox->Enabled = enabled;
}
//---------------------------------------------------------------------------
