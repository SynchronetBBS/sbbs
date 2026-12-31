object TelnetCfgDlg: TTelnetCfgDlg
  Left = 1133
  Top = 475
  BorderStyle = bsDialog
  Caption = 'Terminal Server Configuration'
  ClientHeight = 305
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
  object PageControl: TPageControl
    Left = 3
    Top = 3
    Width = 321
    Height = 250
    ActivePage = SshTabSheet
    TabIndex = 3
    TabOrder = 0
    object GeneralTabSheet: TTabSheet
      Caption = 'General'
      object FirstNodeLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 23
        AutoSize = False
        Caption = 'First Node'
      end
      object LastNodeLabel: TLabel
        Left = 8
        Top = 72
        Width = 85
        Height = 23
        AutoSize = False
        Caption = 'Last Node'
      end
      object MaxConConLabel: TLabel
        Left = 8
        Top = 102
        Width = 85
        Height = 23
        AutoSize = False
        Caption = 'Max Con-Conn'
      end
      object AutoStartCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 135
        Height = 23
        Hint = 'Automatically start Terminal server'
        Caption = 'Auto Startup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object FirstNodeEdit: TEdit
        Left = 98
        Top = 42
        Width = 45
        Height = 23
        Hint = 'First node number available for Terminal logins'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object XtrnMinCheckBox: TCheckBox
        Left = 161
        Top = 42
        Width = 145
        Height = 23
        Hint = 'External programs run in a minimized window'
        Caption = 'Minimize Externals'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
      end
      object LastNodeEdit: TEdit
        Left = 98
        Top = 72
        Width = 45
        Height = 23
        Hint = 'Last node number available for Terminal logins'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object HostnameCheckBox: TCheckBox
        Left = 161
        Top = 12
        Width = 145
        Height = 23
        Hint = 'Automatically lookup client'#39's hostname via DNS'
        Caption = 'Hostname Lookup'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object DosSupportCheckBox: TCheckBox
        Left = 161
        Top = 72
        Width = 150
        Height = 23
        Hint = 'Attempt to execute 16-bit DOS progarms (requires NTVDM)'
        Caption = 'DOS Program Support'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 7
      end
      object MaxConConEdit: TEdit
        Left = 98
        Top = 102
        Width = 45
        Height = 23
        Hint = 
          'Maximum unauthenticated Concurrent Connections from same IP (0=u' +
          'nlimited)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object ProxyButton: TButton
        Left = 8
        Top = 131
        Width = 135
        Height = 25
        Hint = 'Configure PROXY protocol support and trusted proxies'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Reverse Proxy...'
        TabOrder = 5
        OnClick = ProxyButtonClick
      end
      object MaxClientsErrorCheckBox: TCheckBox
        Left = 161
        Top = 102
        Width = 145
        Height = 23
        Hint = 
          'Log an error when a connection is refused because all nodes are ' +
          'in use'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Log Error When Full'
        TabOrder = 8
      end
      object LogFileCheckBox: TCheckBox
        Left = 161
        Top = 132
        Width = 145
        Height = 23
        Hint = 'Save log entries to a file (in your DATA/LOGS directory)'
        Caption = 'Log to Disk'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 9
      end
      object TermSizeLabel: TLabel
        Left = 8
        Top = 162
        Width = 150
        Height = 23
        AutoSize = False
        Caption = 'Default Terminal Size'
      end
      object TermWidthEdit: TEdit
        Left = 161
        Top = 162
        Width = 40
        Height = 23
        Hint = 'Terminal width (columns) when the client does not report one'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 10
      end
      object TermSizeByLabel: TLabel
        Left = 201
        Top = 162
        Width = 18
        Height = 23
        AutoSize = False
        Alignment = taCenter
        Caption = 'x'
      end
      object TermHeightEdit: TEdit
        Left = 219
        Top = 162
        Width = 40
        Height = 23
        Hint = 'Terminal height (rows) when the client does not report one'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 11
      end
      object LoginArsLabel: TLabel
        Left = 8
        Top = 192
        Width = 150
        Height = 23
        AutoSize = False
        Caption = 'Login Requirements'
      end
      object LoginArsEdit: TEdit
        Left = 161
        Top = 192
        Width = 145
        Height = 23
        Hint = 'Access requirements a user must meet to log in to this server'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 12
      end
    end
    object TelnetTabSheet: TTabSheet
      Caption = 'Telnet'
      ImageIndex = 1
      object InterfaceLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object TelnetPortLabel: TLabel
        Left = 8
        Top = 12
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Listening Port'
      end
      object CmdLogCheckBox: TCheckBox
        Left = 8
        Top = 96
        Width = 195
        Height = 24
        Hint = 'Log (debug) all transmitted and received Telnet commands'
        Caption = 'Log Telnet Commands'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object TelnetInterfaceEdit: TEdit
        Left = 98
        Top = 42
        Width = 180
        Height = 23
        Hint = 
          'Comma-separated list of IP addresses to accept incoming connecti' +
          'ons'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
        OnChange = PetsciiStatusUpdate
      end
      object TelnetPortEdit: TEdit
        Left = 98
        Top = 12
        Width = 45
        Height = 23
        Hint = 'TCP port for incoming connections (default=23)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object TelnetGaCheckBox: TCheckBox
        Left = 8
        Top = 70
        Width = 195
        Height = 24
        Hint = 
          'Send periodic Telnet GA commands to help detect dropped connecti' +
          'ons'
        Caption = 'Send Telnet Go-Aheads'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object AutoLogonCheckBox: TCheckBox
        Left = 8
        Top = 122
        Width = 135
        Height = 21
        Hint = 'Allow V-exempt users to auto-logon based on their IP address'
        Caption = 'AutoLogon via IP'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object TelnetUsernameCheckBox: TCheckBox
        Left = 160
        Top = 122
        Width = 146
        Height = 21
        Hint = 
          'Ask Telnet clients for a user name and enter it at the login pro' +
          'mpt'
        Caption = 'Request Username'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end



      object PetsciiGroupBox: TGroupBox
        Left = 8
        Top = 148
        Width = 298
        Height = 68
        Caption = 'PETSCII Ports'
        TabOrder = 6
        object PetPortLabel: TLabel
          Left = 10
          Top = 24
          Width = 65
          Height = 21
          AutoSize = False
          Caption = '40 Columns'
        end

        object Pet40PortEdit: TEdit
          Left = 84
          Top = 20
          Width = 50
          Height = 23
          Hint = 
            'TCP port of 40-column Commodore (PETSCII) connections, 0=disable' +
            'd (also add the port to Interfaces, e.g. 1.2.3.4:64)'
          ParentShowHint = False
          ShowHint = True
          TabOrder = 0
          OnChange = PetsciiStatusUpdate
        end

        object Pet80PortLabel: TLabel
          Left = 160
          Top = 24
          Width = 65
          Height = 21
          AutoSize = False
          Caption = '80 Columns'
        end

        object Pet80PortEdit: TEdit
          Left = 234
          Top = 20
          Width = 50
          Height = 23
          Hint = 
            'TCP port of 80-column Commodore (PETSCII) connections, 0=disable' +
            'd (also add the port to Interfaces, e.g. 1.2.3.4:128)'
          ParentShowHint = False
          ShowHint = True
          TabOrder = 1
          OnChange = PetsciiStatusUpdate
        end
        object PetsciiStatusLabel: TLabel
          Left = 10
          Top = 46
          Width = 280
          Height = 17
          AutoSize = False
          Caption = ''
          Hint = 
            'A PETSCII connection is recognized by the port it arrives on: add ' +
            'each port to the Telnet Interfaces (IPs), e.g. 1.2.3.4:64'
          ParentShowHint = False
          ShowHint = True
        end
      end
    end
    object RLoginTabSheet: TTabSheet
      Caption = 'RLogin'
      ImageIndex = 3
      object RLoginPortLabel: TLabel
        Left = 8
        Top = 12
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Listening Port'
      end
      object RLoginInterfaceLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object RLoginPortEdit: TEdit
        Left = 98
        Top = 12
        Width = 45
        Height = 23
        Hint = 'TCP port for incoming connections (default=513)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object RLoginInterfaceEdit: TEdit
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
        OnChange = PetsciiStatusUpdate
      end
      object RLoginEnabledCheckBox: TCheckBox
        Left = 212
        Top = 12
        Width = 85
        Height = 19
        Hint = 'Enable the RLogin port'
        Caption = 'Enabled'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
        OnClick = RLoginEnabledCheckBoxClick
      end
      object RLoginIPallowButton: TButton
        Left = 8
        Top = 72
        Width = 270
        Height = 24
        Hint = 
          'IP addresses of trusted hosts to allow unauthenticed RLogins fro' +
          'm'
        Caption = 'Allow Unauthenticated Logins from these IPs'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
        OnClick = RLoginIPallowButtonClick
      end
    end
    object SshTabSheet: TTabSheet
      Caption = 'SSH'
      ImageIndex = 4
      object SshPortLabel: TLabel
        Left = 8
        Top = 12
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Listening Port'
      end
      object SshInterfaceLabel: TLabel
        Left = 8
        Top = 42
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Interfaces (IPs)'
      end
      object SshConnectTimeoutLabel: TLabel
        Left = 8
        Top = 72
        Width = 90
        Height = 24
        AutoSize = False
        Caption = 'Conn Timeout'
      end
      object SshPortEdit: TEdit
        Left = 98
        Top = 12
        Width = 45
        Height = 23
        Hint = 'TCP port for incoming connections (default=22)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object SshLegacySha1CheckBox: TCheckBox
        Left = 149
        Top = 12
        Width = 94
        Height = 19
        Hint = 'Allow SHA-1 key exchange, host signatures, HMAC and LF-only identification lines'
        Caption = 'Legacy SHA-1'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 10
      end
      object SshEnabledCheckBox: TCheckBox
        Left = 245
        Top = 12
        Width = 66
        Height = 19
        Hint = 'Enable the Secure Shell (SSH) port'
        Caption = 'Enabled'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
        OnClick = SshEnabledCheckBoxClick
      end
      object SshInterfaceEdit: TEdit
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
        OnChange = PetsciiStatusUpdate
      end
      object SshConnTimeoutEdit: TEdit
        Left = 98
        Top = 72
        Width = 45
        Height = 23
        Hint = 'SSH Connection Timeout'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object SshAnyAuthCheckBox: TCheckBox
        Left = 171
        Top = 72
        Width = 135
        Height = 23
        Hint = 
          'Accept any SSH user credentials and log in through the terminal ' +
          '(no SFTP); otherwise require a valid key or user name'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Any Authentication'
        TabOrder = 4
      end
      object SshErrorLevelLabel: TLabel
        Left = 8
        Top = 102
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Error Log Level'
      end
      object SshErrorLevelComboBox: TComboBox
        Left = 98
        Top = 102
        Width = 100
        Height = 23
        Style = csDropDownList
        ItemHeight = 15
        Hint = 'Maximum severity for SSH diagnostics. DeuceSSH CRITICAL entries always log at Error.'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
        Items.Strings = (
          'Emergency'
          'Alert'
          'Critical'
          'Error'
          'Warning'
          'Notice'
          'Normal'
          'Debug')
      end
      object SshHmacCheckBox: TCheckBox
        Left = 205
        Top = 103
        Width = 102
        Height = 21
        Hint = 'Clear to require AES-256-GCM for SSH and SFTP'
        Caption = 'Allow HMAC'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 6
      end
      object SFTPGroupBox: TGroupBox
        Left = 8
        Top = 136
        Width = 298
        Height = 56
        Caption = 'SFTP'
        TabOrder = 7
        object SFTPEnabledCheckBox: TCheckBox
          Left = 10
          Top = 22
          Width = 80
          Height = 21
          Hint = 'Enable SSH File Transfer (SFTP) support'
          Caption = 'Enabled'
          ParentShowHint = False
          ShowHint = True
          TabOrder = 0
          OnClick = SFTPEnabledCheckBoxClick
        end

        object SFTPMaxInactivityLabel: TLabel
          Left = 110
          Top = 24
          Width = 85
          Height = 21
          AutoSize = False
          Caption = 'Max Inactivity'
        end

        object SFTPMaxInactivityEdit: TEdit
          Left = 200
          Top = 20
          Width = 80
          Height = 23
          Hint = 'Maximum SFTP Session Inactivity'
          ParentShowHint = False
          ShowHint = True
          TabOrder = 1
        end
      end
      object SshGroup14CheckBox: TCheckBox
        Left = 8
        Top = 196
        Width = 132
        Height = 19
        Hint = 'Allow group 14 with SHA-256 and, if enabled, SHA-1'
        Caption = 'Allow DH Group 14'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 8
      end
      object SshPqKexOnlyCheckBox: TCheckBox
        Left = 146
        Top = 196
        Width = 162
        Height = 19
        Hint = 'Require ML-KEM/X25519 or sntrup761/X25519 key exchange'
        Caption = 'Require Post-Quantum KEX'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 9
        OnClick = SshEnabledCheckBoxClick
      end
    end
    object LimitsTabSheet: TTabSheet
      Caption = 'Limits'
      object SessionInactivityLabel: TLabel
        Left = 8
        Top = 12
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'Session Inactivity'
      end
      object SessionInactivityEdit: TEdit
        Left = 160
        Top = 12
        Width = 80
        Height = 23
        Hint = 
          'Disconnect a logged-in user whose connection is idle this long (' +
          '0=disabled, H-exempt users excluded)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
      end
      object LoginInactivityLabel: TLabel
        Left = 8
        Top = 42
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'Login Inactivity'
      end
      object LoginInactivityEdit: TEdit
        Left = 160
        Top = 42
        Width = 80
        Height = 23
        Hint = 
          'Disconnect a user terminal (e.g. ANSI) idle this long while logg' +
          'ing in (0=disabled)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object NewUserInactivityLabel: TLabel
        Left = 8
        Top = 72
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'New User Inactivity'
      end
      object NewUserInactivityEdit: TEdit
        Left = 160
        Top = 72
        Width = 80
        Height = 23
        Hint = 
          'Disconnect a new user idle this long while registering (0=disabl' +
          'ed)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
      end
      object DumbTermInactivityLabel: TLabel
        Left = 8
        Top = 102
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'Dumb Terminal Inactivity'
      end
      object DumbTermInactivityEdit: TEdit
        Left = 160
        Top = 102
        Width = 80
        Height = 23
        Hint = 
          'Disconnect a dumb terminal idle this long while logging in (0=di' +
          'sabled)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
      end
      object MaxConConFilterLabel: TLabel
        Left = 8
        Top = 132
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'Con-Conn Filter Threshold'
      end
      object MaxConConFilterEdit: TEdit
        Left = 160
        Top = 132
        Width = 45
        Height = 23
        Hint = 
          'Times an IP address may reach the Max Con-Conn limit before bein' +
          'g added to the IP filter (0=disabled)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
        OnChange = MaxConConFilterEditChange
      end
      object MaxConConFilterDurationLabel: TLabel
        Left = 8
        Top = 162
        Width = 150
        Height = 21
        AutoSize = False
        Caption = 'Con-Conn Filter Duration'
      end
      object MaxConConFilterDurationEdit: TEdit
        Left = 160
        Top = 162
        Width = 80
        Height = 23
        Hint = 
          'Lifetime of an automatically-added IP filter entry (0=forever)'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 5
      end
      object MaxConConFilterSilentCheckBox: TCheckBox
        Left = 8
        Top = 192
        Width = 298
        Height = 23
        Hint = 
          'Add abusers to text/ip-silent.can (dropped without logging) inst' +
          'ead of text/ip.can'
        ParentShowHint = False
        ShowHint = True
        Caption = 'Con-Conn Filter Silently (to ip-silent.can)'
        TabOrder = 6
      end
    end
    object EventsTabSheet: TTabSheet
      Caption = 'Events'
      object EventsCheckBox: TCheckBox
        Left = 8
        Top = 12
        Width = 180
        Height = 23
        Hint = 'Run timed events, daily maintenance and QWK network events'
        Caption = 'Enabled'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 0
        OnClick = EventsCheckBoxClick
      end
      object NewDayEventsCheckBox: TCheckBox
        Left = 8
        Top = 42
        Width = 180
        Height = 23
        Hint = 'Run daily maintenance and the system daily event soon after midnight'
        Caption = 'New Day Events'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 1
      end
      object EventLogLevelLabel: TLabel
        Left = 8
        Top = 102
        Width = 90
        Height = 21
        AutoSize = False
        Caption = 'Log Level'
      end
      object EventLogLevelComboBox: TComboBox
        Left = 98
        Top = 102
        Width = 100
        Height = 23
        Style = csDropDownList
        ItemHeight = 15
        Hint = 'Most verbose severity of event messages to log'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 3
        Items.Strings = (
          'Emergency'
          'Alert'
          'Critical'
          'Error'
          'Warning'
          'Notice'
          'Normal'
          'Debug')
      end
      object EventsLogFileCheckBox: TCheckBox
        Left = 8
        Top = 132
        Width = 180
        Height = 23
        Hint = 'Also save event log output to events.log (in your DATA directory)'
        Caption = 'Log to Disk'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 4
      end
      object QWKEventsCheckBox: TCheckBox
        Left = 8
        Top = 72
        Width = 180
        Height = 23
        Hint = 'Handle QWK packet events (REP imports, QWK creation) in this instance'
        Caption = 'QWK Packet Events'
        ParentShowHint = False
        ShowHint = True
        TabOrder = 2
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
    Top = 267
    Width = 88
    Height = 29
    Caption = 'OK'
    Default = True
    ModalResult = 1
    TabOrder = 1
    OnClick = OKBtnClick
  end
  object CancelBtn: TButton
    Left = 120
    Top = 267
    Width = 87
    Height = 29
    Cancel = True
    Caption = 'Cancel'
    ModalResult = 2
    TabOrder = 2
  end
  object ApplyBtn: TButton
    Left = 218
    Top = 267
    Width = 88
    Height = 29
    Cancel = True
    Caption = 'Apply'
    TabOrder = 3
    OnClick = OKBtnClick
  end
  object OpenDialog: TOpenDialog
    Filter = 'Wave Files|*.wav'
    Options = [ofHideReadOnly, ofNoChangeDir, ofEnableSizing, ofDontAddToRecent]
    Top = 283
  end
end
