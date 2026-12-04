//----------------------------------------------------------------------------
#ifndef RateLimitCfgDlgUnitH
#define RateLimitCfgDlgUnitH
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
#include "startup.h"
//----------------------------------------------------------------------------
class TRateLimitCfgDlg : public TForm
{
__published:
	TButton *OKBtn;
	TButton *CancelBtn;
	TLabel *ConnectsLabel;
	TEdit *ConnectsEdit;
	TLabel *ConnectPeriodLabel;
	TEdit *ConnectPeriodEdit;
	TLabel *RequestsLabel;
	TEdit *RequestsEdit;
	TLabel *RequestPeriodLabel;
	TEdit *RequestPeriodEdit;
	TLabel *Prefix4Label;
	TEdit *Prefix4Edit;
	TLabel *Prefix6Label;
	TEdit *Prefix6Edit;
	TLabel *FilterLabel;
	TEdit *FilterEdit;
	TLabel *FilterDurationLabel;
	TEdit *FilterDurationEdit;
	TLabel *SubnetThresholdLabel;
	TEdit *SubnetThresholdEdit;
	TCheckBox *FilterSilentCheckBox;
	void __fastcall FormShow(TObject *Sender);
	void __fastcall OKBtnClick(TObject *Sender);
	void __fastcall FilterEditChange(TObject *Sender);
private:
public:
	virtual __fastcall TRateLimitCfgDlg(TComponent* AOwner);
	// A NULL pair disables the matching row: not every server has both limits
	uint* max_connects;
	uint* connect_period;
	uint* max_requests;
	uint* request_period;
	struct rate_limit_settings* rate_limit;
};
//----------------------------------------------------------------------------
extern PACKAGE TRateLimitCfgDlg *RateLimitCfgDlg;
//----------------------------------------------------------------------------
#endif
