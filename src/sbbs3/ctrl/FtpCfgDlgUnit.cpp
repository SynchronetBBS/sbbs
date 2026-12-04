/* Synchronet Control Panel (GUI Borland C++ Builder Project for Win32) */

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

//---------------------------------------------------------------------
#include <vcl.h>
#include "netwrap.h"
#pragma hdrstop

#include "MainFormUnit.h"
#include "FtpCfgDlgUnit.h"
#include "TextFileEditUnit.h"
#include "SoundCfgDlgUnit.h"
#include "RateLimitCfgDlgUnit.h"
#include <stdio.h>			// sprintf()
//---------------------------------------------------------------------
#pragma resource "*.dfm"
TFtpCfgDlg *FtpCfgDlg;
//---------------------------------------------------------------------
__fastcall TFtpCfgDlg::TFtpCfgDlg(TComponent* AOwner)
	: TForm(AOwner)
{
}
//---------------------------------------------------------------------
void __fastcall TFtpCfgDlg::FormShow(TObject *Sender)
{
    char str[256];

    if(MainForm->ftp_startup.interfaces==NULL)
        NetworkInterfaceEdit->Text="<ANY>";
    else {
        strListCombine(MainForm->ftp_startup.interfaces, str, sizeof(str)-1, ",");
        NetworkInterfaceEdit->Text=AnsiString(str);
    }
    if(MainForm->ftp_startup.pasv_ip_addr.s_addr==0)
        PasvIPv4AddrEdit->Text="<unspecified>";
    else {
		IPv4AddressToStr(MainForm->ftp_startup.pasv_ip_addr.s_addr, str, sizeof str);
        PasvIPv4AddrEdit->Text=AnsiString(str);
    }
    struct in6_addr unspecified6;
    memset(&unspecified6, 0, sizeof unspecified6);
    if(memcmp(&MainForm->ftp_startup.pasv_ip6_addr, &unspecified6, sizeof unspecified6) == 0)
        PasvIPv6AddrEdit->Text="<unspecified>";
    else {
        union xp_sockaddr addr;
        memset(&addr, 0, sizeof addr);
        addr.in6.sin6_family = AF_INET6;
        addr.in6.sin6_addr = MainForm->ftp_startup.pasv_ip6_addr;
        PasvIPv6AddrEdit->Text = AnsiString(inet_addrtop(&addr, str, sizeof str));
    }

    MinFileSizeEdit->Text = byte_count_to_str(MainForm->ftp_startup.min_fsize, str, sizeof str);
    MaxFileSizeEdit->Text = byte_count_to_str(MainForm->ftp_startup.max_fsize, str, sizeof str);
    FtpsCheckBox->Checked = !(MainForm->ftp_startup.options & FTP_OPT_NO_FTPS);
    MaxClientsErrorCheckBox->Checked = MainForm->ftp_startup.max_clients_error;

    MaxClientsEdit->Text=AnsiString((int)MainForm->ftp_startup.max_clients);
    MaxInactivityEdit->Text = duration_to_str(MainForm->ftp_startup.max_inactivity, str, sizeof str);
    QwkTimeoutEdit->Text = duration_to_str(MainForm->ftp_startup.qwk_timeout, str, sizeof str);
	PortEdit->Text=AnsiString((int)MainForm->ftp_startup.port);
    AutoStartCheckBox->Checked=MainForm->FtpAutoStart;
    LogFileCheckBox->Checked=MainForm->FtpLogFile;

    PasvIpLookupCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_LOOKUP_PASV_IP;
	PasvPortLowEdit->Text=AnsiString((int)MainForm->ftp_startup.pasv_port_low);
  	PasvPortHighEdit->Text=AnsiString((int)MainForm->ftp_startup.pasv_port_high);
    MaxConConEdit->Text = AnsiString((int)MainForm->ftp_startup.max_concurrent_connections);

    IndexFileNameEdit->Text=AnsiString(MainForm->ftp_startup.index_file_name);
    CmdLogCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_DEBUG_RX;
	DebugTxCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_DEBUG_TX;
	DebugDataCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_DEBUG_DATA;
    AllowBounceCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_ALLOW_BOUNCE;
    AllowQWKCheckBox->Checked
        =MainForm->ftp_startup.options&FTP_OPT_ALLOW_QWK;
    LocalFileSysCheckBox->Checked
        =!(MainForm->ftp_startup.options&FTP_OPT_NO_LOCAL_FSYS);
    HostnameCheckBox->Checked
        =!(MainForm->ftp_startup.options&FTP_OPT_NO_HOST_LOOKUP);
	AutoIndexCheckBox->Checked=MainForm->ftp_startup.options&FTP_OPT_INDEX_FILE;
	AutoIndexCheckBoxClick(Sender);
    PasvIpLookupCheckBoxClick(Sender);
    QwkTimeoutEdit->Enabled = AllowQWKCheckBox->Checked;
    QwkTimeoutLabel->Enabled = AllowQWKCheckBox->Checked;

    PageControl->ActivePage=GeneralTabSheet;
}
//---------------------------------------------------------------------------

void __fastcall TFtpCfgDlg::OKBtnClick(TObject *Sender)
{
    iniFreeStringList(MainForm->ftp_startup.interfaces);
    MainForm->ftp_startup.interfaces = strListSplitCopy(NULL, NetworkInterfaceEdit->Text.c_str(), ",");
    MainForm->ftp_startup.pasv_ip_addr.s_addr=parseIPv4Address(PasvIPv4AddrEdit->Text.c_str());
    MainForm->ftp_startup.pasv_ip6_addr = parseIPv6Address(PasvIPv6AddrEdit->Text.c_str());
    MainForm->ftp_startup.min_fsize = parse_byte_count(MinFileSizeEdit->Text.c_str(), 1);
    MainForm->ftp_startup.max_fsize = parse_byte_count(MaxFileSizeEdit->Text.c_str(), 1);
    if(FtpsCheckBox->Checked)
        MainForm->ftp_startup.options &= ~FTP_OPT_NO_FTPS;
    else
        MainForm->ftp_startup.options |= FTP_OPT_NO_FTPS;
    MainForm->ftp_startup.max_clients_error = MaxClientsErrorCheckBox->Checked;

    MainForm->ftp_startup.max_clients=MaxClientsEdit->Text.ToIntDef(FTP_DEFAULT_MAX_CLIENTS);
    MainForm->ftp_startup.max_inactivity = parse_duration(MaxInactivityEdit->Text.c_str());
    MainForm->ftp_startup.qwk_timeout = parse_duration(QwkTimeoutEdit->Text.c_str());
    MainForm->ftp_startup.port=PortEdit->Text.ToIntDef(IPPORT_FTP);
    MainForm->ftp_startup.max_concurrent_connections = MaxConConEdit->Text.ToIntDef(0);
    MainForm->FtpAutoStart=AutoStartCheckBox->Checked;
    MainForm->FtpLogFile=LogFileCheckBox->Checked;

    MainForm->ftp_startup.pasv_port_low=PasvPortLowEdit->Text.ToIntDef(IPPORT_RESERVED);
    MainForm->ftp_startup.pasv_port_high=PasvPortHighEdit->Text.ToIntDef(0xffff);

    SAFECOPY(MainForm->ftp_startup.index_file_name
        ,IndexFileNameEdit->Text.c_str());

	if(DebugTxCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_DEBUG_TX;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_DEBUG_TX;
	if(CmdLogCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_DEBUG_RX;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_DEBUG_RX;
	if(DebugDataCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_DEBUG_DATA;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_DEBUG_DATA;
	if(HostnameCheckBox->Checked==false)
    	MainForm->ftp_startup.options|=FTP_OPT_NO_HOST_LOOKUP;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_NO_HOST_LOOKUP;
	if(AllowQWKCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_ALLOW_QWK;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_ALLOW_QWK;
	if(AllowBounceCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_ALLOW_BOUNCE;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_ALLOW_BOUNCE;
	if(LocalFileSysCheckBox->Checked==false)
    	MainForm->ftp_startup.options|=FTP_OPT_NO_LOCAL_FSYS;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_NO_LOCAL_FSYS;
	if(AutoIndexCheckBox->Checked==true)
    	MainForm->ftp_startup.options|=FTP_OPT_INDEX_FILE;
    else
	    MainForm->ftp_startup.options&=~FTP_OPT_INDEX_FILE;
    if(PasvIpLookupCheckBox->Checked==true)
        MainForm->ftp_startup.options|=FTP_OPT_LOOKUP_PASV_IP;
    else
        MainForm->ftp_startup.options&=~FTP_OPT_LOOKUP_PASV_IP;

    MainForm->SaveIniSettings(Sender);
}
//---------------------------------------------------------------------------

void __fastcall TFtpCfgDlg::AutoIndexCheckBoxClick(TObject *Sender)
{
    IndexFileNameEdit->Enabled=AutoIndexCheckBox->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TFtpCfgDlg::PasvIpLookupCheckBoxClick(TObject *Sender)
{
    PasvIPv4AddrEdit->Enabled = !PasvIpLookupCheckBox->Checked;
}
//---------------------------------------------------------------------------


void __fastcall TFtpCfgDlg::AllowQWKCheckBoxClick(TObject *Sender)
{
    QwkTimeoutEdit->Enabled = AllowQWKCheckBox->Checked;
    QwkTimeoutLabel->Enabled = AllowQWKCheckBox->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TFtpCfgDlg::ConfigureSoundButtonClick(TObject *Sender)
{
    SoundCfgDlg->sound = &MainForm->ftp_startup.sound;
    SoundCfgDlg->Caption = "FTP Server Sound Configuration";
    SoundCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------

void __fastcall TFtpCfgDlg::RateLimitButtonClick(TObject *Sender)
{
    RateLimitCfgDlg->max_connects = NULL;
    RateLimitCfgDlg->connect_period = NULL;
    RateLimitCfgDlg->max_requests = &MainForm->ftp_startup.max_requests_per_period;
    RateLimitCfgDlg->request_period = &MainForm->ftp_startup.request_rate_limit_period;
    RateLimitCfgDlg->rate_limit = &MainForm->ftp_startup.rate_limit;
    RateLimitCfgDlg->Caption = "FTP Server Rate Limiting";
    RateLimitCfgDlg->ShowModal();
}
//---------------------------------------------------------------------------
