object KeepAliveCfgDlg: TKeepAliveCfgDlg
  Left = 900
  Top = 400
  BorderStyle = bsDialog
  Caption = 'Keep-Alive Connections'
  ClientHeight = 145
  ClientWidth = 250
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
  object IdleTimeoutLabel: TLabel
    Left = 8
    Top = 12
    Width = 110
    Height = 21
    AutoSize = False
    Caption = 'Idle Timeout'
  end
  object IdleTimeoutEdit: TEdit
    Left = 120
    Top = 12
    Width = 120
    Height = 23
    Hint = 
      'Close a connection when no new request arrives within this long ' +
      'of the previous one (0=Max Inactivity, which also applies when t' +
      'his is longer)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 0
  end
  object MaxRequestsLabel: TLabel
    Left = 8
    Top = 42
    Width = 110
    Height = 21
    AutoSize = False
    Caption = 'Max Requests'
  end
  object MaxRequestsEdit: TEdit
    Left = 120
    Top = 42
    Width = 120
    Height = 23
    Hint = 
      'Close a connection after it has carried this many requests (0=un' +
      'limited)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 1
  end
  object MaxDurationLabel: TLabel
    Left = 8
    Top = 72
    Width = 110
    Height = 21
    AutoSize = False
    Caption = 'Max Duration'
  end
  object MaxDurationEdit: TEdit
    Left = 120
    Top = 72
    Width = 120
    Height = 23
    Hint = 
      'Close a connection after its next response once it has been ope' +
      'n this long (0=unlimited)'
    ParentShowHint = False
    ShowHint = True
    TabOrder = 2
  end
  object OKBtn: TButton
    Left = 43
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
    Left = 131
    Top = 110
    Width = 75
    Height = 25
    Caption = 'Cancel'
    Cancel = True
    ModalResult = 2
    TabOrder = 4
  end
end
