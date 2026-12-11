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

#include "ProxyCfgDlgUnit.h"
#include "genwrap.h"	// strlcpy()
//---------------------------------------------------------------------
#pragma resource "*.dfm"
TProxyCfgDlg *ProxyCfgDlg;
//---------------------------------------------------------------------
__fastcall TProxyCfgDlg::TProxyCfgDlg(TComponent* AOwner)
	: TForm(AOwner)
{
	options = NULL;
	ip_header = NULL;
	ip_header_size = 0;
	trust = NULL;
	trust_size = 0;
}
//---------------------------------------------------------------------
void __fastcall TProxyCfgDlg::FormShow(TObject *Sender)
{
	HaproxyCheckBox->Checked = (*options & BBS_OPT_HAPROXY_PROTO) != 0;
	IpHeaderLabel->Enabled = (ip_header != NULL);
	IpHeaderEdit->Enabled = (ip_header != NULL);
	IpHeaderEdit->Text = (ip_header != NULL) ? AnsiString(ip_header) : AnsiString("N/A");
	TrustEdit->Text = AnsiString(trust);
	ProxyChange(Sender);
}
//---------------------------------------------------------------------
void __fastcall TProxyCfgDlg::OKBtnClick(TObject *Sender)
{
	if(HaproxyCheckBox->Checked)
		*options |= BBS_OPT_HAPROXY_PROTO;
	else
		*options &= ~BBS_OPT_HAPROXY_PROTO;
	if(ip_header != NULL)
		strlcpy(ip_header, IpHeaderEdit->Text.Trim().c_str(), ip_header_size);
	strlcpy(trust, TrustEdit->Text.Trim().c_str(), trust_size);
}
//---------------------------------------------------------------------
void __fastcall TProxyCfgDlg::ProxyChange(TObject *Sender)
{
	bool enabled = HaproxyCheckBox->Checked
		|| (ip_header != NULL && IpHeaderEdit->Text.Trim() != "");

	TrustLabel->Enabled = enabled;
	TrustEdit->Enabled = enabled;
}
//---------------------------------------------------------------------
