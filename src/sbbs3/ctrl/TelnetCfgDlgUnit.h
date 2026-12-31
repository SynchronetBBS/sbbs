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

//----------------------------------------------------------------------------
#ifndef TelnetCfgDlgUnitH
#define TelnetCfgDlgUnitH
//----------------------------------------------------------------------------
#include <vcl\ExtCtrls.hpp>
#include <vcl\Buttons.hpp>
#include <vcl\StdCtrls.hpp>
#include <vcl\Controls.hpp>
#include <vcl\Forms.hpp>
#include <vcl\Graphics.hpp>
#include <vcl\Classes.hpp>
#include <vcl\SysUtils.hpp>
#include <vcl\Windows.hpp>
#include <vcl\System.hpp>
#include <Dialogs.hpp>
#include <ComCtrls.hpp>
//----------------------------------------------------------------------------
class TTelnetCfgDlg : public TForm
{
__published:
	TOpenDialog *OpenDialog;
    TPageControl *PageControl;
    TTabSheet *GeneralTabSheet;
    TTabSheet *TelnetTabSheet;
    TTabSheet *SoundTabSheet;
    TCheckBox *CmdLogCheckBox;
    TCheckBox *AutoStartCheckBox;
    TLabel *FirstNodeLabel;
    TEdit *FirstNodeEdit;
    TCheckBox *XtrnMinCheckBox;
    TLabel *LastNodeLabel;
    TEdit *LastNodeEdit;
    TCheckBox *HostnameCheckBox;
    TButton *OKBtn;
    TButton *CancelBtn;
    TButton *ApplyBtn;
    TLabel *InterfaceLabel;
    TEdit *TelnetInterfaceEdit;
    TLabel *TelnetPortLabel;
    TEdit *TelnetPortEdit;
	TCheckBox *TelnetGaCheckBox;
	TCheckBox *TelnetUsernameCheckBox;
    TCheckBox *AutoLogonCheckBox;
    TTabSheet *RLoginTabSheet;
    TLabel *RLoginPortLabel;
    TEdit *RLoginPortEdit;
    TLabel *RLoginInterfaceLabel;
    TEdit *RLoginInterfaceEdit;
    TCheckBox *RLoginEnabledCheckBox;
    TButton *RLoginIPallowButton;
	TCheckBox *EventsCheckBox;
    TTabSheet *SshTabSheet;
    TLabel *SshPortLabel;
    TEdit *SshPortEdit;
    TCheckBox *SshEnabledCheckBox;
    TLabel *SshInterfaceLabel;
    TEdit *SshInterfaceEdit;
        TCheckBox *DosSupportCheckBox;
    TLabel *MaxConConLabel;
    TEdit *MaxConConEdit;
    TLabel *SshConnectTimeoutLabel;
    TEdit *SshConnTimeoutEdit;
    TButton *ConfigureSoundButton;
    TCheckBox *EventsLogFileCheckBox;
    TCheckBox *LogFileCheckBox;
    TCheckBox *SFTPEnabledCheckBox;
    TLabel *SFTPMaxInactivityLabel;
    TEdit *SFTPMaxInactivityEdit;
    TCheckBox *MaxClientsErrorCheckBox;
    TLabel *LoginArsLabel;
    TEdit *LoginArsEdit;
    TLabel *TermSizeLabel;
    TEdit *TermWidthEdit;
    TLabel *TermSizeByLabel;
    TEdit *TermHeightEdit;
    TGroupBox *SFTPGroupBox;
    TGroupBox *PetsciiGroupBox;
    TLabel *PetsciiStatusLabel;
    TButton *ProxyButton;
    TLabel *PetPortLabel;
    TLabel *Pet80PortLabel;
    TEdit *Pet40PortEdit;
    TEdit *Pet80PortEdit;
    TCheckBox *SshAnyAuthCheckBox;
    TCheckBox *SshGroup14CheckBox;
    TCheckBox *SshPqKexOnlyCheckBox;
    TCheckBox *SshHmacCheckBox;
    TCheckBox *SshLegacySha1CheckBox;
    TLabel *SshErrorLevelLabel;
    TComboBox *SshErrorLevelComboBox;
    TTabSheet *LimitsTabSheet;
    TTabSheet *EventsTabSheet;
    TLabel *EventLogLevelLabel;
    TComboBox *EventLogLevelComboBox;
    TCheckBox *QWKEventsCheckBox;
    TCheckBox *NewDayEventsCheckBox;
    TLabel *SessionInactivityLabel;
    TEdit *SessionInactivityEdit;
    TLabel *LoginInactivityLabel;
    TEdit *LoginInactivityEdit;
    TLabel *NewUserInactivityLabel;
    TEdit *NewUserInactivityEdit;
    TLabel *DumbTermInactivityLabel;
    TEdit *DumbTermInactivityEdit;
    TLabel *MaxConConFilterLabel;
    TEdit *MaxConConFilterEdit;
    TLabel *MaxConConFilterDurationLabel;
    TEdit *MaxConConFilterDurationEdit;
    TCheckBox *MaxConConFilterSilentCheckBox;
	void __fastcall FormShow(TObject *Sender);
	void __fastcall OKBtnClick(TObject *Sender);
    void __fastcall RLoginEnabledCheckBoxClick(TObject *Sender);
    void __fastcall RLoginIPallowButtonClick(TObject *Sender);
    void __fastcall SshEnabledCheckBoxClick(TObject *Sender);
    void __fastcall PetsciiStatusUpdate(TObject *Sender);
    void __fastcall EventsCheckBoxClick(TObject *Sender);
    void __fastcall SFTPEnabledCheckBoxClick(TObject *Sender);
    void __fastcall ConfigureSoundButtonClick(TObject *Sender);
    void __fastcall ProxyButtonClick(TObject *Sender);
    void __fastcall MaxConConFilterEditChange(TObject *Sender);
private:
public:
	virtual __fastcall TTelnetCfgDlg(TComponent* AOwner);
};
//----------------------------------------------------------------------------
extern PACKAGE TTelnetCfgDlg *TelnetCfgDlg;
//----------------------------------------------------------------------------
#endif    
