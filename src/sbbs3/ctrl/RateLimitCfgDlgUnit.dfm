object RateLimitCfgDlg: TRateLimitCfgDlg
  Left = 900
  Top = 400
  BorderStyle = bsDialog
  Caption = 'Rate Limiting'
  ClientHeight = 293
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
  object ConnectsLabel: TLabel
    Left = 8
    Top = 12
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'Max Connections'
  end
  object ConnectsEdit: TEdit
    Left = 160
    Top = 12
    Width = 45
    Height = 23
    Hint = 
      'Maximum connections allowed from a client in the period (0=unlim' +
      'ited), enforced at accept'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 0
  end
  object ConnectPeriodLabel: TLabel
    Left = 211
    Top = 12
    Width = 24
    Height = 21
    AutoSize = False
    Caption = 'per'
  end
  object ConnectPeriodEdit: TEdit
    Left = 240
    Top = 12
    Width = 80
    Height = 23
    Hint = 'Connection rate limit period (e.g. 1 hour)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 1
  end
  object RequestsLabel: TLabel
    Left = 8
    Top = 42
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'Max Requests'
  end
  object RequestsEdit: TEdit
    Left = 160
    Top = 42
    Width = 45
    Height = 23
    Hint = 
      'Maximum requests allowed from a client in the period (0=unlimite' +
      'd)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 2
  end
  object RequestPeriodLabel: TLabel
    Left = 211
    Top = 42
    Width = 24
    Height = 21
    AutoSize = False
    Caption = 'per'
  end
  object RequestPeriodEdit: TEdit
    Left = 240
    Top = 42
    Width = 80
    Height = 23
    Hint = 'Request rate limit period (e.g. 1 hour)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 3
  end
  object Prefix4Label: TLabel
    Left = 8
    Top = 72
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'IPv4 Subnet Prefix'
  end
  object Prefix4Edit: TEdit
    Left = 160
    Top = 72
    Width = 45
    Height = 23
    Hint = 
      'Count IPv4 clients in a subnet of this many bits together (e.g. ' +
      '24), 0=per-host IP address'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 4
  end
  object Prefix6Label: TLabel
    Left = 8
    Top = 102
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'IPv6 Subnet Prefix'
  end
  object Prefix6Edit: TEdit
    Left = 160
    Top = 102
    Width = 45
    Height = 23
    Hint = 
      'Count IPv6 clients in a subnet of this many bits together (e.g. ' +
      '64), 0=per-host IP address'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 5
  end
  object FilterLabel: TLabel
    Left = 8
    Top = 132
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'Auto-Filter Threshold'
  end
  object FilterEdit: TEdit
    Left = 160
    Top = 132
    Width = 45
    Height = 23
    Hint = 
      'Times a client (or subnet) may exceed a rate limit before being ' +
      'added to the IP filter (0=disabled)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 6
    OnChange = FilterEditChange
  end
  object FilterDurationLabel: TLabel
    Left = 8
    Top = 162
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'Auto-Filter Duration'
  end
  object FilterDurationEdit: TEdit
    Left = 160
    Top = 162
    Width = 80
    Height = 23
    Hint = 
      'Lifetime of an automatically-added IP filter entry (0=forever)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 7
  end
  object SubnetThresholdLabel: TLabel
    Left = 8
    Top = 192
    Width = 150
    Height = 21
    AutoSize = False
    Caption = 'Subnet Filter Threshold'
  end
  object SubnetThresholdEdit: TEdit
    Left = 160
    Top = 192
    Width = 45
    Height = 23
    Hint = 
      'Distinct abusive hosts in a subnet required before the whole sub' +
      'net is filtered (minimum 1)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 8
  end
  object FilterSilentCheckBox: TCheckBox
    Left = 8
    Top = 222
    Width = 312
    Height = 23
    Hint = 
      'Add abusers to text/ip-silent.can (dropped without logging) inst' +
      'ead of text/ip.can'
    ParentShowHint = False
    ShowHint = True
    Caption = 'Auto-Filter Silently (to ip-silent.can)'
    TabOrder = 9
  end
  object OKBtn: TButton
    Left = 83
    Top = 258
    Width = 75
    Height = 25
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 10
    OnClick = OKBtnClick
  end
  object CancelBtn: TButton
    Left = 171
    Top = 258
    Width = 75
    Height = 25
    Caption = 'Cancel'
    Cancel = True
    ModalResult = 2
    TabOrder = 11
  end
end
