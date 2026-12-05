// The shape of the file set the fixtures stand in for: two folders, archives with a `.p`
// table (lib/pfile.js) and a place in two search orders (lib/ptrim.js). That is the set the
// file-access library was written for (the ReACT port). This game's own manifest
// (lib/manifest.js) is simpler, one folder and every file stored whole, so it does not
// exercise mounts across folders, the table check or trimmed copies; these fixtures still do.
// Names only: sizes and hashes come from the invented content (test-set.js).

export const REACT_DIR = 'ReACT';
export const BASE_DIR = 'MeltyBlood';

/** Mounts and working folder for a fixture set (pass to mountGameFs / the path functions). */
export const FIXTURE_MOUNTS = Object.freeze([
  Object.freeze({ path: 'C:\\ReACT', dir: REACT_DIR }),
  Object.freeze({ path: 'C:\\MeltyBlood', dir: BASE_DIR }),
]);
export const FIXTURE_CWD = 'C:\\ReACT';

const p = (dir, name, flags, lookup) => ({ dir, name, kind: 'p', flags, lookup, hashPolicy: 'advisory' });
export const FIXTURE_MANIFEST = Object.freeze([
  { dir: REACT_DIR, name: 'mbr.exe', kind: 'exe', hashPolicy: 'required' },
  p(REACT_DIR, '00.p', 0, { table: 'main', slot: 3 }),
  p(REACT_DIR, '01.p', 0, { table: 'main', slot: 4 }),
  p(REACT_DIR, '02.p', 0, { table: 'main', slot: 5 }),
  p(REACT_DIR, '03.p', 0, { table: 'main', slot: 6 }),
  p(REACT_DIR, '04.p', 0, { table: 'main', slot: 7 }),
  p(REACT_DIR, '05.p', 0, { table: 'main', slot: 8 }),
  p(REACT_DIR, '06.p', 0, { table: 'main', slot: 9 }),
  p(REACT_DIR, '10.p', 1, { table: 'bgm', slot: 2 }),
  p(REACT_DIR, '00ft.p', 0, { table: 'main', slot: 1 }),
  p(REACT_DIR, '07.p', 0, { table: 'main', slot: 2 }),
  p(BASE_DIR, 'data00.p', 1, { table: 'bgm', slot: 4 }),
  p(BASE_DIR, 'data01.p', 0, { table: 'main', slot: 12 }),
  p(BASE_DIR, 'data02.p', 0, { table: 'main', slot: 11 }),
  p(BASE_DIR, 'data03.p', 0, { table: 'none' }),
  { dir: BASE_DIR, name: 'MBOP.mpg', kind: 'movie', hashPolicy: 'advisory' },
].map((e) => Object.freeze(e)));
