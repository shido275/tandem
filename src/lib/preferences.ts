import type { InstrumentPreset } from '../types'

export type AccentTheme = 'teal' | 'blue' | 'amber' | 'violet'
export type UiDensity = 'comfortable' | 'compact'
export type Wallpaper = 'studio' | 'graphite' | 'black'
export type ExportRate = 44100 | 48000
export type ExportDepth = 16 | 24
export type MetronomeSound = 'click' | 'wood' | 'beep'
export type TickResolution = 96 | 480 | 960
export type NewTrackPreset = InstrumentPreset

export interface Preferences {
  accent: AccentTheme
  density: UiDensity
  wallpaper: Wallpaper
  showAutomation: boolean
  metronomeLevel: number
  metronomeSound: MetronomeSound
  metronomeAccent: boolean
  metronomePlayback: boolean
  metronomeRecord: boolean
  limiter: boolean
  suspendWhenHidden: boolean
  exportSampleRate: ExportRate
  exportBitDepth: ExportDepth
  autosave: boolean
  autosaveSeconds: number
  nudgeBeats: number
  splitFadeMs: number
  newClipBeats: number
  baseOctave: number
  tickResolution: TickResolution
  defaultTrackColor: string
  defaultPreset: NewTrackPreset
}

const STORAGE_KEY = 'tandem-preferences-v1'

export const trackColorChoices = [
  { value: '#7ea2ff', label: 'Sky' },
  { value: '#68ddc5', label: 'Mint' },
  { value: '#f0b35f', label: 'Amber' },
  { value: '#c49bff', label: 'Violet' },
  { value: '#f0718c', label: 'Rose' },
  { value: '#8fd16a', label: 'Lime' },
  { value: '#5fc7e8', label: 'Cyan' },
  { value: '#b9c2cc', label: 'Slate' },
] as const

export const defaultPreferences: Preferences = {
  accent: 'teal',
  density: 'comfortable',
  wallpaper: 'studio',
  showAutomation: true,
  metronomeLevel: 0.7,
  metronomeSound: 'click',
  metronomeAccent: true,
  metronomePlayback: true,
  metronomeRecord: true,
  limiter: true,
  suspendWhenHidden: false,
  exportSampleRate: 44100,
  exportBitDepth: 16,
  autosave: true,
  autosaveSeconds: 1,
  nudgeBeats: 0.25,
  splitFadeMs: 5,
  newClipBeats: 4,
  baseOctave: 4,
  tickResolution: 960,
  defaultTrackColor: '#7ea2ff',
  defaultPreset: 'keys',
}

const accentValues: AccentTheme[] = ['teal', 'blue', 'amber', 'violet']
const metronomeSounds: MetronomeSound[] = ['click', 'wood', 'beep']
const tickValues: TickResolution[] = [96, 480, 960]
const presets: NewTrackPreset[] = ['drums', 'bass', 'keys', 'lead', 'pad']
const wallpapers: Wallpaper[] = ['studio', 'graphite', 'black']

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function pick<T extends string>(value: unknown, allowed: T[], fallback: T): T {
  return typeof value === 'string' && (allowed as string[]).includes(value) ? (value as T) : fallback
}

function pickNumber(value: unknown, allowed: number[], fallback: number): number {
  return typeof value === 'number' && allowed.includes(value) ? value : fallback
}

function pickBool(value: unknown, fallback: boolean): boolean {
  return typeof value === 'boolean' ? value : fallback
}

export function loadPreferences(): Preferences {
  if (typeof window === 'undefined') return { ...defaultPreferences }
  try {
    const raw = window.localStorage.getItem(STORAGE_KEY)
    if (!raw) return { ...defaultPreferences }
    const stored = JSON.parse(raw) as Partial<Preferences>
    return {
      accent: pick(stored.accent, accentValues, defaultPreferences.accent),
      density: stored.density === 'compact' ? 'compact' : 'comfortable',
      wallpaper: pick(stored.wallpaper, wallpapers, defaultPreferences.wallpaper),
      showAutomation: pickBool(stored.showAutomation, defaultPreferences.showAutomation),
      metronomeLevel: Number.isFinite(stored.metronomeLevel)
        ? clamp(Number(stored.metronomeLevel), 0, 1)
        : defaultPreferences.metronomeLevel,
      metronomeSound: pick(
        stored.metronomeSound,
        metronomeSounds,
        defaultPreferences.metronomeSound,
      ),
      metronomeAccent: pickBool(stored.metronomeAccent, defaultPreferences.metronomeAccent),
      metronomePlayback: pickBool(stored.metronomePlayback, defaultPreferences.metronomePlayback),
      metronomeRecord: pickBool(stored.metronomeRecord, defaultPreferences.metronomeRecord),
      limiter: pickBool(stored.limiter, defaultPreferences.limiter),
      suspendWhenHidden: pickBool(stored.suspendWhenHidden, defaultPreferences.suspendWhenHidden),
      exportSampleRate: stored.exportSampleRate === 48000 ? 48000 : 44100,
      exportBitDepth: stored.exportBitDepth === 24 ? 24 : 16,
      autosave: pickBool(stored.autosave, defaultPreferences.autosave),
      autosaveSeconds: Number.isFinite(stored.autosaveSeconds)
        ? clamp(Number(stored.autosaveSeconds), 0.5, 10)
        : defaultPreferences.autosaveSeconds,
      nudgeBeats: pickNumber(stored.nudgeBeats, [0.25, 0.5, 1], defaultPreferences.nudgeBeats),
      splitFadeMs: Number.isFinite(stored.splitFadeMs)
        ? clamp(Number(stored.splitFadeMs), 0, 100)
        : defaultPreferences.splitFadeMs,
      newClipBeats: pickNumber(stored.newClipBeats, [1, 2, 4, 8], defaultPreferences.newClipBeats),
      baseOctave: pickNumber(stored.baseOctave, [3, 4, 5], defaultPreferences.baseOctave),
      tickResolution: pickNumber(
        stored.tickResolution,
        tickValues,
        defaultPreferences.tickResolution,
      ) as TickResolution,
      defaultTrackColor:
        typeof stored.defaultTrackColor === 'string' &&
        trackColorChoices.some((choice) => choice.value === stored.defaultTrackColor)
          ? stored.defaultTrackColor
          : defaultPreferences.defaultTrackColor,
      defaultPreset: pick(stored.defaultPreset, presets, defaultPreferences.defaultPreset),
    }
  } catch {
    return { ...defaultPreferences }
  }
}

export function savePreferences(preferences: Preferences): void {
  try {
    window.localStorage.setItem(STORAGE_KEY, JSON.stringify(preferences))
  } catch {
    // Preferences are useful, but the workstation must still run without local storage.
  }
}

export const preferenceStorageKey = STORAGE_KEY
