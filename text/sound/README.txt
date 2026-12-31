Sound files for the @SOUND:, @MUSIC: and @CACHE_AUDIO: @-codes
--------------------------------------------------------------

Files placed here can be played in the user's terminal from any display
file or text string, e.g.:

    @SOUND:beep.wav@            play once
    @SOUND:beep.wav:50@         play once at 50 percent
    @SOUND:beep.wav:-6dB@       play once at -6 dB
    @MUSIC:theme.ogg@           play looped
    @MUSICVOL:30@               change the looping volume
    @MUSICOFF:500@              stop it, fading out over 500 ms
    @SOUNDOFF@                  stop everything
    @CACHE_AUDIO:theme.ogg@     send it ahead of time, without playing

A bare filename is a file in this directory, or in mods/text/sound when
a file of that name is there. Anything else is a path, as for @TYPE: and
@INCLUDE: (with the same %-specifiers, e.g. %z for the text directory).
@MUSIC: of the file already looping does not restart it; only its volume
is set.

Scripts can do the same with console.play_sound(), play_music(),
cache_sound(), music_volume(), stop_music() and stop_sound(), and the
command shells and external programs section can play a sound or music
upon entering a section (see the *_sound and *_music keys in
ctrl/modopts.ini).

Tunes without a file
--------------------
@PLAY:notes@ plays a tune written out in the @-code itself, as "ANSI
music" (the notation of the BASIC PLAY statement), e.g.:

    @PLAY:MBT140O2L8CDEFG4@

MB plays it in the background; without it, output waits for the tune to
end. The code can't contain spaces and is limited to 126 characters; a
longer tune can be split between codes, or played by a script with
console.play_notes() (up to 1022 characters, spaces allowed). This needs
a CTerm-based terminal (e.g. SyncTERM), but not libsndfile. Other
terminals get a bell (beep) instead, and a user who has turned sound off
gets neither. The HappyBirthday text string uses it.

Lightbar sounds
---------------
lightbar_move.wav clicks when a lightbar's highlight moves (quieter when
the mouse pointer moved it) and lightbar_choose.wav sounds when an item
is chosen with Enter, a mouse click or its own key. They are played by
the LightbarMoveSound, LightbarHoverSound, LightbarChooseSound (Enter or
a click) and LightbarHotKeySound (an item's key) text strings, which can
name other files or volumes, or be set to "" (in ctrl/text.ini) for
silence.

Formats
-------
The user's terminal decodes these, not the BBS. WAV, VOC, OGG and FLAC
work wherever the terminal has libsndfile; MP3 needs libsndfile 1.1.0 or
later. The format is detected from the file contents, so the extension
does not matter.

Size
----
Each file is sent to the user's terminal, so size is bandwidth. It is
sent once per client machine and cached there, not once per session, so
the cost falls on a user's first visit only.

Two limits in ctrl/main.ini bound what a display file can send:

    max_sound_file_size     default 256K, for @SOUND: and @MUSIC:
    max_cache_file_size     default 4M, for @CACHE_AUDIO:

They differ because @SOUND: and @MUSIC: upload while a display file is
drawing, where a delay is noticeable, and @CACHE_AUDIO: is placed
deliberately where one is not. Put @CACHE_AUDIO: for a large piece of
music somewhere a pause is expected, such as the logon sequence, and the
matching @MUSIC: will start instantly. A file larger than
max_sound_file_size plays only once it has been preloaded this way.

Who hears it
------------
Nothing is sent to a terminal that cannot play it: support is detected
when the user connects. Nor is anything sent to a user who has turned
ANSI off. Users can also turn sound off for themselves, under Terminal
settings in the user defaults menu.
