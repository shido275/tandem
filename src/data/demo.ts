import type { Clip, Note, Project, Track, TrackKind } from '../types'

let noteCounter = 0

function note(pitch: number, start: number, length: number, velocity = 96): Note {
  noteCounter += 1
  return {
    id: `note-${noteCounter}`,
    pitch,
    start,
    length,
    velocity,
  }
}

function midiClip(id: string, trackId: string, name: string, start: number, length: number, notes: Note[]): Clip {
  return { id, trackId, kind: 'midi', name, start, length, gain: 1, fadeIn: 0, fadeOut: 0, notes }
}

function track(
  id: string,
  name: string,
  kind: TrackKind,
  color: string,
  preset: Track['preset'],
  volume: number,
  lowpass: number,
  reverbSend: number,
): Track {
  return {
    id,
    name,
    kind,
    color,
    volume,
    pan: 0,
    muted: false,
    soloed: false,
    armed: false,
    preset,
    lowpass,
    reverbSend,
    lowGain: 0,
    midGain: 0,
    highGain: 0,
    drive: 0,
    compressor: name.includes('Drum') ? 0.28 : 0.1,
    delaySend: name.includes('Lead') ? 0.18 : 0,
    automation: { volume: [], pan: [] },
  }
}

const TRACKS: Track[] = [
  track('trk-drums', 'Drum Machine', 'instrument', '#f0a35f', 'drums', 0.8, 18000, 0.04),
  track('trk-bass', 'Sub Bass', 'instrument', '#68c9a6', 'bass', 0.72, 900, 0.03),
  track('trk-keys', 'Night Keys', 'instrument', '#7ea2ff', 'keys', 0.58, 4200, 0.2),
  track('trk-lead', 'Glass Lead', 'instrument', '#f37996', 'lead', 0.46, 6400, 0.28),
  track('trk-pad', 'Air Pad', 'instrument', '#b18cf2', 'pad', 0.32, 1500, 0.52),
  track('trk-audio', 'Audio 1', 'audio', '#93a0ad', 'keys', 0.8, 18000, 0.08),
]

const clips: Clip[] = []

// Drums: a two-bar groove, copied across the session.
const drumPattern: Note[] = [
  note(36, 0, 0.25, 118),
  note(36, 1.5, 0.25, 92),
  note(36, 2.5, 0.25, 104),
  note(38, 1, 0.25, 112),
  note(38, 3, 0.25, 108),
  note(38, 5, 0.25, 114),
  note(38, 7, 0.25, 110),
  note(39, 3, 0.25, 70),
  note(39, 7, 0.25, 76),
  note(46, 3.5, 0.5, 82),
  note(46, 7.5, 0.5, 88),
]
for (let i = 0; i < 8; i += 1) {
  for (let s = 0; s < 8; s += 0.5) {
    drumPattern.push(note(42, s, 0.12, s % 1 === 0 ? 82 : 54))
  }
}
for (let bar = 0; bar < 4; bar += 1) {
  clips.push(
    midiClip(`clip-drums-${bar}`, 'trk-drums', 'Pocket 01', bar * 8, 8, drumPattern.map((n) => ({ ...n }))),
  )
}

// Chords: Am — F — C — G, two passes.
const chords = [
  { root: 33, notes: [57, 60, 64], name: 'Am' },
  { root: 29, notes: [53, 57, 60], name: 'F' },
  { root: 36, notes: [60, 64, 67], name: 'C' },
  { root: 31, notes: [55, 59, 62], name: 'G' },
]

for (let cycle = 0; cycle < 2; cycle += 1) {
  chords.forEach((chord, index) => {
    const start = (cycle * 4 + index) * 4
    const keyNotes = chord.notes.map((pitch) => note(pitch, 0, 3.65, 72))
    keyNotes.push(note(chord.notes[0] + 12, 0, 3.65, 60))
    clips.push(
      midiClip(`clip-keys-${cycle}-${index}`, 'trk-keys', `${chord.name} keys`, start, 4, keyNotes),
    )

    const bassNotes: Note[] = []
    const pattern = [0, 0, 12, 0, 7, 0, 12, 0]
    pattern.forEach((interval, step) => {
      bassNotes.push(note(chord.root + interval, step * 0.5, 0.36, step % 2 === 0 ? 112 : 86))
    })
    clips.push(
      midiClip(`clip-bass-${cycle}-${index}`, 'trk-bass', `${chord.name} bass`, start, 4, bassNotes),
    )

    const padNotes = [
      note(chord.notes[0] - 12, 0, 3.9, 58),
      note(chord.notes[1] - 12, 0, 3.9, 48),
      note(chord.notes[2], 0, 3.9, 42),
    ]
    clips.push(
      midiClip(`clip-pad-${cycle}-${index}`, 'trk-pad', `${chord.name} air`, start, 4, padNotes),
    )
  })
}

// Lead motif: sparse, glassy, A minor pentatonic.
const melody: Array<[number, number, number, number]> = [
  [69, 0, 0.5, 98],
  [72, 0.75, 0.25, 82],
  [76, 1.5, 0.9, 104],
  [74, 3, 0.5, 90],
  [72, 3.5, 0.5, 82],
  [69, 4.5, 0.5, 92],
  [72, 5.25, 0.25, 78],
  [76, 5.75, 1.25, 100],
  [79, 7.5, 0.35, 78],
]
for (let bar = 0; bar < 4; bar += 1) {
  clips.push(
    midiClip(
      `clip-lead-${bar}`,
      'trk-lead',
      bar % 2 === 0 ? 'Window motif' : 'Window motif B',
      bar * 8,
      8,
      melody.map(([pitch, start, length, velocity], index) =>
        note(pitch + (bar === 2 && index > 4 ? 2 : 0), start, length, velocity),
      ),
    ),
  )
}

export const demoProject: Project = {
  name: 'Night Transit',
  bpm: 112,
  beatsPerBar: 4,
  bars: 8,
  loopStart: 0,
  loopEnd: 32,
  loopEnabled: true,
  metronome: false,
  snap: 0.25,
  masterVolume: 0.82,
  tracks: TRACKS,
  clips,
  markers: [
    { id: 'marker-1', name: 'Intro', beat: 0, color: '#68c9a6' },
    { id: 'marker-2', name: 'Groove', beat: 8, color: '#7ea2ff' },
    { id: 'marker-3', name: 'Lift', beat: 24, color: '#f37996' },
  ],
}
