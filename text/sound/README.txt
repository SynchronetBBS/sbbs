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

All of these take a bare filename in this directory, so @CACHE_AUDIO:
sends exactly the file that a later @SOUND: or @MUSIC: of the same name
will play. @MUSIC: of the file already looping does not restart it; only
its volume is set.

Scripts can do the same with console.play_sound(), play_music(),
cache_sound(), music_volume(), stop_music() and stop_sound(), and the
command shells and external programs section can play a sound or music
upon entering a section (see the *_sound and *_music keys in
ctrl/modopts.ini). Scripts may also give play_sound(), play_music() and
cache_sound() a path to a file elsewhere, such as a door's own directory.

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

Credits
-------
utopia_pirate.ogg (Synchronet UTOPIA background music): "Pirate Game
Tune", composed in 2015 by Tozan (CC0 License or Public Domain),
https://opengameart.org/content/pirate-game-tune

Who hears it
------------
Nothing is sent to a terminal that cannot play it: support is detected
when the user connects. Users can also turn sound off for themselves,
under Terminal settings in the user defaults menu.
