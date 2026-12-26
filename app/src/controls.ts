// Which control does what a console command does. The build fails when a command from docs/commands/ is missing here,
// or when nothing on the page has the name of the control as data-control. hlae: what the app can do without a command.
export const controls = {
  camera: { title: 'Free camera', place: 'studio', does: ['afx_cam on', 'afx_cam off', 'afx_cam'] },
  fov: { title: 'Zoom, field of view', place: 'studio', does: ['afx_cam fov <degrees>'] },
  roll: { title: 'Tilt the camera', place: 'studio', does: ['afx_cam roll <degrees>'] },
  speed: { title: 'Flying speed', place: 'studio', does: ['afx_cam speed <number>'] },
  'add-point': { title: 'Add a point to the camera path', place: 'studio', does: ['afx_path add'] },
  'play-path': { title: 'Play or stop the camera path', place: 'studio', does: ['afx_path play', 'afx_path stop'] },
  timeline: { title: 'Go to a place, see the points of the path', place: 'studio', does: ['afx_path list'], hlae: ['mirv_skip'] },
  'delete-point': { title: 'Delete a point', place: 'studio', does: ['afx_path remove <number>'] },
  'delete-all': { title: 'Delete the camera path', place: 'studio', does: ['afx_path clear'] },
  'save-path': { title: 'Save the camera path to a file', place: 'studio', does: ['afx_path save <file>'] },
  'open-path': { title: 'Open a camera path from a file', place: 'studio', does: ['afx_path load <file>'] },
  hud: { title: 'HUD: full, kill feed or none', place: 'studio', does: ['afx_hud full', 'afx_hud killfeed', 'afx_hud none', 'afx_hud'] },
  record: { title: 'Record what the game shows', place: 'studio', does: ['afx_record start <file> [fps] [h264|prores] [slow]', 'afx_record stop'] },
  'speed-of-clip': { title: 'Slow motion', place: 'match', does: [] },
  version: { title: 'Version of FragFX', place: 'game', does: ['afx_version'] },
} as const satisfies Record<string, { title: string; place: 'match' | 'studio' | 'export' | 'game'; does: readonly string[]; hlae?: readonly string[] }>
