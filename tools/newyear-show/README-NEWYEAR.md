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

## Show contents (checkpoint 2)

- 0-8 s intro card, then eight "best of 2026" slides of 15 s (8-128 s): flying, items, 20 themes, emote wheel, plugins, search and hand-held, Blood Bot, car mode and more. The slides use crops of the real screenshots in `docs/` (set `BLOODED_DOCS` if `gen_images.py` is run from somewhere else).
- 128-139.5 s "GET READY 2027", 140-150 s the 10..1 digits, 150 s HAPPY NEW YEAR, 190 s THANK YOU.
- Sky.shader fireworks: peony, willow, double ring, crackle, palm, heart and tilted-ring bursts, nine ground fountains (M-10, M..M+24, M+42..M+57), "2027" written in the sky at M+2.2..M+10.7, rising sky lanterns after midnight.
- Confetti.shader on a 9 m dome node `confetti` (active M-0.2 to end-1.6): confetti and streamers falling after midnight.
- Node order is hashed by the mod: show, sky, confetti, digit10..digit1, slide1..slide8, year2027, happy, thanks, clocklabel, clock. The mod needs no rebuild for node changes as long as the bundle and timeline are rebuilt together.
