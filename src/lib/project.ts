import type { AutomationPoint, Clip, Project, Track } from '../types'

function normalisePoints(points: AutomationPoint[] | undefined): AutomationPoint[] {
  if (!Array.isArray(points)) return []
  return points
    .filter(
      (point) =>
        point &&
        Number.isFinite(point.beat) &&
        Number.isFinite(point.value) &&
        typeof point.id === 'string',
    )
    .map((point) => ({ ...point }))
    .sort((a, b) => a.beat - b.beat)
}

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function normaliseClip(clip: Clip): Clip {
  const length = Number.isFinite(clip.length) && clip.length > 0 ? clip.length : 1
  const fadeIn = Number.isFinite(clip.fadeIn) ? clamp(clip.fadeIn, 0, length) : 0
  const fadeOut = Number.isFinite(clip.fadeOut) ? clamp(clip.fadeOut, 0, length) : 0
  return {
    ...clip,
    length,
    gain: Number.isFinite(clip.gain) ? clamp(clip.gain, 0, 2) : 1,
    fadeIn,
    fadeOut: Math.min(fadeOut, Math.max(0, length - fadeIn)),
  }
}

function normaliseTrack(track: Track): Track {
  return {
    ...track,
    lowGain: Number.isFinite(track.lowGain) ? track.lowGain : 0,
    midGain: Number.isFinite(track.midGain) ? track.midGain : 0,
    highGain: Number.isFinite(track.highGain) ? track.highGain : 0,
    drive: Number.isFinite(track.drive) ? track.drive : 0,
    compressor: Number.isFinite(track.compressor) ? track.compressor : 0,
    delaySend: Number.isFinite(track.delaySend) ? track.delaySend : 0,
    automation: {
      volume: normalisePoints(track.automation?.volume),
      pan: normalisePoints(track.automation?.pan),
    },
  }
}

export function normaliseProject(project: Project): Project {
  return {
    ...project,
    snap: Number.isFinite(project.snap) ? project.snap : 0.25,
    masterVolume: Number.isFinite(project.masterVolume) ? project.masterVolume : 0.82,
    markers: Array.isArray(project.markers)
      ? project.markers.filter((marker) => marker && Number.isFinite(marker.beat))
      : [],
    tracks: Array.isArray(project.tracks) ? project.tracks.map(normaliseTrack) : [],
    clips: Array.isArray(project.clips) ? project.clips.map(normaliseClip) : [],
  }
}

export function automationValueAt(
  points: AutomationPoint[],
  beat: number,
  fallback: number,
): number {
  if (points.length === 0) return fallback
  if (beat <= points[0].beat) return points[0].value
  if (beat >= points[points.length - 1].beat) return points[points.length - 1].value
  for (let index = 0; index < points.length - 1; index += 1) {
    const a = points[index]
    const b = points[index + 1]
    if (beat >= a.beat && beat <= b.beat) {
      const span = b.beat - a.beat
      if (span <= 0) return b.value
      return a.value + ((beat - a.beat) / span) * (b.value - a.value)
    }
  }
  return fallback
}
