# The browser side

The pages and libraries the browser build runs on. What they do, how they were checked and what is not verified is in the project README, "The browser build" and "Registration". Nothing here contains game data, and the pages upload nothing: your files go from your disk into this browser's private storage for the site's address.

| Path | What |
|---|---|
| `index.html`, `app.js`, `style.css` | The import page: pick the game folder, copy and check the files, storage, backup of the game's own files as a zip |
| `lib/manifest.js` | The eleven files the game needs: sizes, SHA-256 values, how strictly each is checked |
| `lib/import-worker.js`, `lib/import-client.js` | The copy, hashing and checks, in a Worker; the page's side of it |
| `play.html`, `play.js` | The game page: mounts the imported files, loads the build from `build/`, runs it |
| `lib/registration.js` | The two letters the game's registration check needs, kept in this browser |
| `lib/vfs.js`, `lib/paths.js`, `lib/blockcache.js`, `lib/opfs.js`, `lib/zip.js` | File access for the build: Windows paths onto storage, a block cache, the area the game writes to |
| `lib/jspi.js` | Wraps the build's suspending calls for WebAssembly stack switching |
| `lib/audio.js`, `lib/audio-worklet.js` | Sound output |
| `lib/fullscreen.js` | Canvas size, scaling and full screen |
| `lib/settings-store.js` | The page's own settings and their defaults (no page edits them yet) |
| `lib/pfile.js`, `lib/ptrim.js` | ReACT's archive table reader and trimmed storage: unused by this game's manifest, exercised by the tests |
| `tools/serve.mjs` | A static server for the site (port 8662); maps `build/` to `recompiler/out/web/` |
| `tools/check-real.mjs` | Checks a game folder on disk against the manifest |
| `tests/node/` | `node --test web/tests/node`: manifest, paths, registration letters, file access on an in-memory storage |
| `tests/run-browser.mjs`, `tests/browser/` | The import and file access on real browser storage, headless, with invented files |
| `tests/dev-import.html` | Import without a folder picker, for `recompiler/tools/webrun.mjs import` |
| `tests/fullscreen-cdp.mjs` | A test of `lib/fullscreen.js` in Chrome; came with the copy and was not run in this project |

Everything the site keeps in a browser is under names of its own (the storage folder `mbac`, `localStorage` keys starting `mbac.`), so it can share an address with the ReACT port's site without either touching the other's files.

The site was copied from the ReACT port. Its settings and controls pages, which belong to that game's settings files, and its notes are in `docs/from-react/web/`.
