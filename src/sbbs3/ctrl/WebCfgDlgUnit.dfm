object WebCfgDlg: TWebCfgDlg
  Left = 856
  Top = 332
  BorderStyle = bsDialog
  Caption = 'Web Server Configuration'
  ClientHeight = 313
  ClientWidth = 330
  Color = clBtnFace
  Font.Charset = DEFAULT_CHARSET
  Font.Color = clWindowText
  Font.Height = -12
  Font.Name = 'Microsoft Sans Serif'
  Font.Style = []
  OldCreateOrder = False
  Position = poScreenCenter
  ShowHint = True
  OnShow = FormShow
  DesignSize = (
    330
    313)
  PixelsPerInch = 96
  TextHeight = 15
  object PageControl: TPageControl
    Left = 3
    Top = 3
    Width = 321
    Height = 260
    ActivePage = HttpTabSheet
    TabIndex = 2
    TabOrder = 0
    object GeneralTabSheet: TTabSheet
      Caption = 'General'
      object MaxClientesLabel: TLabel
        Left = 8
        Top = 102
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Max Clients'
      end
      object MaxInactivityLabel: TLabel
        Left = 8
        Top = 132
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Max Inactivity'
      end
      object PortLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Listening Port'
      end
      object InterfaceLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object MaxConConLabel: TLabel
        Left = 8
        Top = 162
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Max Con-Conn'
      end
      object AutoStartCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 135
        Height = 23
        Hint = 'Automatically start Web server'
        Caption = 'Auto Startup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object MaxClientsEdit: TEdit
        Left = 98
        Top = 102
        Width = 45
        Height = 23
        Hint = 'Maximum number of simultaneous clients (0=unlimited)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object MaxInactivityEdit: TEdit
        Left = 98
        Top = 132
        Width = 45
        Height = 23
        Hint = 
          'Maximum number of seconds of inactivity before disconnect (defau' +
          'lt=120)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end
      object PortEdit: TEdit
        Left = 98
        Top = 72
        Width = 45
        Height = 23
        Hint = 'TCP port to use for HTTP connections (default=80)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object NetworkInterfaceEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 23
        Hint = 
          'Comma-separated list of IP addresses to accept incoming connecti' +
          'ons'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object HostnameCheckBox: TCheckBox
        Left = 171
        Top = 12
        Width = 137
        Height = 23
        Hint = 'Automatically lookup client'#39's hostnames via DNS'
        Caption = 'Hostname Lookup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object MaxConConEdit: TEdit
        Left = 98
        Top = 162
        Width = 45
        Height = 23
        Hint = 'Maximum Concurrent Connections from same IP (0=unlimited)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
      end
      object RateLimitButton: TButton
        Left = 171
        Top = 101
        Width = 135
        Height = 25
        Hint = 
          'Configure connection and request rate limits and auto-filtering'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Rate Limits...'
        TabOrder = 7
        OnClick = RateLimitButtonClick
      end
      object KeepAliveButton: TButton
        Left = 171
        Top = 131
        Width = 135
        Height = 25
        Hint = 
          'Configure the idle timeout, maximum requests, and maximum durati' +
          'on of HTTP keep-alive connections'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Keep-Alive...'
        TabOrder = 8
        OnClick = KeepAliveButtonClick
      end
      object ProxyButton: TButton
        Left = 171
        Top = 161
        Width = 135
        Height = 25
        Hint = 
          'Configure client IP header, PROXY protocol support, and trusted ' +
          'proxies'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Reverse Proxy...'
        TabOrder = 9
        OnClick = ProxyButtonClick
      end
      object LoginArsLabel: TLabel
        Left = 8
        Top = 192
        Width = 160
        Height = 21
        AutoSize = False
        Caption = 'Login Requirements'
      end
      object LoginArsEdit: TEdit
        Left = 171
        Top = 192
        Width = 135
        Height = 23
        Hint = 'Access requirements a user must meet to log in to this server'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 10
      end
    end
    object TlsTabSheet: TTabSheet
      Caption = 'TLS'
      ImageIndex = 5
      object TlsInterfaceLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object TlsPortLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Listening Port'
      end
      object TlsEnableCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 135
        Height = 23
        Hint = 'Enables HTTPS (HTTP over TLS/SSL)'
        Caption = 'Enabled'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
        OnClick = TlsEnableCheckBoxClick
      end
      object TlsInterfaceEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 21
        Hint = 
          'Comma-separated list of IP addresses to accept incoming connecti' +
          'ons'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object TlsPortEdit: TEdit
        Left = 98
        Top = 72
        Width = 45
        Height = 21
        Hint = 'TCP port to use for HTTPS connections (default=443)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object HSTSEnableCheckBox: TCheckBox
        Left = 171
        Top = 12
        Width = 137
        Height = 23
        Hint = 'HTTP Strict Transport Security'
        Caption = 'HSTS Support'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object NoHttpCheckBox: TCheckBox
        Left = 8
        Top = 102
        Width = 270
        Height = 23
        Hint = 'Don''t accept plain (unencrypted) HTTP connections'
        ParentShowHint = False
        ShowHint = True
        Caption = 'HTTPS Only (disable HTTP)'
        TabOrder = 4
      end
    end
    object HttpTabSheet: TTabSheet
      Caption = 'HTTP'
      ImageIndex = 3
      object HtmlDirLabel: TLabel
        Left = 8
        Top = 12
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'HTML Root'
      end
      object ErrorSubDirLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'Error SubDir'
      end
      object ServerSideJsExtLabel: TLabel
        Left = 8
        Top = 132
        Width = 165
        Height = 23
        AutoSize = False
        Caption = 'Server-Side JS File Extension'
      end
      object IndexLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'Index Files'
      end
      object AuthTypesLabel: TLabel
        Left = 8
        Top = 102
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Auth Types'
      end
      object HtmlRootEdit: TEdit
        Left = 98
        Top = 12
        Width = 180
        Height = 23
        Hint = 'Root directory for HTML files (off of CTRL directory)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object ErrorSubDirEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 23
        Hint = 'Error sub-directory (off of HTML root)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object ServerSideJsExtEdit: TEdit
        Left = 180
        Top = 132
        Width = 98
        Height = 23
        Hint = 
          'File extension that denotes server-side JavaScript files (e.g. "' +
          '.ssjs")'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object VirtualHostsCheckBox: TCheckBox
        Left = 8
        Top = 162
        Width = 98
        Height = 21
        Hint = 'Support virtual host directories off the HTML root directory'
        Caption = 'Virtual Hosts'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
        OnClick = VirtualHostsCheckBoxClick
      end
      object IndexFileEdit: TEdit
        Left = 98
        Top = 72
        Width = 180
        Height = 23
        Hint = 
          'List of filenames that will be automatically sent to client (e.g' +
          '. index.html)'
        TabOrder = 2
      end
      object AuthTypesEdit: TEdit
        Left = 98
        Top = 102
        Width = 180
        Height = 23
        Hint = 'Comma-separated list of default authentication types allowed'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object WebHandlersButton: TButton
        Left = 150
        Top = 161
        Width = 128
        Height = 23
        Caption = 'Content Handlers'
        TabOrder = 6
        OnClick = WebHandlersButtonClick
      end
    end
    object CGITabSheet: TTabSheet
      Caption = 'CGI'
      ImageIndex = 4
      object CGIDirLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'SubDirectory'
      end
      object CGIExtLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'File Extensions'
      end
      object CGIMaxInactivityLabel: TLabel
        Left = 8
        Top = 132
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Max Inactivity'
      end
      object CGIContentLabel: TLabel
        Left = 8
        Top = 102
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'Content-Type'
      end
      object CGIDirEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 23
        Hint = 'CGI sub-directory (off of HTML root)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object CGICheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 263
        Height = 23
        Hint = 'CGI support is enabled when checked'
        Caption = 'Enabled'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
        OnClick = CGICheckBoxClick
      end
      object CGIExtEdit: TEdit
        Left = 98
        Top = 72
        Width = 180
        Height = 23
        Hint = 'File extensions that denote CGI executable files'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object CGIMaxInactivityEdit: TEdit
        Left = 98
        Top = 132
        Width = 45
        Height = 23
        Hint = 
          'Maximum number of seconds of inactivity before disconnect (defau' +
          'lt=120)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object CGIContentEdit: TEdit
        Left = 98
        Top = 102
        Width = 180
        Height = 23
        Hint = 'Default Content-Type for CGI output'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object CGIEnvButton: TButton
        Left = 8
        Top = 165
        Width = 135
        Height = 23
        Caption = 'Environment Vars'
        TabOrder = 5
        OnClick = CGIEnvButtonClick
      end
    end
    object FilesTabSheet: TTabSheet
      Caption = 'Files'
      object FileBaseCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 135
        Height = 23
        Hint = 'Allow browsing and downloading of file areas over the web'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Enabled'
        TabOrder = 0
        OnClick = FileBaseCheckBoxClick
      end
      object FileVPathLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Virtual Path'
      end
      object FileVPathEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 23
        Hint = 'URL path under which file areas appear (e.g. /files/)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object FileIndexScriptLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Index Script'
      end
      object FileIndexScriptEdit: TEdit
        Left = 98
        Top = 72
        Width = 180
        Height = 23
        Hint = 'Script that generates file area listings'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object FileVPathVhostsCheckBox: TCheckBox
        Left = 8
        Top = 102
        Width = 270
        Height = 23
        Hint = 'Also make file areas available on virtual hosts'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Also for Virtual Hosts'
        TabOrder = 3
      end
    end
    object LogTabSheet: TTabSheet
      Caption = 'Log'
      ImageIndex = 1
      object LogBaseLabel: TLabel
        Left = 8
        Top = 172
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'Base Filename'
      end
      object LogFileCheckBox: TCheckBox
        Left = 8
        Top = 37
        Width = 270
        Height = 23
        Hint = 'Save log entries to a file (in your DATA/LOGS directory)'
        Caption = 'Log to Disk'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object DebugRxCheckBox: TCheckBox
        Left = 8
        Top = 62
        Width = 180
        Height = 23
        Hint = 'Log (debug) all received HTTP requests'
        Caption = 'Received Requests'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object DebugTxCheckBox: TCheckBox
        Left = 8
        Top = 87
        Width = 180
        Height = 23
        Hint = 'Log (debug) transmitted HTTP responses'
        Caption = 'Transmitted Responses'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object AccessLogCheckBox: TCheckBox
        Left = 8
        Top = 112
        Width = 180
        Height = 23
        Hint = 'Create HTTP access log files'
        Caption = 'Create Access Log Files'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
        OnClick = AccessLogCheckBoxClick
      end
      object OneHttpLogCheckBox: TCheckBox
        Left = 8
        Top = 142
        Width = 270
        Height = 23
        Hint = 'Write the access log of every virtual host to the same files'
        Caption = 'Single Access Log for All Virtual Hosts'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end
      object LogBaseNameEdit: TEdit
        Left = 98
        Top = 172
        Width = 180
        Height = 21
        Hint = 'Base directory and filename for HTTP access log files'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
      end
      object CustomLogFmtLabel: TLabel
        Left = 8
        Top = 202
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Custom Format'
      end
      object CustomLogFmtEdit: TEdit
        Left = 98
        Top = 202
        Width = 180
        Height = 23
        Hint = 'Format of access log lines (blank for Combined Log Format)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 7
      end
      object MaxClientsErrorCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 180
        Height = 23
        Hint = 
          'Log an error when a connection is refused because Max Clients wa' +
          's reached'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Log Error When Full'
        TabOrder = 0
      end
    end
    object SoundTabSheet: TTabSheet
      Caption = 'Sound'
      ImageIndex = 2
      object ConfigureSoundButton: TButton
        Left = 9
        Top = 9
        Width = 297
        Height = 29
        Caption = 'Configure Common Server Event Sounds'
        TabOrder = 0
        OnClick = ConfigureSoundButtonClick
      end
    end
  end
  object OKBtn: TButton
    Left = 23
    Top = 273
    Width = 88
    Height = 29
    Anchors = [akLeft, akBottom]
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 1
    OnClick = OKBtnClick
  end
  object CancelBtn: TButton
    Left = 120
    Top = 273
    Width = 87
    Height = 29
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Cancel'
    ModalResult = 2
    TabOrder = 2
  end
  object ApplyBtn: TButton
    Left = 218
    Top = 273
    Width = 88
    Height = 29
    Anchors = [akLeft, akBottom]
    Cancel = True
    Caption = 'Apply'
    TabOrder = 3
  end
  object OpenDialog: TOpenDialog
    Filter = 'Wave Files|*.wav'
    Options = [ofHideReadOnly, ofNoChangeDir, ofEnableSizing, ofDontAddToRecent]
    Top = 240
  end
end
