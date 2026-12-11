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

#include "RateLimitCfgDlgUnit.h"
#include "genwrap.h"	// duration_to_str(), parse_duration()
//---------------------------------------------------------------------
#pragma resource "*.dfm"
TRateLimitCfgDlg *RateLimitCfgDlg;
//---------------------------------------------------------------------
__fastcall TRateLimitCfgDlg::TRateLimitCfgDlg(TComponent* AOwner)
	: TForm(AOwner)
{
	max_connects = NULL;
	connect_period = NULL;
	max_requests = NULL;
	request_period = NULL;
	rate_limit = NULL;
}
//---------------------------------------------------------------------
void __fastcall TRateLimitCfgDlg::FormShow(TObject *Sender)
{
	char str[128];
	bool connects = (max_connects != NULL && connect_period != NULL);
	bool requests = (max_requests != NULL && request_period != NULL);

	ConnectsLabel->Enabled = connects;
	ConnectsEdit->Enabled = connects;
	ConnectPeriodLabel->Enabled = connects;
	ConnectPeriodEdit->Enabled = connects;
	if(connects) {
		ConnectsEdit->Text = AnsiString((int)*max_connects);
		ConnectPeriodEdit->Text = duration_to_str(*connect_period, str, sizeof str);
	} else {
		ConnectsEdit->Text = "N/A";
		ConnectPeriodEdit->Text = "";
	}

	RequestsLabel->Enabled = requests;
	RequestsEdit->Enabled = requests;
	RequestPeriodLabel->Enabled = requests;
	RequestPeriodEdit->Enabled = requests;
	if(requests) {
		RequestsEdit->Text = AnsiString((int)*max_requests);
		RequestPeriodEdit->Text = duration_to_str(*request_period, str, sizeof str);
	} else {
		RequestsEdit->Text = "N/A";
		RequestPeriodEdit->Text = "";
	}

	Prefix4Edit->Text = AnsiString((int)rate_limit->prefix4);
	Prefix6Edit->Text = AnsiString((int)rate_limit->prefix6);
	if(rate_limit->filter == 0)
		FilterEdit->Text = "Off";
	else
		FilterEdit->Text = AnsiString((int)rate_limit->filter);
	FilterDurationEdit->Text = duration_to_str(rate_limit->filter_duration, str, sizeof str);
	SubnetThresholdEdit->Text = AnsiString((int)rate_limit->filter_subnet_threshold);
	FilterSilentCheckBox->Checked = rate_limit->filter_silent;
	FilterEditChange(Sender);
}
//---------------------------------------------------------------------
void __fastcall TRateLimitCfgDlg::OKBtnClick(TObject *Sender)
{
	if(max_connects != NULL && connect_period != NULL) {
		*max_connects = ConnectsEdit->Text.ToIntDef(0);
		*connect_period = parse_duration(ConnectPeriodEdit->Text.c_str());
	}
	if(max_requests != NULL && request_period != NULL) {
		*max_requests = RequestsEdit->Text.ToIntDef(0);
		*request_period = parse_duration(RequestPeriodEdit->Text.c_str());
	}
	rate_limit->prefix4 = Prefix4Edit->Text.ToIntDef(0);
	if(rate_limit->prefix4 > 32)
		rate_limit->prefix4 = 32;
	rate_limit->prefix6 = Prefix6Edit->Text.ToIntDef(0);
	if(rate_limit->prefix6 > 128)
		rate_limit->prefix6 = 128;
	rate_limit->filter = FilterEdit->Text.ToIntDef(0);
	rate_limit->filter_duration = parse_duration(FilterDurationEdit->Text.c_str());
	rate_limit->filter_subnet_threshold = SubnetThresholdEdit->Text.ToIntDef(1);
	if(rate_limit->filter_subnet_threshold < 1)
		rate_limit->filter_subnet_threshold = 1;
	rate_limit->filter_silent = FilterSilentCheckBox->Checked;
}
//---------------------------------------------------------------------
void __fastcall TRateLimitCfgDlg::FilterEditChange(TObject *Sender)
{
	bool enabled = FilterEdit->Text.ToIntDef(0) > 0;

	FilterDurationLabel->Enabled = enabled;
	FilterDurationEdit->Enabled = enabled;
	SubnetThresholdLabel->Enabled = enabled;
	SubnetThresholdEdit->Enabled = enabled;
	FilterSilentCheckBox->Enabled = enabled;
}
//---------------------------------------------------------------------
