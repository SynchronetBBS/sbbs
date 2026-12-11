object ServicesCfgDlg: TServicesCfgDlg
  Left = 841
  Top = 296
  BorderStyle = bsDialog
  Caption = 'Services Configuration'
  ClientHeight = 297
  ClientWidth = 286
  Color = clBtnFace
  Icon.Data = {
    0000010001002020100000000000E80200001600000028000000200000004000
    0000010004000000000080020000000000000000000000000000000000000000
    000000008000008000000080800080000000800080008080000080808000C0C0
    C0000000FF0000FF000000FFFF00FF000000FF00FF00FFFF0000FFFFFF000000
    0000000000000000000000000000000000000000007777770000000000000000
    0000000000000007000000000000000000000000000000070000000000000000
    0000000000777007000000000000000000077070007770070000700000000000
    0077000700787000000007000000000007708000077877000070007000000000
    07088807777777770777000700000000008F88877FFFFF077887700700000000
    00088888F88888FF08870070000000000000880888877778F070007000000007
    77088888880007778F770077777000700008F088007777077F07000000700700
    008F08880800077778F7700000700708888F0880F08F807078F7777700700708
    F88F0780F070F07078F7887700700708888F0780F077807088F7777700700700
    008F0788FF00080888F77000007000000008F0780FFFF0088F77007000000000
    0008F07788000888887700700000000000008F07788888880870007000000000
    00088FF0077788088887000700000000008F888FF00000F87887700700000000
    0708F8088FFFFF88078700700000000007708000088888000070070000000000
    0077007000888007000070000000000000077700008F80070007000000000000
    0000000000888007000000000000000000000000000000070000000000000000
    000000000777777700000000000000000000000000000000000000000000FFFF
    FFFFFFFC0FFFFFFC0FFFFFF80FFFFFF80FFFFE180E7FFC00043FF800001FF800
    000FF800000FFC00001FFE00001FE0000001C000000180000001800000018000
    00018000000180000001FC00001FFC00001FFE00001FFC00000FF800000FF800
    001FF800003FFC180C7FFE380EFFFFF80FFFFFF80FFFFFF80FFFFFFFFFFF}
  Font.Charset = DEFAULT_CHARSET
  Font.Color = clWindowText
  Font.Height = -12
  Font.Name = 'Microsoft Sans Serif'
  Font.Style = []
  OldCreateOrder = False
  Position = poScreenCenter
  OnClose = FormClose
  OnShow = FormShow
  DesignSize = (
    286
    297)
  PixelsPerInch = 96
  TextHeight = 13
  object PageControl: TPageControl
    Left = 2
    Top = 3
    Width = 278
    Height = 251
    ActivePage = SoundTabSheet
    TabIndex = 2
    TabOrder = 0
    object GeneralTabSheet: TTabSheet
      Caption = 'General'
      object InterfaceLabel: TLabel
        Left = 7
        Top = 34
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object GlobalSettingsLabel: TLabel
        Left = 8
        Top = 120
        Width = 156
        Height = 13
        Caption = 'Global Service Settings (defaults)'
      end
      object AutoStartCheckBox: TCheckBox
        Left = 7
        Top = 10
        Width = 117
        Height = 20
        Hint = 'Automatically start Services'
        Caption = 'Auto Startup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object NetworkInterfaceEdit: TEdit
        Left = 85
        Top = 34
        Width = 156
        Height = 21
        Hint = 
          'Comma-separated list of IP addresses to accept incoming connecti' +
          'ons'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object HostnameCheckBox: TCheckBox
        Left = 148
        Top = 10
        Width = 119
        Height = 20
        Hint = 'Automatically lookup client'#39's hostnames via DNS'
        Caption = 'Hostname Lookup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object GlobalValueListEditor: TValueListEditor
        Left = 8
        Top = 140
        Width = 250
        Height = 75
        Hint = 'Global settings for services'
        KeyOptions = [keyEdit, keyAdd, keyDelete, keyUnique]
        Options = [goFixedVertLine, goFixedHorzLine, goVertLine, goHorzLine, goColSizing, goEditing, goThumbTracking]
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
        OnValidate = GlobalValueListEditorValidate
        ColWidths = (
          99
          145)
      end
      object MaxClientsErrorCheckBox: TCheckBox
        Left = 7
        Top = 60
        Width = 135
        Height = 20
        Hint = 
          'Log an error when a connection is refused because a service''s Ma' +
          'x Clients was reached'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Log Error When Full'
        TabOrder = 3
      end
      object RateLimitButton: TButton
        Left = 148
        Top = 60
        Width = 119
        Height = 21
        Hint = 'Configure connection rate limits and auto-filtering'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Rate Limits...'
        TabOrder = 4
        OnClick = RateLimitButtonClick
      end
      object LoginArsLabel: TLabel
        Left = 7
        Top = 86
        Width = 135
        Height = 20
        AutoSize = False
        Caption = 'Login Requirements'
      end
      object LoginArsEdit: TEdit
        Left = 148
        Top = 86
        Width = 119
        Height = 21
        Hint = 'Access requirements a user must meet to log in to this server'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end
    end
    object ServicesTabSheet: TTabSheet
      Caption = 'Services'
      ImageIndex = 2
      object CheckListBox: TCheckListBox
        Left = 8
        Top = 8
        Width = 250
        Height = 82
        Hint = 'Services and their enabled/disabled state'
        ItemHeight = 13
        ParentShowHint = False
        PopupMenu = ServicesCfgPopupMenu
        ShowHint = True
        TabOrder = 0
        OnClick = CheckListBoxClick
        OnKeyDown = CheckListBoxKeyDown
      end
      object ValueListEditor: TValueListEditor
        Left = 8
        Top = 97
        Width = 250
        Height = 118
        Hint = 'Service settings (use Insert to add new values)'
        KeyOptions = [keyEdit, keyAdd, keyDelete, keyUnique]
        Options = [goFixedVertLine, goFixedHorzLine, goVertLine, goHorzLine, goColSizing, goEditing, goThumbTracking]
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
        Visible = False
        OnValidate = ValueListEditorValidate
        ColWidths = (
          99
          145)
      end
    end
    object SoundTabSheet: TTabSheet
      Caption = 'Sound'
      ImageIndex = 2
      object ConfigureSoundButton: TButton
        Left = 8
        Top = 8
        Width = 257
        Height = 25
        Caption = 'Configure Common Server Event Sounds'
        TabOrder = 0
        OnClick = ConfigureSoundButtonClick
      end
    end
  end
  object OKBtn: TButton
    Left = 20
    Top = -38
    Width = 76
    Height = 24
    Anchors = [akLeft, akBottom]
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 1
  end
  object CancelBtn: TButton
    Left = 104
    Top = -38
    Width = 75
    Height = 24
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Cancel'
    ModalResult = 2
    TabOrder = 2
  end
  object ApplyBtn: TButton
    Left = 189
    Top = -38
    Width = 76
    Height = 24
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Apply'
    TabOrder = 3
  end
  object OKButton: TButton
    Left = 20
    Top = 263
    Width = 76
    Height = 25
    Anchors = [akLeft, akBottom]
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 4
    OnClick = OKButtonClick
  end
  object CancelButton: TButton
    Left = 104
    Top = 263
    Width = 75
    Height = 25
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Cancel'
    ModalResult = 2
    TabOrder = 5
  end
  object ApplyButton: TButton
    Left = 189
    Top = 263
    Width = 76
    Height = 25
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Apply'
    TabOrder = 6
    OnClick = OKButtonClick
  end
  object ServicesCfgPopupMenu: TPopupMenu
    Left = 136
    Top = 56
    object ServiceAdd: TMenuItem
      Caption = 'Add'
      Hint = 'Add a new service'
      OnClick = ServiceAddClick
    end
    object ServiceRemove: TMenuItem
      Caption = 'Remove'
      Hint = 'Remove the selected service'
      OnClick = ServiceRemoveClick
    end
  end
end
