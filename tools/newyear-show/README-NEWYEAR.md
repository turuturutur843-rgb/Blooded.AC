# New Year 2027 show

## Rebuild the bundle (needs Unity 6000.2.9f1 with Android Build Support)

1. Open this folder as a Unity project once (or run batch mode below).
2. `Unity.exe -batchmode -quit -projectPath . -buildTarget Android -executeMethod NewYearBuild.Build -logFile build.log`
3. Look for `NEWYEAR_BUILD_OK` in `build.log`; the bundle is `out/quest-1.bundle`.
4. `python publish_bundle.py` copies it into `server/events/newyear/` and rewrites `quest.json`.

## Regenerate art and music (optional, outputs are already included)

- `python gen_images.py` - cards, countdown digits, clock glyph atlas (uses Georgia/Bahnschrift on Windows, look-alike fonts elsewhere)
- `python gen_music.py` - writes `server/events/newyear/sound.mp3` (needs numpy; ffmpeg for the mp3)

## How the timing works

Show second 150 (`NewYearBuild.Midnight`, `MIDNIGHT` in `gen_music.py`, `NEWYEAR_PRE_SECONDS` in `server/server.py`) is midnight.
When the owner presses Start the server schedules the show so that second lands on real midnight (`NEWYEAR_MIDNIGHT` in `.env`):

- 0 to 30 minutes before the pre-show begins: players get "Starts in N seconds" and the show begins on time.
- Already inside the last 150 seconds: the show joins in progress, still aligned to real midnight.
- Any other time (too early, or after midnight): rehearsal, the whole show runs after 8 seconds with a pretend midnight.

`NEWYEAR_AUTOSTART=1` makes the server press Start by itself 150 seconds before midnight.
