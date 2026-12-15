export type InstrumentPreset = 'drums' | 'bass' | 'keys' | 'lead' | 'pad'
export type TrackKind = 'instrument' | 'audio'
export type SaveStatus = 'loading' | 'saving' | 'saved' | 'error' | 'off'

export type AutomationTarget = 'volume' | 'pan'

export interface AutomationPoint {
  id: string
  beat: number
  value: number
}

export interface Automation {
  volume: AutomationPoint[]
  pan: AutomationPoint[]
}

export interface Marker {
  id: string
  name: string
  beat: number
  color: string
}


export interface Note {
  id: string
  pitch: number
  start: number
  length: number
  velocity: number
}

export interface MidiClip {
  id: string
  trackId: string
  kind: 'midi'
  name: string
  start: number
  length: number
  gain: number
  fadeIn: number
  fadeOut: number
  notes: Note[]
}

export interface AudioClip {
  id: string
  trackId: string
  kind: 'audio'
  name: string
  start: number
  length: number
  offset: number
  gain: number
  fadeIn: number
  fadeOut: number
  bufferKey: string
  peaks: number[]
}

export type Clip = MidiClip | AudioClip

export interface ClipUpdate {
  start?: number
  length?: number
  trackId?: string
  name?: string
  notes?: Note[]
  offset?: number
  gain?: number
  fadeIn?: number
  fadeOut?: number
}

export interface Track {
  id: string
  name: string
  kind: TrackKind
  color: string
  volume: number
  pan: number
  muted: boolean
  soloed: boolean
  armed: boolean
  preset: InstrumentPreset
  lowpass: number
  reverbSend: number
  lowGain: number
  midGain: number
  highGain: number
  drive: number
  compressor: number
  delaySend: number
  automation: Automation
}

export interface Project {
  name: string
  bpm: number
  beatsPerBar: number
  bars: number
  loopStart: number
  loopEnd: number
  loopEnabled: boolean
  metronome: boolean
  snap: number
  masterVolume: number
  tracks: Track[]
  clips: Clip[]
  markers: Marker[]
}
