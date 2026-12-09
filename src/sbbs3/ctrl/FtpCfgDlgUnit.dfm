object FtpCfgDlg: TFtpCfgDlg
  Left = 1021
  Top = 407
  BorderStyle = bsDialog
  Caption = 'FTP Server Configuration'
  ClientHeight = 271
  ClientWidth = 286
  Color = clBtnFace
  Font.Charset = DEFAULT_CHARSET
  Font.Color = clWindowText
  Font.Height = -12
  Font.Name = 'Microsoft Sans Serif'
  Font.Style = []
  OldCreateOrder = True
  Position = poScreenCenter
  OnShow = FormShow
  DesignSize = (
    286
    271)
  PixelsPerInch = 96
  TextHeight = 13
  object PageControl: TPageControl
    Left = 3
    Top = 3
    Width = 278
    Height = 225
    ActivePage = SoundTabSheet
    TabIndex = 4
    TabOrder = 0
    object GeneralTabSheet: TTabSheet
      Caption = 'General'
      object MaxClientesLabel: TLabel
        Left = 7
        Top = 86
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Max Clients'
      end
      object MaxInactivityLabel: TLabel
        Left = 7
        Top = 112
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Max Inactivity'
      end
      object PortLabel: TLabel
        Left = 7
        Top = 60
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Control Port'
      end
      object InterfaceLabel: TLabel
        Left = 7
        Top = 34
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object QwkTimeoutLabel: TLabel
        Left = 148
        Top = 138
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'QWK Timeout'
      end
      object MaxConConLabel: TLabel
        Left = 7
        Top = 138
        Width = 85
        Height = 19
        AutoSize = False
        Caption = 'Max Con-Conn'
      end
      object AutoStartCheckBox: TCheckBox
        Left = 7
        Top = 10
        Width = 117
        Height = 20
        Hint = 'Automatically start FTP server'
        Caption = 'Auto Startup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object MaxClientsEdit: TEdit
        Left = 85
        Top = 86
        Width = 39
        Height = 21
        Hint = 'Maximum number of simultaneous clients (default=10)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object MaxInactivityEdit: TEdit
        Left = 85
        Top = 112
        Width = 39
        Height = 21
        Hint = 
          'Maximum number of seconds of inactivity before disconnect (defau' +
          'lt=300)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end
      object PortEdit: TEdit
        Left = 85
        Top = 60
        Width = 39
        Height = 21
        Hint = 'TCP port to use for FTP control connections (default=21)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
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
      object AllowQWKCheckBox: TCheckBox
        Left = 148
        Top = 112
        Width = 119
        Height = 20
        Hint = 'Allow QWK packet transfers'
        Caption = 'QWK Packets'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 9
        OnClick = AllowQWKCheckBoxClick
      end
      object LocalFileSysCheckBox: TCheckBox
        Left = 148
        Top = 60
        Width = 119
        Height = 20
        Hint = 
          'Allow sysop access to local file system (requires sysop password' +
          ')'
        Caption = 'Local File System'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 7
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
      object AllowBounceCheckBox: TCheckBox
        Left = 148
        Top = 86
        Width = 125
        Height = 20
        Hint = 'Allow authenticated users to use FTP Bounce (not recommended)'
        Caption = 'Allow Bouncing'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 8
      end
      object QwkTimeoutEdit: TEdit
        Left = 223
        Top = 138
        Width = 39
        Height = 21
        Hint = 'Maximum number of seconds before QWK packet creation timeout'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 10
      end
      object MaxConConEdit: TEdit
        Left = 85
        Top = 138
        Width = 39
        Height = 21
        Hint = 'Maximum Concurrent Connections from same IP (0=unlimited)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
      end
      object LoginArsLabel: TLabel
        Left = 7
        Top = 164
        Width = 135
        Height = 20
        AutoSize = False
        Caption = 'Login Requirements'
      end
      object LoginArsEdit: TEdit
        Left = 148
        Top = 164
        Width = 119
        Height = 21
        Hint = 'Access requirements a user must meet to log in to this server'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 11
      end
    end
    object PasvTabSheet: TTabSheet
      Caption = 'Passive'
      ImageIndex = 4
      object PasvIpLabel: TLabel
        Left = 7
        Top = 10
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'IPv4 Address'
      end
      object PasvPortLabel: TLabel
        Left = 7
        Top = 36
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Port Range'
      end
      object PasvPortThroughLabel: TLabel
        Left = 124
        Top = 36
        Width = 13
        Height = 20
        Alignment = taCenter
        AutoSize = False
        Caption = '-'
      end
      object PasvIPv4AddrEdit: TEdit
        Left = 85
        Top = 10
        Width = 92
        Height = 21
        Hint = 'Your static public IP address or blank for <unspecified>'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object PasvPortLowEdit: TEdit
        Left = 85
        Top = 36
        Width = 39
        Height = 21
        Hint = 
          'Lowest TCP port to use for passive FTP data connections (default' +
          '=1024)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object PasvPortHighEdit: TEdit
        Left = 137
        Top = 36
        Width = 39
        Height = 21
        Hint = 
          'Highest TCP port to use for passive FTP data connections (defaul' +
          't=65535)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object PasvIpLookupCheckBox: TCheckBox
        Left = 184
        Top = 10
        Width = 73
        Height = 20
        Hint = 'Get passive IP address from public hostname (dynamic IP)'
        Caption = 'Lookup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
        OnClick = PasvIpLookupCheckBoxClick
      end
    end
    object LogTabSheet: TTabSheet
      Caption = 'Log'
      ImageIndex = 1
      object DebugTxCheckBox: TCheckBox
        Left = 7
        Top = 58
        Width = 156
        Height = 20
        Hint = 'Log (debug) transmitted FTP responses'
        Caption = 'Transmitted Responses'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object CmdLogCheckBox: TCheckBox
        Left = 7
        Top = 34
        Width = 156
        Height = 19
        Hint = 'Log (debug) all received FTP commands'
        Caption = 'Received Commands'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object DebugDataCheckBox: TCheckBox
        Left = 7
        Top = 82
        Width = 156
        Height = 19
        Hint = 'Log (debug) data channel operations'
        Caption = 'Data Channel Activity'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object LogFileCheckBox: TCheckBox
        Left = 7
        Top = 106
        Width = 117
        Height = 20
        Hint = 'Save log entries to a file (in your DATA/LOGS directory)'
        Caption = 'Log to Disk'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object MaxClientsErrorCheckBox: TCheckBox
        Left = 7
        Top = 10
        Width = 156
        Height = 20
        Hint = 
          'Log an error when a connection is refused because Max Clients wa' +
          's reached'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Log Error When Full'
        TabOrder = 0
      end
    end
    object AdvancedTabSheet: TTabSheet
      Caption = 'Advanced'
      object MinFileSizeLabel: TLabel
        Left = 7
        Top = 10
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Min Upload'
      end
      object MinFileSizeEdit: TEdit
        Left = 85
        Top = 10
        Width = 45
        Height = 21
        Hint = 'Minimum size of an uploaded file'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object MaxFileSizeLabel: TLabel
        Left = 7
        Top = 36
        Width = 78
        Height = 20
        AutoSize = False
        Caption = 'Max Upload'
      end
      object MaxFileSizeEdit: TEdit
        Left = 85
        Top = 36
        Width = 45
        Height = 21
        Hint = 'Maximum size of an uploaded file (0=unlimited)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object FtpsCheckBox: TCheckBox
        Left = 7
        Top = 88
        Width = 200
        Height = 20
        Hint = 
          'Allow clients to encrypt sessions with AUTH TLS (explicit FTPS)'
        ParentShowHint = False
        ShowHint = True
        Caption = 'TLS (FTPS) Support'
        TabOrder = 4
      end
      object RateLimitButton: TButton
        Left = 7
        Top = 114
        Width = 120
        Height = 21
        Hint = 'Configure request rate limits and auto-filtering'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Rate Limits...'
        TabOrder = 5
        OnClick = RateLimitButtonClick
      end
      object AutoIndexCheckBox: TCheckBox
        Left = 7
        Top = 62
        Width = 78
        Height = 19
        Hint = 'Automatically generate index files for file descriptions'
        Caption = 'Index File'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
        OnClick = AutoIndexCheckBoxClick
      end
      object IndexFileNameEdit: TEdit
        Left = 85
        Top = 62
        Width = 156
        Height = 21
        Hint = 'Name of ASCII index file (default=00index)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object MinFileSizeUnitLabel: TLabel
        Left = 135
        Top = 10
        Width = 40
        Height = 20
        AutoSize = False
        Caption = 'bytes'
      end
      object MaxFileSizeUnitLabel: TLabel
        Left = 135
        Top = 36
        Width = 40
        Height = 20
        AutoSize = False
        Caption = 'bytes'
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
    Top = 237
    Width = 76
    Height = 25
    Anchors = [akLeft, akBottom]
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 1
    OnClick = OKBtnClick
  end
  object CancelBtn: TButton
    Left = 104
    Top = 237
    Width = 75
    Height = 25
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Cancel'
    ModalResult = 2
    TabOrder = 2
  end
  object ApplyBtn: TButton
    Left = 189
    Top = 237
    Width = 76
    Height = 25
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Apply'
    TabOrder = 3
    OnClick = OKBtnClick
  end
  object OpenDialog: TOpenDialog
    Filter = 'Wave Files|*.wav'
    Options = [ofHideReadOnly, ofNoChangeDir, ofEnableSizing, ofDontAddToRecent]
    Top = 240
  end
end
