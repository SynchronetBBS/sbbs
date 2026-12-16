                        Digital Distortion Audio Player
                                 Version 1.02
                           Release date: 2026-12-15

                                     by

                                Eric Oulashin
                                AKA Nightfox
                          Sysop of Digital Distortion
                  BBS internet address: digitaldistortionbbs.com
                      Alternate address: digdist.synchro.net
                        Email: eric.oulashin@gmail.com



This file describes Digital Distortion Audio Player.

Contents
========
1. Disclaimer
2. Introduction
3. Requirements
4. Installation & Setup
   - Online program setup
   - Background: Running JavaScript scripts in Synchronet
   - Viewable file type setup
5. Configuration file
   - [GENERAL] settings
   - [library:name] settings
6. Audio libraries
7. Using the door
8. Viewable file types


1. Disclaimer
=============
I cannot guarantee that this script is 100% free of bugs.  However, I have
tested it, and I used it during development, so I have some confidence that
there are no serious issues with it (at least, none that I have seen).


2. Introduction
===============
Digital Distortion Audio Player is a Synchronet door for playing music and
audio files (which requires SyncTerm 2.0+ audio capabilities). It provides a
lightbar interface for browing & selecting audio files. The door also supports
RIP (RIPScrip) for RIP-capable terminals. RIP support can be toggled using the
rip_enable setting in the configuration file.

Users can browse the files in one or more configured library
subdirectories, choose a file, and play it on a SyncTERM 2.0 terminal.
The same script can also be used as a Synchronet viewable file type.
When a user views a supported audio file from a file listing, the
player plays that one file and then returns to the listing.
The door can play MIDI files, tracker modules, and PCM audio files such
as WAV.  If a sysop adds m3u or m3u8 to a format list, the door can also
read those playlist files and play the listed tracks in order.  While a
file is playing, the door shows a hi-fi stereo graphic-equalizer
screen.  ANSI terminals use a CP437 equalizer.  RIP terminals use RIP
graphics when rip_enable is true.  The equalizer screen also shows the
filename, type, size, timestamp, elapsed time, volume, playback status,
and a hotkey help line.

A sysop can place different kinds of audio in different library
subdirectories, such as music files in music/, general audio files in
audio/, and podcasts in podcast/.  Each library is configured in the
door's .ini file.  A user can open a library only when the library ARS
string allows that user and the library contains at least one audio file
the user's terminal can play.  If the user can open only one library, the
main menu shows Show files.  If the user can open two or more libraries,
the main menu shows Show libraries.

If the user's terminal does not support ANSI, Digital Distortion Audio
Player prints a message and exits.  The door detects RIP with
console.term_supports(USER_RIP).  RIP screens are used only when the
terminal supports RIP and rip_enable is true.  If the user's BBS sound
setting is turned off, the door also prints a message and exits.  On
startup, the door queries the terminal for SyncTERM cache support and
for MIDI, tracker-module, and libsndfile PCM playback.  If the terminal
has no SyncTERM cache, or cannot play MIDI, tracker modules, or PCM
audio, the door prints a message and exits.

After the terminal checks, the door checks every configured library for
audio files this terminal can play.  If no configured library has a file
this terminal can play, the door prints a message and exits.  The door
then checks which libraries the user can open.  A library is available
only when the user's ARS allows it and the library has at least one
playable file.  If the user cannot open any library, the door prints a
message and exits.

The main screen shows the terminal's MIDI, Modules, and PCM results as Yes
or No.  "Modules: No" means the terminal said it cannot play tracker
modules in this session.  The file list then leaves out every format the
terminal cannot play.

Filename matching is case-insensitive, so files such as SONG.MID and
Tune.Mod appear in the file list when those extensions are configured.
When a file is played, the door uses the real filename case from disk.
The file list is built with Synchronet's directory() function, which
returns an array of filenames.

SyncTERM can change channel volume while a file is playing.  Digital
Distortion Audio Player uses that capability so the user can raise or
lower the volume during playback.  Playback starts at 50% volume.  The
Up and Down keys change the volume by 10.  PageUp and PageDown change
the volume by 20.  The V key restores that 50% default.  Home restarts
the current file from the beginning.  End goes to the end of the
current file.  Left and Right move back or forward 5 seconds.  If less
than 5 seconds have played, Left goes to the beginning.  If less than
5 seconds remain, Right goes to the end.
MIDI files can be moved without an external tool.  Uncompressed WAV
files can also be moved without an external tool.  Modules and
compressed audio files need the ffmpeg path in [AUDIO_TOOLS].  If that
path is blank, Left and Right cannot move those files except back to
the beginning when less than 5 seconds have played.
SyncTERM does not provide a pause command for audio.  The pause key
therefore silences the current channel and holds the player until the
user resumes playback.

The main menu, library list, file list, and playback screen can open a
scrolling help screen.  That screen shows the door version, author, and
hotkeys.


3. Requirements
===============
- User's terminal must support ANSI (RIP support optional)
- SyncTERM 2.0, or another terminal that implements the SyncTERM audio APCs
  documented in the CTerm manual
- SyncTERM cache support, used to send the selected file to the terminal
- These Synchronet loadable libraries in sbbs/exec/load:
  - sbbsdefs.js
  - key_defs.js
  - cp437_defs.js
  - dd_lightbar_menu.js
  - userdefs.js
  - cterm_lib.js
  - syncterm_cache.js
  - frame.js
  - scrollbar.js
  - file_size.js
  - rip_lib.js, rip_lightbar_menu.js, and rip_scrollbar.js, when RIP
    is enabled


4. Installation & Setup
=======================
Aside from readme.txt and version_history.txt, Digital Distortion Audio
Player is comprised of the following files:

- dd_audio_player.js         The Digital Distortion Audio Player door script

- dd_audio_player_example.ini
                             The example configuration file.  To make
                             changes to your configuration, copy this file
                             to dd_audio_player.ini and edit that file.

- dd_audio_player.ini        The normal configuration file.  Digital
                             Distortion Audio Player loads this file when
                             it exists.

- install-xtrn.ini           An import file that can be used to add Digital
                             Distortion Audio Player to a Synchronet online
                             programs menu

- music/                     The shipped Music library subdirectory.
                             Place the audio files for that library here.

- audio/                     The default library subdirectory used when
                             the configuration file has no [library:]
                             sections.

The door is installed in:

  sbbs/xtrn/dd_audio_player

The configuration files are plain text files, so they can be edited with
any text editor.

Online program setup
--------------------
You can use install-xtrn.ini to easily add the audio player to your external
door library, or you can do so manually.

To add Digital Distortion Audio Player to a Synchronet online programs menu
manually:
1. Run SCFG
2. Choose External Programs, then Online Programs (Doors)
3. Choose a program section and add an entry like this:
     Name                  DD Audio Player
     Internal Code         AUDIOPLAY
     Start-up Directory    ../xtrn/dd_audio_player
     Command Line          ?dd_audio_player.js
     Access Requirements   ANSI


Background: Running JavaScript scripts in Synchronet
----------------------------------------------------
The command line to run this script would be as follows (if the script is in
your sbbs/xtrn/dd_audio_player directory):
?../xtrn/dd_audio_player/dd_audio_player.js

If the start-up directory is already set to
../xtrn/dd_audio_player, the command line can be:
?dd_audio_player.js

In a Baja script, you can use the 'exec' command to run a JavaScript script,
as in the following example:
exec "?../xtrn/dd_audio_player/dd_audio_player.js"

In a JavaScript script, you can use the bbs.exec() function to run a
JavaScript script, as in the following example:
bbs.exec("?../xtrn/dd_audio_player/dd_audio_player.js");

Viewable file type setup
------------------------
Digital Distortion Audio Player can play a supported audio file from a
Synchronet file listing.  This uses Synchronet's Viewable File Types
feature.  Documentation for that feature is at:
https://wiki.synchro.net/config:file_options#viewable_file_types

The supported audio extensions are:
- MIDI: MID, MIDI, RMI, KAR
- Tracker modules: MOD, S3M, XM, IT, MTM, 669
- PCM audio: WAV, MP3, OGG, OGA, FLAC, AIFF, AIF, AU, VOC

In SCFG, choose File Options, then Viewable Files, and add an entry like
this:
     File Extensions       MID,MIDI,RMI,KAR,MOD,S3M,XM,IT,MTM,669,WAV,MP3,OGG,OGA,FLAC,AIFF,AIF,AU,VOC
     Command Line          ?../xtrn/DigDist/dd_audio_player/dd_audio_player.js %f
     Access Requirements

Use %f so Synchronet quotes the file path.  Adjust the command line if
the script is installed in a different directory.  The extensions should
match the formats this player supports.  When a user views one of those
files, the player plays that one file and then returns to the file
listing.  Q or ESC leaves the playback screen.

The same entry can be added to sbbs/ctrl/file.ini:
[viewer:N]
	extension=MID,MIDI,RMI,KAR,MOD,S3M,XM,IT,MTM,669,WAV,MP3,OGG,OGA,FLAC,AIFF,AIF,AU,VOC
	cmd=?../xtrn/DigDist/dd_audio_player/dd_audio_player.js %f
	ars=
	ex_mode=0xb

Replace N with the next unused viewer number.  On this BBS, that entry
is already present as [viewer:21] in sbbs/ctrl/file.ini.  If a catch-all
viewer such as * is already configured, place this audio entry above it.
Synchronet uses only the first matching viewable file type.  After
changing file.ini, recycle the BBS or reload the file configuration so
the new viewable type is used.

M3U and M3U8 playlists are left out of this viewable-file list, because
the shipped audio_formats list does not include them.  If a sysop adds
those playlist extensions to audio_formats and to the viewable file
types, the player can also open a playlist from a file listing.


5. Configuration file
=====================
Digital Distortion Audio Player reads a plain-text configuration file.
Each setting uses the format setting=value.  Comments start with a
semicolon.  Main settings belong in a [GENERAL] section.  Paths to
executables used for audio navigation belong in an [AUDIO_TOOLS]
section.  Each audio library is configured in its own [library:name]
section, similar to the editor: sections in sbbs/ctrl/xtrn.ini.

The normal configuration filename is dd_audio_player.ini.  Digital
Distortion Audio Player looks for that file in this order:
1. sbbs/mods
2. sbbs/ctrl
3. The same directory as dd_audio_player.js

If dd_audio_player.ini is not found, Digital Distortion Audio Player loads
dd_audio_player_example.ini from the Digital Distortion Audio Player
directory instead.  If neither file can be read, Digital Distortion Audio
Player uses its built-in default format list, rip_enable true, blank
audio tool paths, and a default audio library named audio.  If a
configuration file is read but audio_formats is missing, that same
default list is used.  If rip_enable is missing, RIP screens stay
enabled for RIP terminals.  If the [AUDIO_TOOLS] section or an
executable path is missing or blank, the door disables any support that
needs that executable.  If the file has no [library:] sections, the
door uses that same default audio library.

The setting name is read without regard to case.  If the configuration
file has no [GENERAL] section, the door reads audio_formats and
rip_enable from the unnamed root section of the file.

[GENERAL] settings
------------------
audio_formats
    A comma-separated list of filename extensions to support.  Matching is
    case-insensitive, so mid matches both .mid and .MID.  Spaces around
    each extension are ignored, and a leading dot is allowed.  For
    example, mid,mod,wav supports MIDI files, .mod files, and WAV files.

    If audio_formats is missing, the door also accepts filetypes in the
    [GENERAL] section as the same global format list.

    The file list shows a file only when its extension is in the active
    format list, the door recognizes that extension, and the user's
    terminal can play that format.  An extension the door does not
    recognize is ignored.  If the active format list is empty, the file
    list is empty.

    A library can override this list with its own filetypes setting.

    When the player is started as a viewable file type, it uses this
    global audio_formats list.  Library filetypes are used only while
    browsing a door library.

    The shipped configuration, and the built-in default list, include only
    formats SyncTERM can play:
    - MIDI: mid, midi, rmi, kar
    - Tracker modules: mod, s3m, xm, it, mtm, 669
    - PCM audio: wav, mp3, ogg, oga, flac, aiff, aif, au, voc

    MIDI files require terminal MIDI playback.  Tracker modules require
    terminal module playback.  PCM audio files require terminal libsndfile
    playback.  SyncTERM does not play M3U playlists.  The door can parse
    m3u and m3u8 files and play the listed tracks, but those playlist
    extensions are not in the shipped audio_formats list.

rip_enable
    A boolean setting that controls RIP/RIPScrip support.  Use true or
    false.  Matching is case-insensitive.  The door also accepts yes,
    no, 1, 0, on, and off.  An unrecognized value uses true.

    When rip_enable is true and the user's terminal supports RIP, the
    door uses RIP graphics, RIPLightbarMenu, and a RIP scrollbar.  When
    rip_enable is false, the door uses the ANSI/CP437 screens even if
    the terminal supports RIP.  The shipped configuration sets
    rip_enable=true.

[AUDIO_TOOLS] settings
----------------------
These settings name the executables used when the user moves backward or
forward in a playing file.  The door runs only the paths written in this
section.  It does not search the system for ffmpeg or ffprobe.

If a path is blank, or the named file does not exist, the door disables
any support that needs that executable.  Home can still restart the
current file.  MIDI files can still be moved with the door's own MIDI
support.  Uncompressed WAV files can still be moved by slicing the WAV
data.  Modules and compressed audio files cannot be moved to a new
position unless ffmpeg is configured.

ffmpeg
    The full path to the ffmpeg executable.  The door uses ffmpeg to
    write a WAV file that starts at the requested position when the
    current file is a tracker module or a compressed audio file such as
    MP3, OGG, or FLAC.  The shipped configuration sets
    ffmpeg=/usr/bin/ffmpeg.  Set this to the path used on your system.
    Leave it blank to disable module and compressed-audio seeking.

ffprobe
    The full path to the ffprobe executable.  The door uses ffprobe to
    read the duration of tracker modules and compressed audio files.
    That duration is used when Right would move past the end of the
    file.  The shipped configuration sets ffprobe=/usr/bin/ffprobe.
    Set this to the path used on your system.  Leave it blank to
    disable duration checks that need ffprobe.  MIDI duration is read
    from the MIDI file, and WAV duration is read from the WAV header,
    so those checks still work when ffprobe is blank.

[library:name] settings
-----------------------
Each library section names one subdirectory of this door.  The text after
library: is the subdirectory name.  For example, [library:music] uses the
music subdirectory, and [library:podcast] uses the podcast subdirectory.
The door finds each subdirectory without regard to case.

A library name must be a single subdirectory name.  The door skips a
library section whose name is empty, contains "..", or contains a slash,
backslash, or colon.

The shipped configuration files include these libraries:

[library:music]
description=Music
max_num_files=0
sorting=Default
filetypes=mid,midi,rmi,kar,mod,s3m,xm,it,mtm,669,wav,mp3,ogg,oga,flac,aiff,aif,au,voc
ars=

[library:audio]
description=Audio (general)
max_num_files=0
sorting=Default
filetypes=mid,midi,rmi,kar,mod,s3m,xm,it,mtm,669,wav,mp3,ogg,oga,flac,aiff,aif,au,voc
ars=

A sysop can add more libraries, for example:

[library:podcast]
description=Podcasts
max_num_files=50
sorting=Time
filetypes=mp3,ogg
ars=LEVEL 50

description
    The description of the library, such as Music or Podcasts.  The
    library menu and the file-list title show this text.  If description
    is missing, the door uses the subdirectory name.

max_num_files
    The maximum number of files to list in that library.  This value is
    an integer.  0, a missing value, a negative value, or a value that is
    not a number means the door lists every matching file.  After
    sorting, the door keeps only the first max_num_files files.

sorting
    The filename sorting option.  Matching is case-insensitive.
    - Default keeps the directory listing order
    - Alpha or Alphabetical sorts files by filename, without regard to
      case
    - Time sorts files by timestamp, newest first.  Files with the same
      timestamp are then sorted by filename
    If an unrecognized string is specified, the door uses Default.

filetypes
    A comma-separated list of filename extensions for this library.
    Matching is case-insensitive.  This setting overrides the [GENERAL]
    audio_formats list for that library.  If filetypes is missing, the
    library uses the [GENERAL] audio_formats list.  If filetypes is
    present but empty, that library's file list is empty.

ars
    A Synchronet Access Requirements String that controls whether the
    user can open the library.  See
    https://wiki.synchro.net/access:requirements for ARS syntax.
    Digital Distortion Audio Player checks this string with
    bbs.compare_ars().  bbs.compare_ars() returns true for a blank or
    empty ARS string, so a blank ars setting allows every user to open
    that library.

    On startup, the door checks every configured library.  A user can
    open a library only when the ARS string allows that user and the
    library contains at least one audio file the user's terminal can
    play.  If the user cannot open any library, the door prints a
    message and exits.  The door checks the ARS again when the user
    opens a library.  If access is no longer allowed, the door prints a
    message and returns to the previous menu.


6. Audio libraries
==================
Place files in the library subdirectories named by the configuration
file.  The shipped configuration uses:

  sbbs/xtrn/dd_audio_player/music
  sbbs/xtrn/dd_audio_player/audio

If the configuration file has no [library:] sections, the door uses:

  sbbs/xtrn/dd_audio_player/audio

The door finds each library folder without regard to case.  If a
configured library folder does not exist, that library has no playable
files.  On startup, if no configured library has a file this terminal
can play, the door prints a message and exits.  A library with no
playable files is left out of the libraries the user can open.  The file
browser lists only the files allowed by that library's filetypes or the
[GENERAL] audio_formats list, and by the terminal's playback support.
The list then uses that library's sorting and max_num_files settings.

An M3U or M3U8 playlist is a text file of filenames, one per line.  Lines
that start with # are comments.  Blank lines are ignored.  Playlist
entries should be files in the same library folder, or a relative path
under that folder.  The door skips web addresses, paths that contain
"..", nested playlists, and entries whose extensions are not configured
or cannot be played by the terminal.  Playlist names are matched
case-insensitively, then played with the real filename case.  The door
plays each remaining entry in order.  While a playlist is playing, the
equalizer screen also shows the playlist name and the current track
number.

An audio file must not be empty and must be no larger than 16 MB.  The door
sends the file to the SyncTERM cache before playback.  If the cache upload
fails, or the terminal does not start the file, Digital Distortion Audio
Player shows an error and returns to the file list.

The music folder currently includes these files:
- demo.m3u

demo.m3u is present in the music folder, but the shipped format lists do
not include m3u, so that playlist does not appear in the file list unless
a sysop adds m3u to audio_formats or to the library filetypes list.


7. Using the door
=================
The main menu has four choices:
- Show files, or Show libraries (hotkey S)
- Virtual MIDI Keyboard (hotkey V)
- Help (hotkey H, or ?)
- Quit (hotkey Q)

If the user can open only one library, the first main-menu item is Show
files.  That item opens the file list for that one library.  If the user
can open two or more libraries, the first main-menu item is Show
libraries.  That item opens a lightbar list of the libraries the user can
open.  A library appears in that list only when the user's ARS allows it
and the library has at least one file this terminal can play.  Each
library entry shows the library description across the full width of the
menu.  Enter opens the highlighted library.  Q or ESC returns to the main
menu.

ESC also leaves the main menu.  ? on the main menu opens the same scrolling
help screen as Help.  That screen shows the door version, author, and
hotkeys.  Use Up, Down, PgUp, PgDn, Home, and End to scroll, then Q,
Enter, or ESC to close it.

Virtual MIDI Keyboard draws a horizontal piano that fits the terminal.
ANSI terminals use CP437 keys.  RIP terminals use RIP piano keys.  Each
key is labeled with the keyboard key that plays it.  White keys start
with A S D F G H J, and black keys start with W E T Y U.  The MIDI sound
starts as Acoustic Grand Piano.  = switches to General MIDI channel 10,
the drum channel, and back.  On the drum channel the same keys play the
drum kit, the key labels are short drum names, and Home returns to the
bass drum.  / opens a lightbar list of General MIDI sounds.  Enter
selects the highlighted sound, and ESC cancels.  [ and ] still select
the previous or next sound without the list.  That sound is what plays
after switching back from the drum channel.  Left and Right shift the
piano by one octave, and Home returns it to C4 while an instrument is
selected.  Up and Down change the volume by 10.  PageUp and
PageDown change the volume by 20.  V restores the default volume of 50%.
Q or ESC returns to the main menu.  A played key is drawn in a different
color until the note ends: yellow for a white key, and red for a black
key.  The note is sent to SyncTERM as a short MIDI file on the music
channel, using the selected sound or the drum kit.

The main screen also shows the door version, the sysop name, the BBS name,
and whether the terminal reported MIDI, module, and PCM support.  If the
user can open one library, the main screen shows that library's
description and subdirectory name.  If the user can open more than one
library, the main screen shows the number of libraries.

When the terminal supports RIP and rip_enable is true, the main screen
uses stylish RIP bars at the top and bottom instead of the CP437/ANSI
border lines.  The title "DD Audio Player" is drawn in the Complex RIP
font, at a size that fits the screen.  The main menu, library list, and
file list use RIPLightbarMenu.  If a RIP list has more items than fit,
the menu shows a RIP scrollbar.  The RIP help screen also uses a RIP
scrollbar when the help text does not fit.  If rip_enable is false, a
RIP terminal uses the same ANSI/CP437 screens as other ANSI terminals.

The file list is a lightbar list of the files in the selected library
that are configured and that this terminal can play.  The file-list title
shows the library description.  Each list entry shows the filename, type,
and size.  Enter plays the highlighted file.  If the user can open only
one library, Q or ESC returns to the main menu.  If the user can open two
or more libraries, Q or ESC returns to the library list.  If a library
that the user can still open later has no playable files, the door says
that no playable audio files were found in this library.  It also shows
the formats the terminal can play and the configured extensions, then
returns to the previous menu.  That screen does not show the library
folder name or the directory that was searched.

While a file is playing:
- The equalizer screen shows the filename, type, size, timestamp,
  elapsed time, volume, playback status, and a hotkey help line
- When the terminal supports RIP and rip_enable is true, the playback
  screen uses RIP graphics.  The door redraws only the equalizer bars,
  VU meters, time, and volume fields that changed, so the RIP updates
  stay small and fast
- The timestamp is shown under the type and size as Timestamp: followed
  by the file time in YYYY-MM-DD HH:mm format
- If a playlist is playing, the equalizer screen also shows the playlist
  name and the current track number
- Up and Down change the SyncTERM playback volume by 10.  The default
  volume is 50, and the volume stays between 0 and 100
- PageUp and PageDown change the volume by 20
- V restores the default volume of 50%
- Home restarts the current file from the beginning
- End goes to the end of the current file
- Left moves back 5 seconds, or to the beginning if less than 5 seconds
  have played
- Right moves forward 5 seconds, or to the end if less than 5 seconds
  remain
- Left and Right can move MIDI files without an external tool.
  Uncompressed WAV files can also be moved without an external tool.
  Modules and compressed audio files need the ffmpeg path in
  [AUDIO_TOOLS].  If that path is blank, those files cannot be moved
  except back to the beginning when less than 5 seconds have played
- Right uses the ffprobe path in [AUDIO_TOOLS] to learn the duration of
  modules and compressed audio files.  If that path is blank, the door
  cannot tell that less than 5 seconds remain in those files
- P pauses or resumes playback by silencing or restoring the channel
- ? opens the scrolling help screen.  Closing that screen returns to the
  equalizer display
- Q or ESC stops playback and returns to the file list, with the same
  file still highlighted
- When a playlist is playing, the next track starts automatically after
  the current one finishes
- When a file or playlist finishes, the playback screen stays up.  The
  status changes to FINISHED, and the help line shows Q/ESC=Back.  The
  door returns to the file list only after the user presses Q or ESC


8. Viewable file types
======================
When Digital Distortion Audio Player is started with a filename on the
command line, it plays that one file instead of opening the door menus.
This is how Synchronet viewable file types start the player.  A user
opens a file listing, chooses View, and selects a supported audio file.
Synchronet then runs the player with that file's path.

The player accepts the same audio formats listed in section 4, as long
as those extensions are also in the global audio_formats list.  Matching
is case-insensitive, so SONG.MID and tune.mp3 both work.  If the file is
missing, is not a supported audio format, or the terminal cannot play
that format, the player shows a message, pauses, and then returns to
the file listing.

Viewer mode uses the same playback screen and hotkeys as the door.
While the file is playing, the user can change volume, pause, seek, and
open help.  When the file finishes, the playback screen stays up until
the user presses Q or ESC.  Q or ESC then returns to the file listing.

Viewer mode uses the global audio_formats list from the configuration
file.  Library filetypes, library ARS, and the door's library
subdirectories are used only by the door menus.  The terminal still
needs ANSI and SyncTERM audio support, the same as the door.  If BBS
sound is turned off, or the terminal cannot play SyncTERM audio, the
player shows the same unsupported-audio message used by the door.

