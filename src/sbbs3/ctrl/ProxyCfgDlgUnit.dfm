object ProxyCfgDlg: TProxyCfgDlg
  Left = 900
  Top = 400
  BorderStyle = bsDialog
  Caption = 'Reverse Proxy'
  ClientHeight = 145
  ClientWidth = 330
  Color = clBtnFace
  Font.Charset = DEFAULT_CHARSET
  Font.Color = clWindowText
  Font.Height = -12
  Font.Name = 'Microsoft Sans Serif'
  Font.Style = []
  OldCreateOrder = True
  Position = poScreenCenter
  OnShow = FormShow
  PixelsPerInch = 96
  TextHeight = 15
  object HaproxyCheckBox: TCheckBox
    Left = 8
    Top = 12
    Width = 312
    Height = 23
    Hint = 
      'Connections from a trusted proxy begin with a PROXY protocol (v1' +
      ' or v2) header giving the client''s IP address'
    ParentShowHint = False
    ShowHint = True
    Caption = 'PROXY Protocol'
    TabOrder = 0
    OnClick = ProxyChange
  end
  object IpHeaderLabel: TLabel
    Left = 8
    Top = 42
    Width = 110
    Height = 21
    AutoSize = False
    Caption = 'Client IP Header'
  end
  object IpHeaderEdit: TEdit
    Left = 120
    Top = 42
    Width = 200
    Height = 23
    Hint = 
      'Request header carrying the client''s IP address (e.g. CF-Connect' +
      'ing-IP or X-Forwarded-For), blank to disable'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 1
    OnChange = ProxyChange
  end
  object TrustLabel: TLabel
    Left = 8
    Top = 72
    Width = 110
    Height = 21
    AutoSize = False
    Caption = 'Trusted Proxies'
  end
  object TrustEdit: TEdit
    Left = 120
    Top = 72
    Width = 200
    Height = 23
    Hint = 
      'Comma-separated IP addresses or CIDR ranges of proxies to believ' +
      'e (blank=any client, so any client can claim any IP address)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 2
  end
  object OKBtn: TButton
    Left = 83
    Top = 110
    Width = 75
    Height = 25
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 3
    OnClick = OKBtnClick
  end
  object CancelBtn: TButton
    Left = 171
    Top = 110
    Width = 75
    Height = 25
    Caption = 'Cancel'
    Cancel = True
    ModalResult = 2
    TabOrder = 4
  end
end
