// Settings that belong to this browser port, not to the game: canvas size and scaling,
// sound on or off, master volume, audio latency and the launcher's game speed. They live in
// localStorage, apart from the game's own files, and the game page applies them when it
// starts. URL parameters of the game page win over them; unattended runs (?run=) ignore them.
//
// No page of this site writes them yet: the settings page that did was ReACT's, tied to that
// game's settings files (docs/from-react/web/). Until there is one, the defaults below apply
// and the game page's URL parameters are the way to change them.

export const STORAGE_KEY = 'mbac.settings.v1';
export const GAME_LOCK = 'mbac-game-running';

export const HOST_DEFAULTS = Object.freeze({
  scale: 'fit',      // 'fit' or '1'..'4' (x 640x480)
  scaling: 'sharp',  // SCALINGS: how the 640x480 picture is enlarged
  sound: true,       // MBR_SOUND
  volume: 1,         // master gain 0..1, on top of the game's own BGM / effects volumes
  audioLatency: 25,  // ms the audio device plays behind the game's mix (lib/audio-worklet.js holds it there)
  gameSpeed: 60,     // the launcher's "Game speed (1-1000)" (frames per second)
  screenMode: 'windowed', // the launcher's video mode as chosen here; a copy of app.cfg's value,
                          // from before the HLE had exclusive mode (pageSettings().fullscreen)
});

const SCALES = ['fit', '1', '2', '3', '4'];
/**
 * 'sharp'  sharp bilinear: every game pixel an even block, only block edges mixed. The canvas
 *          then has a drawing buffer in device pixels and the runtime scales into it
 *          (MBR_SMOOTH=2, runtime/gfx_gl.c gfx_present; lib/fullscreen.js sizes the buffer).
 * 'pixels' nearest neighbour by CSS: at a size that is not a whole multiple, some game pixels
 *          are one screen pixel wider than others (uneven 1-pixel strokes in text).
 * 'smooth' bilinear by CSS (the settings' old "smooth": true).
 * 'upscale' sharpened Catmull-Rom by the runtime on a device-pixel buffer, as 'sharp'
 *          (MBR_SMOOTH=3): smooth curves and diagonals, crisp edges; experimental.
 */
export const SCALINGS = ['sharp', 'pixels', 'smooth', 'upscale'];
const clamp = (v, lo, hi, def) => (Number.isFinite(v) ? Math.min(hi, Math.max(lo, v)) : def);

export function normalizeHostSettings(s = {}) {
  const d = HOST_DEFAULTS;
  return {
    scale: SCALES.includes(String(s.scale)) ? String(s.scale) : d.scale,
    scaling: SCALINGS.includes(s.scaling) ? s.scaling : s.smooth === true ? 'smooth' : d.scaling,
    sound: typeof s.sound === 'boolean' ? s.sound : d.sound,
    volume: clamp(Number(s.volume), 0, 1, d.volume),
    audioLatency: Math.round(clamp(Number(s.audioLatency), 10, 500, d.audioLatency)),
    gameSpeed: Math.round(clamp(Number(s.gameSpeed), 1, 1000, d.gameSpeed)),
    screenMode: s.screenMode === 'fullscreen' ? 'fullscreen' : 'windowed',
  };
}

export function loadHostSettings(storage = globalThis.localStorage) {
  try {
    const t = storage && storage.getItem(STORAGE_KEY);
    return normalizeHostSettings(t ? JSON.parse(t) : {});
  } catch {
    return normalizeHostSettings({});
  }
}

export function saveHostSettings(s, storage = globalThis.localStorage) {
  const n = normalizeHostSettings(s);
  storage.setItem(STORAGE_KEY, JSON.stringify(n));
  return n;
}

/**
 * An unattended run: the page was given a run configuration (?run=). With player=1 as well,
 * the test harness asks for the page a player gets, and only collects the results.
 */
export const isUnattended = (params) => !!params.get('run') && params.get('player') !== '1';

/**
 * What the game page uses: stored settings, with its own URL parameters first.
 * env holds the MBR_* variables the settings add (MBR_SMOOTH=2 for the default scaling).
 * Unattended runs keep sharp pixels on a 640x480 buffer unless the URL asks otherwise: their
 * canvas captures are compared with native frames.
 */
export function pageSettings(params, stored = loadHostSettings()) {
  const unattended = isUnattended(params);
  const s = unattended ? { ...HOST_DEFAULTS } : normalizeHostSettings(stored);
  const env = {};
  if (!unattended && !params.get('sound') && !s.sound) env.MBR_SOUND = '0';
  if (!unattended && s.gameSpeed !== HOST_DEFAULTS.gameSpeed) env.MBR_GAME_SPEED = String(s.gameSpeed);
  const scaling = SCALINGS.includes(params.get('scaling')) ? params.get('scaling')
    : params.has('smooth') ? (params.get('smooth') === '1' ? 'smooth' : 'pixels')
    : unattended ? 'pixels' : s.scaling;
  if (scaling === 'sharp') env.MBR_SMOOTH = '2';
  if (scaling === 'upscale') env.MBR_SMOOTH = '3';
  return {
    scale: params.get('scale') || s.scale,
    scaling,
    volume: s.volume,
    audioLatency: Number(params.get('audioLatency')) || s.audioLatency,
    // The player chose full screen in the launcher settings. The game runs its own full-screen
    // mode from app.cfg; lib/fullscreen.js learns of it from the runtime, not from this value.
    fullscreen: s.screenMode === 'fullscreen',
    env,
  };
}

/** The game page holds this lock while the game runs, for any page that must not write the game's files meanwhile. */
export function holdGameLock() {
  if (!globalThis.navigator || !navigator.locks) return;
  navigator.locks.request(GAME_LOCK, { mode: 'shared' }, () => new Promise(() => {})).catch(() => {});
}
