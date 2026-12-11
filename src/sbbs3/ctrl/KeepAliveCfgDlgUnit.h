//----------------------------------------------------------------------------
#ifndef KeepAliveCfgDlgUnitH
#define KeepAliveCfgDlgUnitH
//----------------------------------------------------------------------------
#include <vcl\System.hpp>
#include <vcl\Windows.hpp>
#include <vcl\SysUtils.hpp>
#include <vcl\Classes.hpp>
#include <vcl\Graphics.hpp>
#include <vcl\StdCtrls.hpp>
#include <vcl\Forms.hpp>
#include <vcl\Controls.hpp>
#include <vcl\Buttons.hpp>
#include <vcl\ExtCtrls.hpp>
#include "gen_defs.h"
//----------------------------------------------------------------------------
class TKeepAliveCfgDlg : public TForm
{
__published:
	TButton *OKBtn;
	TButton *CancelBtn;
	TLabel *IdleTimeoutLabel;
	TEdit *IdleTimeoutEdit;
	TLabel *MaxRequestsLabel;
	TEdit *MaxRequestsEdit;
	TLabel *MaxDurationLabel;
	TEdit *MaxDurationEdit;
	void __fastcall FormShow(TObject *Sender);
	void __fastcall OKBtnClick(TObject *Sender);
private:
public:
	virtual __fastcall TKeepAliveCfgDlg(TComponent* AOwner);
	uint* idle_timeout;
	uint* max_requests;
	uint* max_duration;
};
//----------------------------------------------------------------------------
extern PACKAGE TKeepAliveCfgDlg *KeepAliveCfgDlg;
//----------------------------------------------------------------------------
#endif
