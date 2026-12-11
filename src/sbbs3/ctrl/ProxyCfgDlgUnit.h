//----------------------------------------------------------------------------
#ifndef ProxyCfgDlgUnitH
#define ProxyCfgDlgUnitH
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
class TProxyCfgDlg : public TForm
{
__published:
	TButton *OKBtn;
	TButton *CancelBtn;
	TCheckBox *HaproxyCheckBox;
	TLabel *IpHeaderLabel;
	TEdit *IpHeaderEdit;
	TLabel *TrustLabel;
	TEdit *TrustEdit;
	void __fastcall FormShow(TObject *Sender);
	void __fastcall OKBtnClick(TObject *Sender);
	void __fastcall ProxyChange(TObject *Sender);
private:
public:
	virtual __fastcall TProxyCfgDlg(TComponent* AOwner);
	uint32_t* options;		// BBS_OPT_HAPROXY_PROTO
	char* ip_header;		// NULL disables the Client IP Header row
	size_t ip_header_size;
	char* trust;
	size_t trust_size;
};
//----------------------------------------------------------------------------
extern PACKAGE TProxyCfgDlg *ProxyCfgDlg;
//----------------------------------------------------------------------------
#endif
