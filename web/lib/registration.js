// The two letters the game's registration check needs from the player.
//
// The game compares comap.dat with a key it builds from the first letter of the Windows user
// name, the first letter of the computer name, the processor and the Windows version
// (README.md, "Registration"). A browser knows neither name, so the game page asks for the
// two letters once and keeps them in this browser's localStorage. They are handed to the
// runtime as MBR_USER_NAME and MBR_COMPUTER_NAME and go nowhere else: not into the address,
// not to any server. Only the first character of what is typed is kept.

export const REG_KEY = 'mbac.registration.v1';

const first = (s) => { const t = String(s ?? '').trim(); return t ? [...t][0] : ''; };

/** { user, computer } (one character each), or null when nothing usable is stored. */
export function loadRegistration(storage = globalThis.localStorage) {
  try {
    const r = JSON.parse((storage && storage.getItem(REG_KEY)) || 'null');
    const user = first(r && r.user), computer = first(r && r.computer);
    return user && computer ? { user, computer } : null;
  } catch {
    return null;
  }
}

/** Keep the first character of each; returns what was stored, or null if either is empty. */
export function saveRegistration({ user, computer }, storage = globalThis.localStorage) {
  const r = { user: first(user), computer: first(computer) };
  if (!r.user || !r.computer) return null;
  storage.setItem(REG_KEY, JSON.stringify(r));
  return r;
}

export function forgetRegistration(storage = globalThis.localStorage) { storage.removeItem(REG_KEY); }

/** Runtime variables for a stored registration (none when there is none). */
export const registrationEnv = (r) => (r ? { MBR_USER_NAME: r.user, MBR_COMPUTER_NAME: r.computer } : {});

/** Did the run stop where the game's registration check fails? It then starts reg.exe (WinExec). */
export const isRegistrationStop = (why) => /\bWinExec\b/.test(String(why || ''));
