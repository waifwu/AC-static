# Notes copied from the ReACT port

These files were copied from the MELTY BLOOD ReACT port on 2026-12-04, as they were in its working tree. They describe **ReACT**, not Act Cadenza: its exe, its addresses, its measurements. They are here because comments in the copied code cite them ("plan §4.2", "PROGRESS-wasm.md"), and as a record of how each part was built there.

- `BROWSER_PORT_PLAN.md`: ReACT's plan.
- `PROGRESS-*.md`, `recompiler-README.md`: ReACT's notes on the recompiler, graphics, sound, the wasm build and the rest.
- `hle_fast.c`: ReACT's hand-written twins of four hot routines of its exe. Not compiled here; the stub is `recompiler/runtime/hle_fast.c`.
- `hle_ddraw.c`: ReACT's DirectDraw 7 and Direct3D 7 layer. Not compiled here: this exe uses Direct3D 9, in `recompiler/runtime/hle_d3d9_device.c`, which was written with this file as its model.
- `mp3_oracle.c`, `check_mp3.sh`, `tests-audio-README.md`: ReACT's test of its lifted MP3 decoder against the game's own code under Wine (they were `recompiler/tests/audio/`). This game's music is Ogg Vorbis; its sound tests are `recompiler/tests/audio/check_dsound.sh` and `recompiler/tools/sound_compare.py`.
- `sound_check.py`: ReACT's check of a sound capture against its game's sound tables. `recompiler/tools/sound_check.py` is the one written for this game.

- `web/`: the parts of ReACT's site that are tied to that game. Its settings page and controls page (`settings.html`, `settings.js`, `controls.html`, `lib/controls-*.js`), the readers and writers of its `app.cfg` and `cfg.cfg` (`lib/gamecfg.js`, `lib/cfgcfg.js`) with their tools and tests, the tools for its archives and disc images (`tools/plist.mjs`, `tools/check-trim.mjs`, `tools/extract.sh`), and its web notes (`README.md`, `PROGRESS.md`). They were moved out of `web/` so that no page of this site can write ReACT-format settings into this game's files. This game's site is `web/`.
- `web_check.sh`: ReACT's comparison of its native and browser builds. This game's is `recompiler/tools/web_check.sh`.

Nothing in this folder is kept in step with the ReACT repository.
