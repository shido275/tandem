import { useEffect, useRef, useState } from 'react'
import { audioEngine } from './audio/engine'
import { downloadBlob, renderProjectToWav } from './audio/export'
import { demoProject } from './data/demo'
import { uid } from './lib/id'
import { normaliseProject } from './lib/project'
import { loadPreferences, savePreferences } from './lib/preferences'
import {
  clearStoredSession,
  loadStoredSession,
  saveBufferToStore,
  saveProjectToStore,
} from './lib/sessionStore'
import type {
  AudioClip,
  AutomationPoint,
  AutomationTarget,
  Clip,
  ClipUpdate,
  Marker,
  MidiClip,
  Note,
  Project,
  SaveStatus,
  Track,
} from './types'
import { AutomationEditor } from './components/AutomationEditor'
import { Icon } from './components/Icon'
import { Inspector } from './components/Inspector'
import { Mixer } from './components/Mixer'
import { PianoRoll } from './components/PianoRoll'
import { SettingsPanel } from './components/SettingsPanel'
import { ShortcutsOverlay } from './components/ShortcutsOverlay'
import { Timeline, trackColors } from './components/Timeline'
import { Transport } from './components/Transport'

type DockMode = 'mixer' | 'editor' | 'automation' | 'settings'

interface ActiveRecording {
  recorder: MediaRecorder
  stream: MediaStream
  chunks: Blob[]
  startBeat: number
  startedAt: number
  trackId: string
  bpm: number
}

interface ToastMessage {
  id: number
  text: string
}

const cloneProject = (project: Project): Project => JSON.parse(JSON.stringify(project)) as Project

function extractPeaks(buffer: AudioBuffer): number[] {
  const data = buffer.getChannelData(0)
  const buckets = 480
  const block = Math.max(1, Math.floor(data.length / buckets))
  const peaks: number[] = []
  let max = 0.0001
  for (let bucket = 0; bucket < buckets; bucket += 1) {
    let peak = 0
    const start = bucket * block
    for (let index = start; index < Math.min(start + block, data.length); index += 1) {
      peak = Math.max(peak, Math.abs(data[index]))
    }
    max = Math.max(max, peak)
    peaks.push(peak)
  }
  return peaks.map((peak) => peak / max)
}

function trackKindLabel(track: Track): string {
  return track.kind === 'audio' ? 'AUDIO' : track.preset.toUpperCase()
}

export default function App() {
  const [project, setProjectState] = useState<Project>(() =>
    normaliseProject(cloneProject(demoProject)),
  )
  const [selectedTrackId, setSelectedTrackId] = useState('trk-keys')
  const [selectedClipId, setSelectedClipId] = useState<string | null>(null)
  const [editorClipId, setEditorClipId] = useState<string | null>(null)
  const [dockMode, setDockMode] = useState<DockMode>('mixer')
  const [playhead, setPlayhead] = useState(0)
  const [playing, setPlaying] = useState(false)
  const [recording, setRecording] = useState(false)
  const [pxPerBeat, setPxPerBeat] = useState(60)
  const [toast, setToast] = useState<ToastMessage | null>(null)
  const [sessionReady, setSessionReady] = useState(false)
  const [saveStatus, setSaveStatus] = useState<SaveStatus>('loading')
  const [exporting, setExporting] = useState(false)
  const [showShortcuts, setShowShortcuts] = useState(false)
  const [historyInfo, setHistoryInfo] = useState({ canUndo: false, canRedo: false })
  const [preferences, setPreferences] = useState(loadPreferences)

  const appRef = useRef<HTMLDivElement>(null)
  const importRef = useRef<HTMLInputElement>(null)
  const playheadRef = useRef(0)
  const projectRef = useRef(project)
  const recordingRef = useRef<ActiveRecording | null>(null)
  const loopRestartRef = useRef<number | undefined>(undefined)
  const toastTimerRef = useRef<number | undefined>(undefined)
  const takeRef = useRef(0)
  const toastSeqRef = useRef(0)
  const loadStartedRef = useRef(false)
  const undoRef = useRef<Project[]>([])
  const redoRef = useRef<Project[]>([])
  const lastEditRef = useRef<{ key: string; time: number } | null>(null)
  const clipboardRef = useRef<Clip | null>(null)

  projectRef.current = project
  playheadRef.current = playhead

  const notify = (text: string) => {
    toastSeqRef.current += 1
    setToast({ id: toastSeqRef.current, text })
  }

  const updatePreferences = (patch: Partial<typeof preferences>) => {
    setPreferences((previous) => {
      const next = { ...previous, ...patch }
      savePreferences(next)
      return next
    })
  }

  const refreshHistoryInfo = () => {
    setHistoryInfo({
      canUndo: undoRef.current.length > 0,
      canRedo: redoRef.current.length > 0,
    })
  }

  const setProject = (
    updater: Project | ((previous: Project) => Project),
    coalesceKey?: string,
  ) => {
    const previous = projectRef.current
    const next = typeof updater === 'function' ? updater(previous) : updater
    if (next === previous) return
    const now = performance.now()
    const coalesce =
      coalesceKey &&
      lastEditRef.current?.key === coalesceKey &&
      now - lastEditRef.current.time < 700
    if (!coalesce) {
      undoRef.current.push(previous)
      if (undoRef.current.length > 120) undoRef.current.shift()
      redoRef.current = []
    }
    lastEditRef.current = coalesceKey ? { key: coalesceKey, time: now } : null
    projectRef.current = next
    setProjectState(next)
    refreshHistoryInfo()
  }

  const restoreProject = (target: Project) => {
    if (audioEngine.isPlaying) {
      audioEngine.stop()
      setPlaying(false)
    }
    projectRef.current = target
    setProjectState(target)
    lastEditRef.current = null
    if (selectedClipId && !target.clips.some((clip) => clip.id === selectedClipId)) {
      setSelectedClipId(null)
    }
    if (editorClipId && !target.clips.some((clip) => clip.id === editorClipId)) {
      setEditorClipId(null)
    }
    if (!target.tracks.some((track) => track.id === selectedTrackId)) {
      setSelectedTrackId(target.tracks[0]?.id ?? '')
    }
  }

  const undo = () => {
    const previous = undoRef.current.pop()
    if (!previous) return
    redoRef.current.push(projectRef.current)
    restoreProject(previous)
    refreshHistoryInfo()
  }

  const redo = () => {
    const next = redoRef.current.pop()
    if (!next) return
    undoRef.current.push(projectRef.current)
    restoreProject(next)
    refreshHistoryInfo()
  }

  useEffect(() => {
    if (!toast) return
    window.clearTimeout(toastTimerRef.current)
    toastTimerRef.current = window.setTimeout(() => setToast(null), 4200)
    return () => window.clearTimeout(toastTimerRef.current)
  }, [toast])

  useEffect(() => {
    if (loadStartedRef.current) return
    loadStartedRef.current = true
    void (async () => {
      try {
        const stored = await loadStoredSession()
        if (stored.project && Array.isArray(stored.project.tracks)) {
          for (const entry of stored.buffers) {
            try {
              const decoder = new OfflineAudioContext(2, 1, 44100)
              const buffer = await decoder.decodeAudioData(entry.data.slice(0))
              audioEngine.registerBuffer(entry.key, buffer)
            } catch {
              // A damaged buffer should not prevent the rest of the session from loading.
            }
          }
          const loaded = normaliseProject(stored.project)
          projectRef.current = loaded
          setProjectState(loaded)
          undoRef.current = []
          redoRef.current = []
          lastEditRef.current = null
          refreshHistoryInfo()
          setSelectedTrackId(loaded.tracks[0]?.id ?? '')
          setSelectedClipId(null)
          setEditorClipId(null)
          setDockMode('mixer')
          setPlayhead(0)
          playheadRef.current = 0
          setSaveStatus('saved')
        } else {
          setSaveStatus('saved')
        }
      } catch {
        setSaveStatus('error')
      } finally {
        setSessionReady(true)
      }
    })()
  }, [])

  useEffect(() => {
    audioEngine.syncMixer(project)
  }, [project])

  useEffect(() => {
    audioEngine.setMetronomeLevel(preferences.metronomeLevel)
    audioEngine.setMetronomeTone(preferences.metronomeSound, preferences.metronomeAccent)
    audioEngine.setLimiter(preferences.limiter)
  }, [
    preferences.metronomeLevel,
    preferences.metronomeSound,
    preferences.metronomeAccent,
    preferences.limiter,
  ])

  useEffect(() => {
    if (!preferences.suspendWhenHidden) return
    const onVisibilityChange = () => {
      if (!document.hidden || !audioEngine.isPlaying || recordingRef.current) return
      const position = audioEngine.getPosition()
      audioEngine.stop()
      setPlaying(false)
      setPlayhead(position)
      playheadRef.current = position
    }
    document.addEventListener('visibilitychange', onVisibilityChange)
    return () => document.removeEventListener('visibilitychange', onVisibilityChange)
  }, [preferences.suspendWhenHidden])

  useEffect(() => {
    if (!sessionReady) return
    if (!preferences.autosave) {
      setSaveStatus('off')
      return
    }
    setSaveStatus('saving')
    const timer = window.setTimeout(() => {
      void saveProjectToStore(project)
        .then(() => setSaveStatus('saved'))
        .catch(() => setSaveStatus('error'))
    }, preferences.autosaveSeconds * 1000)
    return () => window.clearTimeout(timer)
  }, [project, sessionReady, preferences.autosave, preferences.autosaveSeconds])

  useEffect(() => {
    if (!playing) {
      appRef.current?.style.setProperty('--playhead-x', `${playhead * pxPerBeat}px`)
    }
  }, [playhead, pxPerBeat, playing])

  useEffect(() => {
    if (!playing) return
    let frame = 0
    const total = project.bars * project.beatsPerBar
    const tick = () => {
      const beat = audioEngine.getPosition()
      playheadRef.current = beat
      appRef.current?.style.setProperty('--playhead-x', `${beat * pxPerBeat}px`)
      if (!project.loopEnabled && beat >= total - 0.004) {
        audioEngine.stop()
        setPlaying(false)
        const end = Math.max(0, total - 0.001)
        setPlayhead(end)
        playheadRef.current = end
        return
      }
      frame = requestAnimationFrame(tick)
    }
    frame = requestAnimationFrame(tick)
    return () => cancelAnimationFrame(frame)
  }, [playing, pxPerBeat, project.loopEnabled, project.bars, project.beatsPerBar])

  useEffect(
    () => () => {
      window.clearTimeout(loopRestartRef.current)
      window.clearTimeout(toastTimerRef.current)
      if (recordingRef.current) {
        recordingRef.current.stream.getTracks().forEach((track) => track.stop())
      }
      audioEngine.stop()
    },
    [],
  )

  const startPlayback = async () => {
    if (recordingRef.current) return
    try {
      const current = projectRef.current
      await audioEngine.play(
        { ...current, metronome: current.metronome && preferences.metronomePlayback },
        playheadRef.current,
      )
      setPlaying(true)
    } catch (error) {
      notify(error instanceof Error ? error.message : 'Audio could not start.')
    }
  }

  const stopPlayback = () => {
    if (recordingRef.current) {
      void stopRecording()
      return
    }
    if (!audioEngine.isPlaying) return
    const position = audioEngine.getPosition()
    audioEngine.stop()
    setPlaying(false)
    setPlayhead(position)
    playheadRef.current = position
    appRef.current?.style.setProperty('--playhead-x', `${position * pxPerBeat}px`)
  }

  const restartAt = (nextProject: Project, beat: number) => {
    if (!audioEngine.isPlaying) return
    window.clearTimeout(loopRestartRef.current)
    loopRestartRef.current = window.setTimeout(() => {
      void audioEngine.play(nextProject, beat).then(() => setPlaying(true))
    }, 120)
  }

  const seek = (beat: number) => {
    const total = project.beatsPerBar * project.bars
    let next = Math.max(0, Math.min(total, beat))
    const live = audioEngine.isPlaying
    if (live && project.loopEnabled && (next < project.loopStart || next >= project.loopEnd)) {
      next = project.loopStart
    }
    setPlayhead(next)
    playheadRef.current = next
    appRef.current?.style.setProperty('--playhead-x', `${next * pxPerBeat}px`)
    if (live) {
      void audioEngine.play(project, next).then(() => setPlaying(true))
    }
  }

  const finalizeRecording = async (session: ActiveRecording, blob: Blob) => {
    try {
      if (blob.size === 0) {
        notify('The recording was empty. Check the microphone permission.')
        return
      }
      const raw = await blob.arrayBuffer()
      const buffer = await audioEngine.decodeData(raw.slice(0))
      const key = uid('audio')
      audioEngine.registerBuffer(key, buffer)
      await saveBufferToStore(key, raw, blob.type || session.recorder.mimeType || 'audio/webm').catch(
        () => undefined,
      )
      const peaks = extractPeaks(buffer)
      const durationBeats = Math.max(0.25, buffer.duration / (60 / session.bpm))
      const start = session.startBeat
      const clip: AudioClip = {
        id: uid('clip'),
        trackId: session.trackId,
        kind: 'audio',
        name: `Mic Take ${takeRef.current}`,
        start,
        length: durationBeats,
        offset: 0,
        gain: 1,
        fadeIn: 0.05,
        fadeOut: 0.1,
        bufferKey: key,
        peaks,
      }
      setProject((previous) => {
        const bars = Math.max(
          previous.bars,
          Math.ceil((start + durationBeats) / previous.beatsPerBar) + 1,
        )
        return { ...previous, bars, clips: [...previous.clips, clip] }
      })
      setSelectedClipId(clip.id)
      setSelectedTrackId(session.trackId)
      notify('Microphone take recorded and placed on the timeline.')
    } catch {
      notify('The browser could not decode that microphone recording.')
    }
  }

  const stopRecording = async () => {
    const session = recordingRef.current
    if (!session) return
    recordingRef.current = null
    const elapsed = (performance.now() - session.startedAt) / 1000
    const endBeat = session.startBeat + elapsed / (60 / session.bpm)
    try {
      session.recorder.stop()
    } catch {
      // The recorder may already be stopped.
    }
    session.stream.getTracks().forEach((track) => track.stop())
    audioEngine.stop()
    setPlaying(false)
    setRecording(false)
    setPlayhead(endBeat)
    playheadRef.current = endBeat
    const blob = new Blob(session.chunks, {
      type: session.recorder.mimeType || 'audio/webm',
    })
    void finalizeRecording(session, blob)
  }

  const startRecording = async () => {
    const armed = projectRef.current.tracks.find((track) => track.kind === 'audio' && track.armed)
    if (!armed) {
      notify('Arm an audio track with its R button before recording.')
      return
    }
    if (!navigator.mediaDevices?.getUserMedia || typeof MediaRecorder === 'undefined') {
      notify('This browser does not support microphone recording.')
      return
    }
    let pendingStream: MediaStream | null = null
    try {
      const stream = await navigator.mediaDevices.getUserMedia({
        audio: {
          echoCancellation: false,
          noiseSuppression: false,
          autoGainControl: false,
        },
      })
      pendingStream = stream
      const preferred = ['audio/webm;codecs=opus', 'audio/webm', 'audio/mp4'].find((type) =>
        MediaRecorder.isTypeSupported(type),
      )
      const recorder = new MediaRecorder(stream, preferred ? { mimeType: preferred } : undefined)
      takeRef.current += 1
      const startBeat = audioEngine.isPlaying ? audioEngine.getPosition() : playheadRef.current
      const session: ActiveRecording = {
        recorder,
        stream,
        chunks: [],
        startBeat,
        startedAt: performance.now(),
        trackId: armed.id,
        bpm: projectRef.current.bpm,
      }
      recorder.ondataavailable = (event) => {
        if (event.data.size > 0) session.chunks.push(event.data)
      }
      recorder.onstop = () => {
        const blob = new Blob(session.chunks, {
          type: recorder.mimeType || 'audio/webm',
        })
        if (session.chunks.length > 0) void finalizeRecording(session, blob)
      }
      recordingRef.current = session
      recorder.start(100)
      pendingStream = null
      setRecording(true)
      setSelectedTrackId(armed.id)
      const current = projectRef.current
      await audioEngine.play(
        { ...current, loopEnabled: false, metronome: current.metronome && preferences.metronomeRecord },
        startBeat,
      )
      setPlaying(true)
      notify('Recording from Input 1. Press stop when the take is finished.')
    } catch (error) {
      pendingStream?.getTracks().forEach((track) => track.stop())
      if (recordingRef.current) {
        recordingRef.current.recorder.onstop = null
        try {
          recordingRef.current.recorder.stop()
        } catch {
          // The recorder never started.
        }
        recordingRef.current.stream.getTracks().forEach((track) => track.stop())
        recordingRef.current = null
      }
      audioEngine.stop()
      setPlaying(false)
      setRecording(false)
      notify(
        error instanceof Error && error.name === 'NotAllowedError'
          ? 'Microphone permission was denied. Allow access and try again.'
          : 'The microphone could not start.',
      )
    }
  }

  const toggleRecording = () => {
    if (recordingRef.current) void stopRecording()
    else void startRecording()
  }

  const updateTrack = (id: string, patch: Partial<Track>) => {
    const coalesceKey = `track:${id}:${Object.keys(patch).sort().join(',')}`
    setProject((previous) => ({
      ...previous,
      tracks: previous.tracks.map((track) => (track.id === id ? { ...track, ...patch } : track)),
    }), coalesceKey)
  }

  const updateClip = (id: string, patch: ClipUpdate) => {
    const coalesceKey = `clip:${id}:${Object.keys(patch).sort().join(',')}`
    setProject((previous) => ({
      ...previous,
      clips: previous.clips.map((clip) => (clip.id === id ? ({ ...clip, ...patch } as Clip) : clip)),
    }), coalesceKey)
  }

  const addTrack = () => {
    const id = uid('trk')
    const count = project.tracks.filter((track) => track.kind === 'instrument').length + 1
    const color = preferences.defaultTrackColor
    const newTrack: Track = {
      id,
      name: `Instrument ${count}`,
      kind: 'instrument',
      color,
      volume: 0.65,
      pan: 0,
      muted: false,
      soloed: false,
      armed: false,
      preset: preferences.defaultPreset,
      lowpass: 6000,
      reverbSend: 0.16,
      lowGain: 0,
      midGain: 0,
      highGain: 0,
      drive: 0,
      compressor: 0.12,
      delaySend: 0.08,
      automation: { volume: [], pan: [] },
    }
    setProject((previous) => ({ ...previous, tracks: [...previous.tracks, newTrack] }))
    setSelectedTrackId(id)
    setSelectedClipId(null)
    notify(`Added ${newTrack.name}.`)
  }

  const addClip = (trackId: string, start: number) => {
    const track = project.tracks.find((item) => item.id === trackId)
    if (!track || track.kind === 'audio') {
      notify('Choose an instrument track to draw a MIDI clip.')
      return
    }
    const total = project.bars * project.beatsPerBar
    const safeStart = Math.max(0, Math.min(start, total - 0.25))
    const length = Math.min(preferences.newClipBeats, Math.max(1, total - safeStart))
    const clip: MidiClip = {
      id: uid('clip'),
      trackId,
      kind: 'midi',
      name: 'New clip',
      start: safeStart,
      length,
      gain: 1,
      fadeIn: 0,
      fadeOut: 0,
      notes: [],
    }
    setProject((previous) => ({ ...previous, clips: [...previous.clips, clip] }))
    setSelectedTrackId(trackId)
    setSelectedClipId(clip.id)
    setEditorClipId(clip.id)
    setDockMode('editor')
    notify('New MIDI clip created. Double-click the piano roll grid to add notes.')
  }

  const deleteTrack = (id: string) => {
    const remaining = project.tracks.filter((track) => track.id !== id)
    setProject((previous) => ({
      ...previous,
      tracks: previous.tracks.filter((track) => track.id !== id),
      clips: previous.clips.filter((clip) => clip.trackId !== id),
    }))
    if (editorClipId && project.clips.find((clip) => clip.id === editorClipId)?.trackId === id) {
      setEditorClipId(null)
    }
    if (selectedClipId && project.clips.find((clip) => clip.id === selectedClipId)?.trackId === id) {
      setSelectedClipId(null)
    }
    if (selectedTrackId === id) {
      setSelectedTrackId(remaining[0]?.id ?? '')
    }
    notify('Track deleted.')
  }

  const duplicateTrack = (id: string) => {
    const source = projectRef.current.tracks.find((track) => track.id === id)
    if (!source) return
    const newId = uid('trk')
    const copy: Track = {
      ...source,
      id: newId,
      name: `${source.name} Copy`,
      color: trackColors[(projectRef.current.tracks.length + 1) % trackColors.length],
      automation: {
        volume: source.automation.volume.map((point) => ({ ...point, id: uid('auto') })),
        pan: source.automation.pan.map((point) => ({ ...point, id: uid('auto') })),
      },
    }
    const copiedClips = projectRef.current.clips
      .filter((clip) => clip.trackId === id)
      .map((clip) => {
        const next = JSON.parse(JSON.stringify(clip)) as Clip
        next.id = uid('clip')
        next.trackId = newId
        if (next.kind === 'midi') {
          next.notes = next.notes.map((note) => ({ ...note, id: uid('note') }))
        }
        return next
      })
    const sourceIndex = projectRef.current.tracks.findIndex((track) => track.id === id)
    setProject((previous) => {
      const tracks = [...previous.tracks]
      tracks.splice(sourceIndex + 1, 0, copy)
      return { ...previous, tracks, clips: [...previous.clips, ...copiedClips] }
    })
    setSelectedTrackId(newId)
    setSelectedClipId(null)
    setEditorClipId(null)
    notify(`${source.name} duplicated with its clips.`)
  }

  const moveTrack = (id: string, direction: -1 | 1) => {
    const tracks = projectRef.current.tracks
    const index = tracks.findIndex((track) => track.id === id)
    const target = index + direction
    if (index < 0 || target < 0 || target >= tracks.length) return
    setProject((previous) => {
      const next = [...previous.tracks]
      const [moved] = next.splice(index, 1)
      next.splice(target, 0, moved)
      return { ...previous, tracks: next }
    })
    notify(direction < 0 ? 'Track moved up.' : 'Track moved down.')
  }

  const setArrangementBars = (bars: number) => {
    const snapshot = projectRef.current
    const total = bars * snapshot.beatsPerBar
    if (audioEngine.isPlaying) stopPlayback()
    const next: Project = {
      ...snapshot,
      bars,
      loopStart: Math.min(snapshot.loopStart, Math.max(0, total - 0.25)),
      loopEnd: Math.max(0.25, Math.min(snapshot.loopEnd, total)),
    }
    setProject(next, 'arrangement-bars')
    notify(`Arrangement length set to ${bars} bars.`)
  }

  const resetSession = () => {
    if (recordingRef.current) {
      notify('Stop the recording before you reset the session.')
      return
    }
    if (!window.confirm('Reset the session? This clears every edit and all imported audio.')) {
      return
    }
    audioEngine.stop()
    setPlaying(false)
    const fresh = normaliseProject(cloneProject(demoProject))
    projectRef.current = fresh
    setProjectState(fresh)
    undoRef.current = []
    redoRef.current = []
    lastEditRef.current = null
    refreshHistoryInfo()
    setSelectedTrackId(fresh.tracks[0]?.id ?? '')
    setSelectedClipId(null)
    setEditorClipId(null)
    setPlayhead(0)
    playheadRef.current = 0
    setSaveStatus(preferences.autosave ? 'saving' : 'off')
    audioEngine.clearBuffers()
    void clearStoredSession()
      .then(() => saveProjectToStore(fresh))
      .then(() => setSaveStatus(preferences.autosave ? 'saved' : 'off'))
      .catch(() => setSaveStatus('error'))
    notify('Session reset. The demo arrangement is back.')
  }

  const deleteClip = (id: string) => {
    setProject((previous) => ({ ...previous, clips: previous.clips.filter((clip) => clip.id !== id) }))
    if (selectedClipId === id) setSelectedClipId(null)
    if (editorClipId === id) setEditorClipId(null)
    notify('Clip deleted.')
  }

  const splitSelectedClip = () => {
    const clip = projectRef.current.clips.find((item) => item.id === selectedClipId)
    if (!clip) {
      notify('Select a clip to split.')
      return
    }
    const cut = playheadRef.current
    const cutInClip = cut - clip.start
    if (cutInClip <= 0.05 || cutInClip >= clip.length - 0.05) {
      notify('Move the playhead inside the clip to split it.')
      return
    }
    const leftId = uid('clip')
    const rightId = uid('clip')
    const spb = 60 / projectRef.current.bpm
    if (clip.kind === 'midi') {
      const leftNotes: Note[] = []
      const rightNotes: Note[] = []
      clip.notes.forEach((note) => {
        const noteEnd = note.start + note.length
        if (noteEnd <= cutInClip) {
          leftNotes.push({ ...note })
        } else if (note.start >= cutInClip) {
          rightNotes.push({ ...note, id: uid('note'), start: note.start - cutInClip })
        } else {
          leftNotes.push({ ...note, length: cutInClip - note.start })
          rightNotes.push({
            ...note,
            id: uid('note'),
            start: 0,
            length: noteEnd - cutInClip,
          })
        }
      })
      const left: MidiClip = {
        ...clip,
        id: leftId,
        length: cutInClip,
        fadeOut: 0,
        notes: leftNotes,
      }
      const right: MidiClip = {
        ...clip,
        id: rightId,
        start: cut,
        length: clip.length - cutInClip,
        fadeIn: 0,
        notes: rightNotes,
      }
      setProject((previous) => ({
        ...previous,
        clips: previous.clips.flatMap((item) =>
          item.id === clip.id ? [left, right] : [item],
        ),
      }))
      setSelectedClipId(right.id)
      setEditorClipId(right.id)
      setDockMode('editor')
    } else {
      const splitFade = Math.min(clip.length / 4, preferences.splitFadeMs / 1000 / spb)
      const left: AudioClip = { ...clip, id: leftId, length: cutInClip, fadeOut: splitFade }
      const right: AudioClip = {
        ...clip,
        id: rightId,
        start: cut,
        length: clip.length - cutInClip,
        offset: clip.offset + cutInClip * spb,
        fadeIn: splitFade,
      }
      setProject((previous) => ({
        ...previous,
        clips: previous.clips.flatMap((item) =>
          item.id === clip.id ? [left, right] : [item],
        ),
      }))
      setSelectedClipId(right.id)
    }
    notify('Clip split at the playhead.')
  }

  const duplicateSelectedClip = () => {
    const clip = projectRef.current.clips.find((item) => item.id === selectedClipId)
    if (!clip) {
      notify('Select a clip to duplicate.')
      return
    }
    const copy = JSON.parse(JSON.stringify(clip)) as Clip
    copy.id = uid('clip')
    copy.start = clip.start + clip.length
    if (copy.kind === 'midi') {
      copy.notes = copy.notes.map((note) => ({ ...note, id: uid('note') }))
    }
    setProject((previous) => ({
      ...previous,
      bars: Math.max(
        previous.bars,
        Math.ceil((copy.start + copy.length) / previous.beatsPerBar) + 1,
      ),
      clips: [...previous.clips, copy],
    }))
    setSelectedClipId(copy.id)
    if (copy.kind === 'midi') setEditorClipId(copy.id)
    notify('Clip duplicated.')
  }

  const copySelectedClip = () => {
    const clip = projectRef.current.clips.find((item) => item.id === selectedClipId)
    if (!clip) {
      notify('Select a clip to copy.')
      return
    }
    clipboardRef.current = JSON.parse(JSON.stringify(clip)) as Clip
    notify('Clip copied.')
  }

  const pasteClip = () => {
    const source = clipboardRef.current
    if (!source) {
      notify('Copy a clip first.')
      return
    }
    const projectSnapshot = projectRef.current
    const sourceTrack = projectSnapshot.tracks.find((track) => track.id === source.trackId)
    const selectedTrack = projectSnapshot.tracks.find((track) => track.id === selectedTrackId)
    let target = selectedTrack
    if (source.kind === 'audio' && target?.kind !== 'audio') {
      target = projectSnapshot.tracks.find((track) => track.kind === 'audio')
    } else if (source.kind === 'midi' && target?.kind !== 'instrument') {
      target =
        sourceTrack?.kind === 'instrument'
          ? sourceTrack
          : projectSnapshot.tracks.find((track) => track.kind === 'instrument')
    }
    if (!target) {
      notify('There is no compatible track for this clip.')
      return
    }
    const copy = JSON.parse(JSON.stringify(source)) as Clip
    copy.id = uid('clip')
    copy.trackId = target.id
    copy.start = playheadRef.current
    if (copy.kind === 'midi') {
      copy.notes = copy.notes.map((note) => ({ ...note, id: uid('note') }))
    }
    setProject((previous) => ({
      ...previous,
      bars: Math.max(
        previous.bars,
        Math.ceil((copy.start + copy.length) / previous.beatsPerBar) + 1,
      ),
      clips: [...previous.clips, copy],
    }))
    setSelectedTrackId(target.id)
    setSelectedClipId(copy.id)
    if (copy.kind === 'midi') setEditorClipId(copy.id)
    notify('Clip pasted at the playhead.')
  }

  const addMarker = () => {
    const beat = Math.max(0, Math.min(playheadRef.current, project.bars * project.beatsPerBar))
    const marker: Marker = {
      id: uid('marker'),
      name: `Section ${project.markers.length + 1}`,
      beat,
      color: trackColors[project.markers.length % trackColors.length],
    }
    setProject((previous) => ({ ...previous, markers: [...previous.markers, marker] }))
    notify(`Marker added at beat ${beat.toFixed(2)}.`)
  }

  const deleteMarker = (id: string) => {
    setProject((previous) => ({
      ...previous,
      markers: previous.markers.filter((marker) => marker.id !== id),
    }))
  }

  const updateAutomation = (
    trackId: string,
    target: AutomationTarget,
    points: AutomationPoint[],
  ) => {
    const ordered = [...points].sort((a, b) => a.beat - b.beat)
    const previous = projectRef.current
    const next: Project = {
      ...previous,
      tracks: previous.tracks.map((track) =>
        track.id === trackId
          ? { ...track, automation: { ...track.automation, [target]: ordered } }
          : track,
      ),
    }
    setProject(next, `automation:${trackId}:${target}`)
    if (audioEngine.isPlaying) restartAt(next, audioEngine.getPosition())
  }

  const exportMix = async () => {
    if (exporting) return
    setExporting(true)
    notify('Rendering the full arrangement to a WAV file...')
    try {
      const snapshot = projectRef.current
      const { blob } = await renderProjectToWav(snapshot, (key) => audioEngine.getBuffer(key), {
        sampleRate: preferences.exportSampleRate,
        bitDepth: preferences.exportBitDepth,
        limiter: preferences.limiter,
      })
      const name =
        snapshot.name
          .trim()
          .replace(/[^a-z0-9\-_ ]/gi, '')
          .replace(/\s+/g, '-') || 'tandem-mix'
      downloadBlob(blob, `${name}.wav`)
      notify(
        `WAV mix exported at ${(preferences.exportSampleRate / 1000).toFixed(1)} kHz / ${preferences.exportBitDepth}-bit.`,
      )
    } catch (error) {
      console.error(error)
      notify('The WAV export could not finish.')
    } finally {
      setExporting(false)
    }
  }

  const handleSetLoop = (start: number, end: number) => {
    const total = project.bars * project.beatsPerBar
    const safeStart = Math.max(0, Math.min(start, total - 0.25))
    const safeEnd = Math.max(safeStart + 0.25, Math.min(end, total))
    const next = { ...project, loopStart: safeStart, loopEnd: safeEnd, loopEnabled: true }
    setProject(next, 'loop-range')
    if (audioEngine.isPlaying) {
      restartAt(next, audioEngine.getPosition())
    }
  }

  const toggleLoop = () => {
    const next = { ...project, loopEnabled: !project.loopEnabled }
    setProject(next)
    if (audioEngine.isPlaying) {
      const position = audioEngine.getPosition()
      window.clearTimeout(loopRestartRef.current)
      void audioEngine.play(next, position).then(() => setPlaying(true))
    }
  }

  const toggleMetronome = () => {
    const next = { ...project, metronome: !project.metronome }
    setProject(next)
    if (audioEngine.isPlaying) {
      const position = audioEngine.getPosition()
      window.clearTimeout(loopRestartRef.current)
      void audioEngine.play(next, position).then(() => setPlaying(true))
    }
  }

  const handleBpmChange = (bpm: number) => {
    const next = { ...project, bpm }
    setProject(next, 'tempo')
    if (audioEngine.isPlaying) {
      const position = audioEngine.getPosition()
      window.clearTimeout(loopRestartRef.current)
      void audioEngine.play(next, position).then(() => setPlaying(true))
    }
  }

  const openEditor = (clipId: string) => {
    const clip = project.clips.find((item) => item.id === clipId)
    if (!clip) return
    setSelectedClipId(clip.id)
    setSelectedTrackId(clip.trackId)
    if (clip.kind === 'midi') {
      setEditorClipId(clip.id)
      setDockMode('editor')
    }
  }

  const importAudio = async (
    file: File,
    options: { trackId?: string; start?: number } = {},
  ) => {
    const projectSnapshot = projectRef.current
    if (options.trackId) {
      const requested = projectSnapshot.tracks.find((track) => track.id === options.trackId)
      if (!requested || requested.kind !== 'audio') {
        notify('Drop audio onto an audio track.')
        return
      }
    }
    try {
      const raw = await file.arrayBuffer()
      const buffer = await audioEngine.decodeData(raw.slice(0))
      const key = uid('audio')
      audioEngine.registerBuffer(key, buffer)
      await saveBufferToStore(key, raw, file.type).catch(() => {
        notify('Audio loaded for this session only. Local storage is unavailable.')
      })
      const peaks = extractPeaks(buffer)
      const requestedTrack = options.trackId
        ? projectSnapshot.tracks.find((track) => track.id === options.trackId)
        : undefined
      const target =
        requestedTrack ??
        projectSnapshot.tracks.find(
          (track) => track.id === selectedTrackId && track.kind === 'audio',
        ) ??
        projectSnapshot.tracks.find((track) => track.kind === 'audio')
      const targetId = target?.id ?? uid('trk')
      const targetTrack: Track =
        target ??
        {
          id: targetId,
          name: 'Audio 1',
          kind: 'audio',
          color: trackColors[5],
          volume: 0.8,
          pan: 0,
          muted: false,
          soloed: false,
          armed: false,
          preset: 'keys',
          lowpass: 18000,
          reverbSend: 0.08,
          lowGain: 0,
          midGain: 0,
          highGain: 0,
          drive: 0,
          compressor: 0.1,
          delaySend: 0,
          automation: { volume: [], pan: [] },
        }
      const start = Math.max(
        0,
        options.start ?? (audioEngine.isPlaying ? audioEngine.getPosition() : playheadRef.current),
      )
      const spb = 60 / projectSnapshot.bpm
      const beats = Math.max(0.25, buffer.duration / spb)
      const clip: AudioClip = {
        id: uid('clip'),
        trackId: targetId,
        kind: 'audio',
        name: file.name.replace(/\.[^.]+$/, '') || 'Audio clip',
        start,
        length: beats,
        offset: 0,
        gain: 1,
        fadeIn: 0,
        fadeOut: 0,
        bufferKey: key,
        peaks,
      }
      setProject((previous) => ({
        ...previous,
        tracks: previous.tracks.some((track) => track.id === targetId)
          ? previous.tracks
          : [...previous.tracks, targetTrack],
        clips: [...previous.clips, clip],
        bars: Math.max(
          previous.bars,
          Math.ceil((start + beats) / previous.beatsPerBar) + 1,
        ),
      }))
      setSelectedTrackId(targetId)
      setSelectedClipId(clip.id)
      notify(`${file.name} imported at beat ${start.toFixed(2)}.`)
    } catch {
      notify('That file could not be decoded. Try a WAV, MP3, FLAC or OGG file.')
    }
  }

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement | null
      if (
        target &&
        (['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName) ||
          target.isContentEditable)
      ) {
        return
      }
      const onButton = target?.tagName === 'BUTTON'
      const mod = event.metaKey || event.ctrlKey
      const key = event.key.toLowerCase()
      if (mod && key === 'z') {
        event.preventDefault()
        if (event.shiftKey) redo()
        else undo()
        return
      }
      if (mod && key === 'y') {
        event.preventDefault()
        redo()
        return
      }
      if (mod && key === 'd') {
        event.preventDefault()
        duplicateSelectedClip()
        return
      }
      if (mod && key === 'c') {
        event.preventDefault()
        copySelectedClip()
        return
      }
      if (mod && key === 'v') {
        event.preventDefault()
        pasteClip()
        return
      }
      if (mod && key === 's') {
        event.preventDefault()
        notify('Tandem saves this session locally as you edit.')
        return
      }
      if (mod && key === 'e') {
        event.preventDefault()
        void exportMix()
        return
      }
      if (event.key === '?') {
        event.preventDefault()
        setShowShortcuts((open) => !open)
        return
      }
      if (key === ',' && !mod) {
        event.preventDefault()
        setDockMode('settings')
        return
      }
      if (event.altKey && (key === 'arrowup' || key === 'arrowdown') && selectedClipId) {
        const clip = projectRef.current.clips.find((item) => item.id === selectedClipId)
        if (clip) {
          event.preventDefault()
          const delta = key === 'arrowup' ? 0.05 : -0.05
          const gain = Math.max(0, Math.min(2, clip.gain + delta))
          updateClip(clip.id, { gain })
          notify(`Clip gain ${Math.round(gain * 100)}%.`)
        }
        return
      }
      if (event.key === 'Escape') {
        setShowShortcuts(false)
        return
      }
      if (event.code === 'Space') {
        if (onButton) return
        event.preventDefault()
        if (recordingRef.current) void stopRecording()
        else if (audioEngine.isPlaying) stopPlayback()
        else void startPlayback()
        return
      }
      if (event.key === 'Home') {
        event.preventDefault()
        seek(0)
        return
      }
      if (key === 'n' && !mod && selectedClipId) {
        event.preventDefault()
        const clip = projectRef.current.clips.find((item) => item.id === selectedClipId)
        if (clip) {
          const total = projectRef.current.bars * projectRef.current.beatsPerBar
          const delta = preferences.nudgeBeats * (event.shiftKey ? -1 : 1)
          const start = Math.max(0, Math.min(total - clip.length, clip.start + delta))
          updateClip(clip.id, { start })
          notify(`Clip nudged to beat ${start.toFixed(2)}.`)
        }
        return
      }
      if (key === 'r' && !mod) {
        event.preventDefault()
        toggleRecording()
        return
      }
      if (key === 'm' && !mod) {
        event.preventDefault()
        addMarker()
        return
      }
      if (key === 's' && !mod) {
        event.preventDefault()
        splitSelectedClip()
        return
      }
      if ((event.key === 'Delete' || event.key === 'Backspace') && selectedClipId) {
        if (document.querySelector('.piano-note.is-selected')) return
        event.preventDefault()
        deleteClip(selectedClipId)
      }
    }
    window.addEventListener('keydown', onKeyDown)
    return () => window.removeEventListener('keydown', onKeyDown)
  })

  const selectedTrack = project.tracks.find((track) => track.id === selectedTrackId)
  const selectedClip = project.clips.find((clip) => clip.id === selectedClipId) ?? null
  const editorClip =
    (project.clips.find((clip) => clip.id === editorClipId && clip.kind === 'midi') as
      | MidiClip
      | undefined) ?? null

  return (
    <div
      className="app"
      ref={appRef}
      data-accent={preferences.accent}
      data-density={preferences.density}
      data-wallpaper={preferences.wallpaper}
    >
      <Transport
        project={project}
        playing={playing}
        recording={recording}
        playhead={playhead}
        onPlay={() => {
          if (audioEngine.isPlaying) stopPlayback()
          else void startPlayback()
        }}
        onStop={stopPlayback}
        onRecord={toggleRecording}
        onReturnToZero={() => seek(0)}
        onNameChange={(name) =>
          setProject((previous) => ({ ...previous, name }), 'project-name')
        }
        onBpmChange={handleBpmChange}
        onToggleLoop={toggleLoop}
        onToggleMetronome={toggleMetronome}
        onImport={() => importRef.current?.click()}
        onExport={() => void exportMix()}
        onShowShortcuts={() => setShowShortcuts(true)}
        onOpenSettings={() => setDockMode('settings')}
        tickResolution={preferences.tickResolution}
        exporting={exporting}
        saveStatus={saveStatus}
      />

      <div className="workspace">
        <Timeline
          project={project}
          selectedTrackId={selectedTrackId}
          selectedClipId={selectedClipId}
          playhead={playhead}
          pxPerBeat={pxPerBeat}
          onSelectTrack={setSelectedTrackId}
          onSelectClip={setSelectedClipId}
          onUpdateClip={updateClip}
          onUpdateTrack={updateTrack}
          onAddClip={addClip}
          onAddTrack={addTrack}
          onSeek={seek}
          onSetLoop={handleSetLoop}
          onOpenEditor={openEditor}
          onNotify={notify}
          onZoom={(delta) => setPxPerBeat((value) => Math.max(32, Math.min(120, value + delta)))}
          onSnapChange={(snap) => setProject((previous) => ({ ...previous, snap }))}
          onUndo={undo}
          onRedo={redo}
          canUndo={historyInfo.canUndo}
          canRedo={historyInfo.canRedo}
          onAddMarker={addMarker}
          onDeleteMarker={deleteMarker}
          onSplitClip={splitSelectedClip}
          onDuplicateClip={duplicateSelectedClip}
          onDeleteClip={deleteClip}
          onDropAudio={(file, trackId, beat) =>
            void importAudio(file, { trackId, start: beat })
          }
          showAutomation={preferences.showAutomation}
          onDuplicateTrack={duplicateTrack}
          onMoveTrack={moveTrack}
          onDeleteTrack={deleteTrack}
        />
        <Inspector
          project={project}
          track={selectedTrack}
          clip={selectedClip}
          onUpdateTrack={updateTrack}
          onUpdateClip={updateClip}
          onDeleteTrack={deleteTrack}
          onDeleteClip={deleteClip}
          onOpenAutomation={() => setDockMode('automation')}
          onDuplicateTrack={duplicateTrack}
          onMoveTrack={moveTrack}
        />
      </div>

      <section
        className={`dock${dockMode === 'editor' ? ' is-editor' : ''}${
          dockMode === 'automation' ? ' is-automation' : ''
        }${dockMode === 'settings' ? ' is-settings' : ''}`}
        aria-label="Editor and mixer"
      >
        <div className="dock-tabs">
          <button
            type="button"
            className={`dock-tab${dockMode === 'mixer' ? ' is-active' : ''}`}
            onClick={() => setDockMode('mixer')}
          >
            <Icon name="mixer" size={14} />
            <span>MIXER</span>
          </button>
          <button
            type="button"
            className={`dock-tab${dockMode === 'editor' ? ' is-active' : ''}`}
            onClick={() => setDockMode('editor')}
          >
            <Icon name="piano" size={14} />
            <span>PIANO ROLL</span>
            {editorClip && <span className="dock-clip-label">{editorClip.name}</span>}
          </button>
          <button
            type="button"
            className={`dock-tab${dockMode === 'automation' ? ' is-active' : ''}`}
            onClick={() => setDockMode('automation')}
          >
            <Icon name="automation" size={14} />
            <span>AUTOMATION</span>
          </button>
          <button
            type="button"
            className={`dock-tab${dockMode === 'settings' ? ' is-active' : ''}`}
            onClick={() => setDockMode('settings')}
          >
            <Icon name="settings" size={14} />
            <span>SETTINGS</span>
          </button>
          <div className="dock-spacer" />
          <div className="dock-status">
            <span className="status-dot" />
            <span>
              {project.bpm} BPM · 4/4 · {project.bars} BARS
            </span>
            <span className="dock-divider" />
            <span>{selectedTrack ? trackKindLabel(selectedTrack) : 'NO TRACK'}</span>
          </div>
        </div>
        <div className="dock-content">
          {dockMode === 'mixer' ? (
            <Mixer
              project={project}
              selectedTrackId={selectedTrackId}
              onSelectTrack={setSelectedTrackId}
              onUpdateTrack={updateTrack}
              onMasterVolume={(masterVolume) =>
                setProject((previous) => ({ ...previous, masterVolume }), 'master-volume')
              }
              onAddTrack={addTrack}
              limiter={preferences.limiter}
            />
          ) : dockMode === 'settings' ? (
            <SettingsPanel
              project={project}
              preferences={preferences}
              saveStatus={saveStatus}
              onUpdate={updatePreferences}
              onBarsChange={setArrangementBars}
              onSnapChange={(snap) => setProject((previous) => ({ ...previous, snap }))}
              onResetSession={resetSession}
              onShowShortcuts={() => setShowShortcuts(true)}
              onClose={() => setDockMode('mixer')}
            />
          ) : dockMode === 'automation' ? (
            <AutomationEditor
              project={project}
              track={selectedTrack}
              playhead={playhead}
              onChange={updateAutomation}
              onNotify={notify}
              onOpenMixer={() => setDockMode('mixer')}
            />
          ) : (
            <PianoRoll
              project={project}
              clip={editorClip}
              baseOctave={preferences.baseOctave}
              onUpdateClip={updateClip}
              onDeleteClip={deleteClip}
            />
          )}
        </div>
      </section>

      <input
        ref={importRef}
        type="file"
        accept="audio/*,.wav,.mp3,.flac,.ogg,.aiff"
        className="hidden-file-input"
        onChange={(event) => {
          const file = event.target.files?.[0]
          event.target.value = ''
          if (file) void importAudio(file)
        }}
      />

      {toast && (
        <div className="toast" key={toast.id} role="status">
          <span className="toast-mark" />
          <span>{toast.text}</span>
          <button type="button" onClick={() => setToast(null)} aria-label="Dismiss message">
            <Icon name="x" size={13} />
          </button>
        </div>
      )}

      {showShortcuts && <ShortcutsOverlay onClose={() => setShowShortcuts(false)} />}
    </div>
  )
}
