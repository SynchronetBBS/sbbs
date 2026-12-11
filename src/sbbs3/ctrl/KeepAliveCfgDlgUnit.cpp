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

#include "KeepAliveCfgDlgUnit.h"
#include "genwrap.h"	// duration_to_str(), parse_duration()
//---------------------------------------------------------------------
#pragma resource "*.dfm"
TKeepAliveCfgDlg *KeepAliveCfgDlg;
//---------------------------------------------------------------------
__fastcall TKeepAliveCfgDlg::TKeepAliveCfgDlg(TComponent* AOwner)
	: TForm(AOwner)
{
	idle_timeout = NULL;
	max_requests = NULL;
	max_duration = NULL;
}
//---------------------------------------------------------------------
void __fastcall TKeepAliveCfgDlg::FormShow(TObject *Sender)
{
	char str[128];

	IdleTimeoutEdit->Text = duration_to_str(*idle_timeout, str, sizeof str);
	MaxRequestsEdit->Text = AnsiString(*max_requests);
	MaxDurationEdit->Text = duration_to_str(*max_duration, str, sizeof str);
}
//---------------------------------------------------------------------
void __fastcall TKeepAliveCfgDlg::OKBtnClick(TObject *Sender)
{
	*idle_timeout = (uint)parse_duration(IdleTimeoutEdit->Text.c_str());
	*max_requests = MaxRequestsEdit->Text.ToIntDef(0);
	*max_duration = (uint)parse_duration(MaxDurationEdit->Text.c_str());
}
//---------------------------------------------------------------------
