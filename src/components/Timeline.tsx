import { useEffect, useRef, useState } from 'react'
import { audioEngine } from '../audio/engine'
import type { Clip, Marker, MidiClip, Project, Track } from '../types'
import type { ClipUpdate } from '../types'
import { Icon } from './Icon'

const TRACK_HEIGHT = 78
const HEADER_WIDTH = 252
const PRESET_LABELS: Record<string, string> = {
  drums: 'DRUM MACHINE',
  bass: 'SUB BASS',
  keys: 'KEYS',
  lead: 'LEAD',
  pad: 'PAD',
  audio: 'AUDIO INPUT',
}

const TRACK_COLORS = ['#f0a35f', '#68c9a6', '#7ea2ff', '#f37996', '#b18cf2', '#93a0ad', '#e5cf6b']

interface TimelineProps {
  project: Project
  selectedTrackId: string
  selectedClipId: string | null
  playhead: number
  pxPerBeat: number
  onSelectTrack: (id: string) => void
  onSelectClip: (id: string | null) => void
  onUpdateClip: (id: string, patch: ClipUpdate) => void
  onUpdateTrack: (id: string, patch: Partial<Track>) => void
  onAddClip: (trackId: string, start: number) => void
  onAddTrack: () => void
  onSeek: (beat: number) => void
  onSetLoop: (start: number, end: number) => void
  onOpenEditor: (clipId: string) => void
  onNotify: (message: string) => void
  onZoom: (delta: number) => void
  onSnapChange: (snap: number) => void
  onUndo: () => void
  onRedo: () => void
  canUndo: boolean
  canRedo: boolean
  onAddMarker: () => void
  onDeleteMarker: (id: string) => void
  onSplitClip: () => void
  onDuplicateClip: () => void
  onDeleteClip: (id: string) => void
  onDropAudio: (file: File, trackId: string, beat: number) => void
  onDuplicateTrack: (id: string) => void
  onMoveTrack: (id: string, direction: -1 | 1) => void
  onDeleteTrack: (id: string) => void
  showAutomation: boolean
}

interface ClipDrag {
  clipId: string
  mode: 'move' | 'resize'
  startX: number
  startY: number
  origStart: number
  origLength: number
  origTrackIndex: number
  moved: boolean
  remove: () => void
}

function snapValue(value: number, snap: number): number {
  if (snap <= 0) return value
  return Math.round(value / snap) * snap
}

function formatDb(value: number): string {
  if (value <= 0.001) return '−∞'
  const db = 20 * Math.log10(value)
  return `${db > 0 ? '+' : ''}${db.toFixed(1)}`
}

function clipColor(clip: Clip, track: Track | undefined): string {
  return track?.color ?? '#93a0ad'
}

function MiniNotes({ clip }: { clip: MidiClip }) {
  if (clip.notes.length === 0) {
    return <span className="clip-empty">EMPTY MIDI CLIP</span>
  }
  const pitches = clip.notes.map((note) => note.pitch)
  const min = Math.min(...pitches)
  const max = Math.max(...pitches)
  const span = Math.max(7, max - min)
  return (
    <div className="mini-notes" aria-hidden="true">
      {clip.notes.map((note) => (
        <span
          key={note.id}
          className="mini-note"
          style={{
            left: `${(note.start / clip.length) * 100}%`,
            width: `${Math.max(1.2, (note.length / clip.length) * 100)}%`,
            bottom: `${((note.pitch - min) / span) * 74 + 8}%`,
            opacity: 0.45 + (note.velocity / 127) * 0.55,
          }}
        />
      ))}
    </div>
  )
}

function peaksPath(peaks: number[]): string {
  if (peaks.length === 0) return ''
  const count = 120
  const step = Math.max(1, Math.floor(peaks.length / count))
  const points: string[] = []
  for (let i = 0; i < count; i += 1) {
    const sample = peaks[Math.min(peaks.length - 1, i * step)]
    const x = (i / (count - 1)) * 100
    const height = Math.max(1.5, sample * 34)
    points.push(`${x.toFixed(2)} ${(20 - height / 2).toFixed(2)}`)
  }
  for (let i = count - 1; i >= 0; i -= 1) {
    const sample = peaks[Math.min(peaks.length - 1, i * step)]
    const x = (i / (count - 1)) * 100
    const height = Math.max(1.5, sample * 34)
    points.push(`${x.toFixed(2)} ${(20 + height / 2).toFixed(2)}`)
  }
  return `M ${points.join(' L ')} Z`
}

function Waveform({ peaks }: { peaks: number[] }) {
  if (peaks.length === 0) {
    return (
      <div className="waveform-placeholder" aria-hidden="true">
        <span />
        <span />
        <span />
        <span />
        <span />
        <span />
        <span />
      </div>
    )
  }
  return (
    <svg className="clip-waveform" viewBox="0 0 100 40" preserveAspectRatio="none" aria-hidden="true">
      <path d={peaksPath(peaks)} />
    </svg>
  )
}

export function Timeline({
  project,
  selectedTrackId,
  selectedClipId,
  playhead,
  pxPerBeat,
  onSelectTrack,
  onSelectClip,
  onUpdateClip,
  onUpdateTrack,
  onAddClip,
  onAddTrack,
  onSeek,
  onSetLoop,
  onOpenEditor,
  onNotify,
  onZoom,
  onSnapChange,
  onUndo,
  onRedo,
  canUndo,
  canRedo,
  onAddMarker,
  onDeleteMarker,
  onSplitClip,
  onDuplicateClip,
  onDeleteClip,
  onDropAudio,
  onDuplicateTrack,
  onMoveTrack,
  onDeleteTrack,
  showAutomation,
}: TimelineProps) {
  const dragRef = useRef<ClipDrag | null>(null)
  const scrollRef = useRef<HTMLDivElement>(null)
  const loopAnchorRef = useRef<number | null>(null)
  const scrubRef = useRef(false)
  const [contextMenu, setContextMenu] = useState<{ clipId: string; x: number; y: number } | null>(
    null,
  )
  const [trackMenu, setTrackMenu] = useState<{ trackId: string; x: number; y: number } | null>(
    null,
  )
  const [dropTrackId, setDropTrackId] = useState<string | null>(null)
  const totalBeats = project.bars * project.beatsPerBar
  const contentWidth = totalBeats * pxPerBeat
  const selectedTrack = project.tracks.find((track) => track.id === selectedTrackId)
  const trackMap = new Map(project.tracks.map((track) => [track.id, track]))
  const contextClip = contextMenu
    ? project.clips.find((clip) => clip.id === contextMenu.clipId)
    : undefined

  const cleanupDrag = () => {
    if (dragRef.current) {
      dragRef.current.remove()
      dragRef.current = null
    }
  }

  useEffect(() => () => cleanupDrag(), [])

  useEffect(() => {
    if (!contextMenu && !trackMenu) return
    const close = (event: PointerEvent) => {
      const target = event.target as HTMLElement | null
      if (target?.closest('.clip-context-menu')) return
      setContextMenu(null)
      setTrackMenu(null)
    }
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        setContextMenu(null)
        setTrackMenu(null)
      }
    }
    window.addEventListener('pointerdown', close)
    window.addEventListener('keydown', onKey)
    return () => {
      window.removeEventListener('pointerdown', close)
      window.removeEventListener('keydown', onKey)
    }
  }, [contextMenu, trackMenu])

  useEffect(() => {
    const timer = window.setInterval(() => {
      if (!audioEngine.isPlaying) return
      const scroller = scrollRef.current
      if (!scroller) return
      const x = HEADER_WIDTH + audioEngine.getPosition() * pxPerBeat
      const visibleLeft = scroller.scrollLeft + HEADER_WIDTH
      const visibleRight = scroller.scrollLeft + scroller.clientWidth
      if (x > visibleRight - 90 || x < visibleLeft + 36) {
        scroller.scrollLeft = Math.max(0, x - HEADER_WIDTH - 90)
      }
    }, 110)
    return () => window.clearInterval(timer)
  }, [pxPerBeat])

  const beatAt = (clientX: number, element: HTMLElement): number => {
    const rect = element.getBoundingClientRect()
    return Math.max(0, Math.min(totalBeats, (clientX - rect.left) / pxPerBeat))
  }

  const startClipDrag = (
    event: React.PointerEvent<HTMLDivElement>,
    clip: Clip,
    trackIndex: number,
    mode: 'move' | 'resize',
  ) => {
    if (event.button !== 0) return
    event.preventDefault()
    event.stopPropagation()
    onSelectClip(clip.id)
    onSelectTrack(clip.trackId)
    const state: ClipDrag = {
      clipId: clip.id,
      mode,
      startX: event.clientX,
      startY: event.clientY,
      origStart: clip.start,
      origLength: clip.length,
      origTrackIndex: trackIndex,
      moved: false,
      remove: () => {},
    }

    const move = (moveEvent: PointerEvent) => {
      const deltaBeats = (moveEvent.clientX - state.startX) / pxPerBeat
      if (Math.abs(moveEvent.clientX - state.startX) > 2 || Math.abs(moveEvent.clientY - state.startY) > 2) {
        state.moved = true
      }
      if (state.mode === 'resize') {
        const nextLength = Math.max(0.25, snapValue(state.origLength + deltaBeats, project.snap))
        onUpdateClip(state.clipId, { length: Math.min(totalBeats - state.origStart, nextLength) })
        return
      }

      const nextStart = Math.max(0, Math.min(totalBeats - 0.25, snapValue(state.origStart + deltaBeats, project.snap)))
      const trackOffset = Math.round((moveEvent.clientY - state.startY) / TRACK_HEIGHT)
      const candidateIndex = Math.max(
        0,
        Math.min(project.tracks.length - 1, state.origTrackIndex + trackOffset),
      )
      const candidate = project.tracks[candidateIndex]
      const patch: ClipUpdate = { start: nextStart }
      const compatible = clip.kind === 'midi' ? candidate?.kind === 'instrument' : candidate?.kind === 'audio'
      if (candidate && candidate.id !== clip.trackId && compatible) {
        patch.trackId = candidate.id
      }
      onUpdateClip(state.clipId, patch)
    }

    const up = () => {
      window.removeEventListener('pointermove', move)
      window.removeEventListener('pointerup', up)
      dragRef.current = null
    }

    state.remove = () => {
      window.removeEventListener('pointermove', move)
      window.removeEventListener('pointerup', up)
    }
    dragRef.current = state
    window.addEventListener('pointermove', move)
    window.addEventListener('pointerup', up)
  }

  const handleLoopPointerDown = (event: React.PointerEvent<HTMLDivElement>) => {
    if (event.button !== 0) return
    event.stopPropagation()
    event.currentTarget.setPointerCapture(event.pointerId)
    loopAnchorRef.current = beatAt(event.clientX, event.currentTarget.parentElement as HTMLElement)
  }

  const handleLoopPointerMove = (event: React.PointerEvent<HTMLDivElement>) => {
    if (loopAnchorRef.current === null) return
    const anchor = loopAnchorRef.current
    const current = beatAt(event.clientX, event.currentTarget.parentElement as HTMLElement)
    const start = Math.max(0, Math.min(anchor, current))
    const end = Math.min(totalBeats, Math.max(anchor, current))
    onSetLoop(snapValue(start, project.snap), snapValue(end, project.snap))
  }

  const handleLoopPointerUp = (event: React.PointerEvent<HTMLDivElement>) => {
    if (loopAnchorRef.current === null) return
    const anchor = loopAnchorRef.current
    const current = beatAt(event.clientX, event.currentTarget.parentElement as HTMLElement)
    loopAnchorRef.current = null
    if (Math.abs(current - anchor) < 0.5) {
      const start = Math.max(0, snapValue(anchor, project.snap))
      onSetLoop(start, Math.min(totalBeats, start + project.beatsPerBar))
    }
  }

  const handleRulerDown = (event: React.PointerEvent<HTMLDivElement>) => {
    if (event.button !== 0) return
    event.currentTarget.setPointerCapture(event.pointerId)
    scrubRef.current = true
    onSeek(beatAt(event.clientX, event.currentTarget))
  }

  const handleRulerMove = (event: React.PointerEvent<HTMLDivElement>) => {
    if (!scrubRef.current) return
    onSeek(beatAt(event.clientX, event.currentTarget))
  }

  const handleRulerUp = () => {
    scrubRef.current = false
  }

  const handleLaneDoubleClick = (event: React.MouseEvent<HTMLDivElement>, track: Track) => {
    if (track.kind === 'audio') {
      onNotify('Use Import Audio to add a file to this track.')
      return
    }
    const beat = snapValue(beatAt(event.clientX, event.currentTarget), project.snap)
    onAddClip(track.id, Math.min(Math.max(0, beat), totalBeats - 0.25))
  }

  const handleAddClip = () => {
    if (!selectedTrack) return
    if (selectedTrack.kind === 'audio') {
      onNotify('Import an audio file, or select an instrument track to draw a MIDI clip.')
      return
    }
    onAddClip(selectedTrack.id, playhead)
  }

  const handleDrop = (event: React.DragEvent<HTMLDivElement>, track: Track) => {
    event.preventDefault()
    event.stopPropagation()
    setDropTrackId(null)
    const file = Array.from(event.dataTransfer.files).find(
      (item) => item.type.startsWith('audio/') || /\.(wav|mp3|flac|ogg|aiff|m4a)$/i.test(item.name),
    )
    if (!file) {
      onNotify('That file is not an audio file.')
      return
    }
    if (track.kind !== 'audio') {
      onNotify('Drop audio onto an audio track.')
      return
    }
    const beat = snapValue(beatAt(event.clientX, event.currentTarget), project.snap)
    onDropAudio(file, track.id, Math.min(Math.max(0, beat), totalBeats - 0.25))
  }

  const automationLine = (track: Track): string => {
    const points = [...track.automation.volume].sort((a, b) => a.beat - b.beat)
    if (points.length === 0) return ''
    const padded = [
      { beat: 0, value: points[0].value },
      ...points,
      { beat: totalBeats, value: points[points.length - 1].value },
    ]
    return padded
      .map((point) => `${point.beat.toFixed(3)},${(1 - point.value).toFixed(3)}`)
      .join(' ')
  }

  const markerAt = (marker: Marker) => (
    <button
      key={marker.id}
      type="button"
      className="marker-flag"
      style={
        {
          left: marker.beat * pxPerBeat,
          '--marker-color': marker.color,
        } as React.CSSProperties
      }
      onPointerDown={(event) => event.stopPropagation()}
      onClick={() => onSeek(marker.beat)}
      onContextMenu={(event) => {
        event.preventDefault()
        event.stopPropagation()
        onDeleteMarker(marker.id)
      }}
      title={`${marker.name} · click to seek · right-click to delete`}
    >
      <Icon name="flag" size={8} />
      <span>{marker.name}</span>
    </button>
  )

  const rulerBars = Array.from({ length: project.bars }, (_, index) => index)

  return (
    <section className="arranger" aria-label="Arrangement timeline">
      <div className="arrange-toolbar">
        <div className="arrange-title">
          <Icon name="grid" size={15} />
          <span>ARRANGEMENT</span>
          <span className="arrange-count">
            {project.tracks.length} TRACKS · {project.bars} BARS
          </span>
        </div>
        <div className="arrange-hint">Double-click a lane to draw. Drag clips to move.</div>
        <div className="arrange-tools">
          <div className="tool-icon-group" aria-label="History">
            <button
              type="button"
              className="tool-icon-button"
              onClick={onUndo}
              disabled={!canUndo}
              title="Undo (Ctrl/Cmd+Z)"
              aria-label="Undo"
            >
              <Icon name="undo" size={14} />
            </button>
            <button
              type="button"
              className="tool-icon-button"
              onClick={onRedo}
              disabled={!canRedo}
              title="Redo (Ctrl/Cmd+Shift+Z)"
              aria-label="Redo"
            >
              <Icon name="redo" size={14} />
            </button>
          </div>
          <div className="tool-separator" />
          <div className="tool-icon-group" aria-label="Clip tools">
            <button
              type="button"
              className="tool-icon-button"
              onClick={onAddMarker}
              title="Add marker at playhead (M)"
              aria-label="Add marker"
            >
              <Icon name="flag" size={14} />
            </button>
            <button
              type="button"
              className="tool-icon-button"
              onClick={onSplitClip}
              disabled={!selectedClipId}
              title="Split selected clip at playhead (S)"
              aria-label="Split selected clip"
            >
              <Icon name="scissors" size={14} />
            </button>
            <button
              type="button"
              className="tool-icon-button"
              onClick={onDuplicateClip}
              disabled={!selectedClipId}
              title="Duplicate selected clip (Ctrl/Cmd+D)"
              aria-label="Duplicate selected clip"
            >
              <Icon name="copy" size={14} />
            </button>
            <button
              type="button"
              className="tool-icon-button danger"
              onClick={() => selectedClipId && onDeleteClip(selectedClipId)}
              disabled={!selectedClipId}
              title="Delete selected clip (Delete)"
              aria-label="Delete selected clip"
            >
              <Icon name="trash" size={14} />
            </button>
          </div>
          <div className="tool-separator" />
          <button type="button" className="small-action" onClick={handleAddClip} title="Add MIDI clip at playhead">
            <Icon name="plus" size={14} />
            <span>CLIP</span>
          </button>
          <button type="button" className="small-action" onClick={onAddTrack} title="Add instrument track">
            <Icon name="piano" size={14} />
            <span>TRACK</span>
          </button>
          <label className="snap-control" title="Grid snap">
            <Icon name="magnet" size={14} />
            <select
              value={project.snap}
              onChange={(event) => onSnapChange(Number(event.target.value))}
              aria-label="Grid snap"
            >
              <option value={0}>OFF</option>
              <option value={0.25}>1/16</option>
              <option value={0.5}>1/8</option>
              <option value={1}>1/4</option>
            </select>
          </label>
          <div className="zoom-control">
            <button type="button" onClick={() => onZoom(-8)} aria-label="Zoom out">
              <Icon name="zoomOut" size={15} />
            </button>
            <span>{Math.round(pxPerBeat)}</span>
            <button type="button" onClick={() => onZoom(8)} aria-label="Zoom in">
              <Icon name="zoomIn" size={15} />
            </button>
          </div>
        </div>
      </div>

      <div className="arranger-scroll" ref={scrollRef}>
        <div className="arranger-inner" style={{ width: HEADER_WIDTH + contentWidth }}>
          <div className="ruler-row">
            <div className="ruler-corner">
              <div className="corner-track-label">TRACK / CHANNEL</div>
              <div className="corner-meta">
                <span className="status-dot" />
                <span>48 kHz · 24 bit</span>
              </div>
            </div>
            <div
              className="ruler"
              style={{ width: contentWidth, '--beat-width': `${pxPerBeat}px` } as React.CSSProperties}
            >
              <div
                className="loop-strip"
                onPointerDown={handleLoopPointerDown}
                onPointerMove={handleLoopPointerMove}
                onPointerUp={handleLoopPointerUp}
                title="Drag to set loop range"
              >
                <div className="loop-strip-label">LOOP RANGE</div>
                <div
                  className={`loop-region${project.loopEnabled ? ' is-on' : ''}`}
                  style={{
                    left: project.loopStart * pxPerBeat,
                    width: Math.max(2, (project.loopEnd - project.loopStart) * pxPerBeat),
                  }}
                >
                  <span className="loop-handle left" />
                  <span className="loop-handle right" />
                </div>
              </div>
              <div
                className="ruler-main"
                onPointerDown={handleRulerDown}
                onPointerMove={handleRulerMove}
                onPointerUp={handleRulerUp}
                onPointerCancel={handleRulerUp}
              >
                {rulerBars.map((bar) => (
                  <div key={bar} className="bar-marker" style={{ left: bar * project.beatsPerBar * pxPerBeat }}>
                    <span>{bar + 1}</span>
                  </div>
                ))}
                {project.markers.map(markerAt)}
                <div className="ruler-playhead" style={{ left: 'var(--playhead-x)' }}>
                  <span />
                </div>
              </div>
            </div>
          </div>

          <div className="track-rows">
            {project.tracks.map((track, index) => {
              const trackClips = project.clips.filter((clip) => clip.trackId === track.id)
              return (
                <div
                  className={`track-row${selectedTrackId === track.id ? ' is-selected' : ''}`}
                  key={track.id}
                  style={{ height: TRACK_HEIGHT }}
                >
                  <div
                    className={`track-header${selectedTrackId === track.id ? ' is-selected' : ''}`}
                    onClick={() => onSelectTrack(track.id)}
                    onContextMenu={(event) => {
                      event.preventDefault()
                      event.stopPropagation()
                      onSelectTrack(track.id)
                      setTrackMenu({
                        trackId: track.id,
                        x: Math.min(event.clientX, window.innerWidth - 212),
                        y: Math.min(event.clientY, window.innerHeight - 176),
                      })
                    }}
                  >
                    <span className="track-accent" style={{ background: track.color }} />
                    <div className="track-header-top">
                      <span className="track-index">{String(index + 1).padStart(2, '0')}</span>
                      <input
                        className="track-name-input"
                        value={track.name}
                        onChange={(event) => onUpdateTrack(track.id, { name: event.target.value })}
                        onFocus={() => onSelectTrack(track.id)}
                        aria-label={`Track ${index + 1} name`}
                        spellCheck={false}
                      />
                      <span className="track-kind-badge" title={track.kind}>
                        {track.kind === 'audio' ? <Icon name="wave" size={13} /> : <Icon name="piano" size={13} />}
                      </span>
                    </div>
                    <div className="track-header-bottom">
                      <span className="track-sub">
                        {track.kind === 'audio' ? PRESET_LABELS.audio : PRESET_LABELS[track.preset]}
                      </span>
                      <div className="track-buttons">
                        <button
                          type="button"
                          className={`track-mini-button${track.muted ? ' is-muted' : ''}`}
                          onClick={(event) => {
                            event.stopPropagation()
                            onUpdateTrack(track.id, { muted: !track.muted })
                          }}
                          aria-label={`Mute ${track.name}`}
                          title="Mute"
                        >
                          M
                        </button>
                        <button
                          type="button"
                          className={`track-mini-button${track.soloed ? ' is-solo' : ''}`}
                          onClick={(event) => {
                            event.stopPropagation()
                            onUpdateTrack(track.id, { soloed: !track.soloed })
                          }}
                          aria-label={`Solo ${track.name}`}
                          title="Solo"
                        >
                          S
                        </button>
                        {track.kind === 'audio' && (
                          <button
                            type="button"
                            className={`track-mini-button arm-button${track.armed ? ' is-armed' : ''}`}
                            onClick={(event) => {
                              event.stopPropagation()
                              onUpdateTrack(track.id, { armed: !track.armed })
                            }}
                            aria-label={`Arm ${track.name} for recording`}
                            title="Arm for microphone recording"
                          >
                            R
                          </button>
                        )}
                      </div>
                      <span className="track-db">{formatDb(track.volume)} dB</span>
                    </div>
                  </div>

                  <div
                    className={`lane${dropTrackId === track.id ? ' is-drop-target' : ''}`}
                    style={
                      {
                        width: contentWidth,
                        '--beat-width': `${pxPerBeat}px`,
                        '--bar-width': `${pxPerBeat * project.beatsPerBar}px`,
                        '--track-color': track.color,
                      } as React.CSSProperties
                    }
                    onPointerDown={(event) => {
                      if (event.button !== 0) return
                      onSelectTrack(track.id)
                      onSeek(beatAt(event.clientX, event.currentTarget))
                    }}
                    onDoubleClick={(event) => handleLaneDoubleClick(event, track)}
                    onDragOver={(event) => {
                      event.preventDefault()
                      event.dataTransfer.dropEffect = track.kind === 'audio' ? 'copy' : 'none'
                      setDropTrackId(track.kind === 'audio' ? track.id : null)
                    }}
                    onDragLeave={(event) => {
                      if (!event.currentTarget.contains(event.relatedTarget as Node | null)) {
                        setDropTrackId(null)
                      }
                    }}
                    onDrop={(event) => handleDrop(event, track)}
                  >
                    <div className="lane-grid" />
                    {showAutomation && track.automation.volume.length > 0 && (
                      <svg
                        className="lane-automation"
                        viewBox={`0 0 ${totalBeats} 1`}
                        preserveAspectRatio="none"
                        aria-hidden="true"
                      >
                        <polyline points={automationLine(track)} />
                      </svg>
                    )}
                    {track.kind === 'audio' && trackClips.length === 0 && (
                      <div className="lane-empty-hint">
                        <Icon name="upload" size={14} />
                        <span>DROP OR IMPORT AUDIO TO THIS TRACK</span>
                      </div>
                    )}
                    {dropTrackId === track.id && (
                      <div className="lane-drop-overlay">
                        <Icon name="wave" size={16} />
                        <span>DROP AUDIO AT BARS</span>
                      </div>
                    )}
                    {trackClips.map((clip) => (
                      <div
                        key={clip.id}
                        className={`clip${selectedClipId === clip.id ? ' is-selected' : ''}${
                          clip.kind === 'audio' ? ' is-audio' : ''
                        }`}
                        style={
                          {
                            left: clip.start * pxPerBeat,
                            width: Math.max(24, clip.length * pxPerBeat - 2),
                            '--clip-color': clipColor(clip, trackMap.get(clip.trackId)),
                          } as React.CSSProperties
                        }
                        onPointerDown={(event) => startClipDrag(event, clip, index, 'move')}
                        onDoubleClick={(event) => {
                          event.stopPropagation()
                          if (clip.kind === 'midi') onOpenEditor(clip.id)
                          else onSelectClip(clip.id)
                        }}
                        onContextMenu={(event) => {
                          event.preventDefault()
                          event.stopPropagation()
                          onSelectClip(clip.id)
                          onSelectTrack(clip.trackId)
                          setContextMenu({
                            clipId: clip.id,
                            x: Math.min(event.clientX, window.innerWidth - 206),
                            y: Math.min(event.clientY, window.innerHeight - 196),
                          })
                        }}
                        title={`${clip.name} · ${clip.length.toFixed(2)} beats · gain ${formatDb(clip.gain ?? 1)} dB`}
                      >
                        <div className="clip-head">
                          <span className="clip-name">{clip.name}</span>
                          <span className="clip-tag">
                            {clip.kind === 'midi' ? `${(clip as MidiClip).notes.length} NOTES` : 'AUDIO'}
                          </span>
                        </div>
                        <div className="clip-body">
                          {clip.kind === 'midi' ? (
                            <MiniNotes clip={clip} />
                          ) : (
                            <Waveform peaks={clip.peaks} />
                          )}
                        </div>
                        {(clip.fadeIn ?? 0) > 0 && (
                          <span
                            className="clip-fade clip-fade-in"
                            style={{ width: `${Math.min(60, ((clip.fadeIn ?? 0) / clip.length) * 100)}%` }}
                            aria-hidden="true"
                          />
                        )}
                        {(clip.fadeOut ?? 0) > 0 && (
                          <span
                            className="clip-fade clip-fade-out"
                            style={{ width: `${Math.min(60, ((clip.fadeOut ?? 0) / clip.length) * 100)}%` }}
                            aria-hidden="true"
                          />
                        )}
                        {(clip.gain ?? 1) !== 1 && (
                          <span className="clip-gain-badge">
                            {formatDb(clip.gain ?? 1)} dB
                          </span>
                        )}
                        <div
                          className="clip-resize"
                          onPointerDown={(event) => startClipDrag(event, clip, index, 'resize')}
                          aria-hidden="true"
                        />
                      </div>
                    ))}
                    <div className="lane-playhead" style={{ left: 'var(--playhead-x)' }} />
                  </div>
                </div>
              )
            })}
          </div>

          <div className="arranger-footer" style={{ width: HEADER_WIDTH + contentWidth }}>
            <div className="footer-spacer" style={{ width: HEADER_WIDTH }} />
            <div className="footer-ruler" style={{ width: contentWidth }}>
              <span>END</span>
            </div>
          </div>
        </div>
      </div>

      {trackMenu &&
        (() => {
          const index = project.tracks.findIndex((track) => track.id === trackMenu.trackId)
          const menuTrack = project.tracks[index]
          if (!menuTrack) return null
          return (
            <div
              className="clip-context-menu track-context-menu"
              style={{ left: trackMenu.x, top: trackMenu.y }}
              onPointerDown={(event) => event.stopPropagation()}
              role="menu"
            >
              <div className="context-menu-heading">
                <span style={{ background: menuTrack.color }} />
                <strong>{menuTrack.name}</strong>
              </div>
              <button
                type="button"
                role="menuitem"
                onClick={() => {
                  onDuplicateTrack(menuTrack.id)
                  setTrackMenu(null)
                }}
              >
                <Icon name="copy" size={13} />
                <span>Duplicate track</span>
              </button>
              <button
                type="button"
                role="menuitem"
                disabled={index <= 0}
                onClick={() => {
                  onMoveTrack(menuTrack.id, -1)
                  setTrackMenu(null)
                }}
              >
                <Icon name="chevronDown" size={13} className="rotate-up" />
                <span>Move track up</span>
              </button>
              <button
                type="button"
                role="menuitem"
                disabled={index >= project.tracks.length - 1}
                onClick={() => {
                  onMoveTrack(menuTrack.id, 1)
                  setTrackMenu(null)
                }}
              >
                <Icon name="chevronDown" size={13} />
                <span>Move track down</span>
              </button>
              <div className="context-menu-divider" />
              <button
                type="button"
                role="menuitem"
                className="is-danger"
                onClick={() => {
                  onDeleteTrack(menuTrack.id)
                  setTrackMenu(null)
                }}
              >
                <Icon name="trash" size={13} />
                <span>Delete track</span>
              </button>
            </div>
          )
        })()}

      {contextMenu && contextClip && (
        <div
          className="clip-context-menu"
          style={{ left: contextMenu.x, top: contextMenu.y }}
          onPointerDown={(event) => event.stopPropagation()}
          role="menu"
        >
          <div className="context-menu-heading">
            <span style={{ background: trackMap.get(contextClip.trackId)?.color }} />
            <strong>{contextClip.name}</strong>
          </div>
          {contextClip.kind === 'midi' && (
            <button
              type="button"
              role="menuitem"
              onClick={() => {
                onOpenEditor(contextMenu.clipId)
                setContextMenu(null)
              }}
            >
              <Icon name="piano" size={13} />
              <span>Open piano roll</span>
              <kbd>Enter</kbd>
            </button>
          )}
          <button
            type="button"
            role="menuitem"
            onClick={() => {
              onSplitClip()
              setContextMenu(null)
            }}
          >
            <Icon name="scissors" size={13} />
            <span>Split at playhead</span>
            <kbd>S</kbd>
          </button>
          <button
            type="button"
            role="menuitem"
            onClick={() => {
              onDuplicateClip()
              setContextMenu(null)
            }}
          >
            <Icon name="copy" size={13} />
            <span>Duplicate</span>
            <kbd>⌘D</kbd>
          </button>
          <div className="context-menu-divider" />
          <button
            type="button"
            role="menuitem"
            className="is-danger"
            onClick={() => {
              onDeleteClip(contextMenu.clipId)
              setContextMenu(null)
            }}
          >
            <Icon name="trash" size={13} />
            <span>Delete clip</span>
            <kbd>Del</kbd>
          </button>
        </div>
      )}
    </section>
  )
}

export const trackColors = TRACK_COLORS
