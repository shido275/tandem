import { useEffect, useRef, useState } from 'react'
import { audioEngine } from '../audio/engine'
import { uid } from '../lib/id'
import type { AutomationPoint, AutomationTarget, Project, Track } from '../types'
import { Icon } from './Icon'

interface AutomationEditorProps {
  project: Project
  track: Track | undefined
  playhead: number
  onChange: (trackId: string, target: AutomationTarget, points: AutomationPoint[]) => void
  onNotify: (message: string) => void
  onOpenMixer: () => void
}

type DragState = {
  target: AutomationTarget
  pointId: string
  rect: DOMRect
  basePoints: AutomationPoint[]
  remove: () => void
}

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function formatValue(target: AutomationTarget, value: number): string {
  if (target === 'volume') return `${Math.round(value * 100)}%`
  if (Math.abs(value) < 0.02) return 'CENTER'
  return `${Math.round(Math.abs(value) * 100)} ${value < 0 ? 'L' : 'R'}`
}

function yForValue(target: AutomationTarget, value: number): number {
  if (target === 'volume') return (1 - value) * 100
  return (1 - (value + 1) / 2) * 100
}

function valueForRatio(target: AutomationTarget, ratio: number): number {
  if (target === 'volume') return clamp(1 - ratio, 0, 1)
  return clamp(1 - ratio * 2, -1, 1)
}

function defaultForTarget(track: Track, target: AutomationTarget): number {
  return target === 'volume' ? track.volume : track.pan
}

export function AutomationEditor({
  project,
  track,
  playhead,
  onChange,
  onNotify,
  onOpenMixer,
}: AutomationEditorProps) {
  const [selectedPointId, setSelectedPointId] = useState<string | null>(null)
  const dragCleanup = useRef<(() => void) | null>(null)
  const editorRef = useRef<HTMLDivElement>(null)
  const totalBeats = project.bars * project.beatsPerBar

  useEffect(() => {
    const root = editorRef.current
    if (!root) return
    const update = () => {
      const beat = audioEngine.isPlaying ? audioEngine.getPosition() : playhead
      root.querySelectorAll<HTMLElement>('.automation-playhead').forEach((line) => {
        line.style.left = `${(beat / totalBeats) * 100}%`
      })
    }
    update()
    const timer = window.setInterval(update, 50)
    return () => window.clearInterval(timer)
  }, [playhead, totalBeats, track?.id])

  useEffect(
    () => () => {
      dragCleanup.current?.()
    },
    [],
  )

  useEffect(() => {
    setSelectedPointId(null)
  }, [track?.id])

  if (!track) {
    return (
      <div className="editor-empty">
        <div className="empty-illustration">
          <Icon name="automation" size={30} />
          <span className="empty-wave" />
        </div>
        <h3>No track selected</h3>
        <p>Select a track to write volume and pan automation.</p>
        <button type="button" className="small-action" onClick={onOpenMixer}>
          <Icon name="mixer" size={13} />
          BACK TO MIXER
        </button>
      </div>
    )
  }

  const selectedTrack = track

  const snapBeat = (beat: number) => {
    if (project.snap <= 0) return beat
    return Math.round(beat / project.snap) * project.snap
  }

  const addPoint = (
    event: React.PointerEvent<HTMLDivElement>,
    target: AutomationTarget,
  ) => {
    if (event.button !== 0) return
    event.preventDefault()
    event.stopPropagation()
    const rect = event.currentTarget.getBoundingClientRect()
    const beat = clamp(
      snapBeat(((event.clientX - rect.left) / rect.width) * totalBeats),
      0,
      totalBeats,
    )
    const value = valueForRatio(
      target,
      clamp((event.clientY - rect.top) / rect.height, 0, 1),
    )
    const point: AutomationPoint = { id: uid('auto'), beat, value }
    const points = [...selectedTrack.automation[target], point].sort((a, b) => a.beat - b.beat)
    onChange(selectedTrack.id, target, points)
    setSelectedPointId(point.id)
  }

  const startPointDrag = (
    event: React.PointerEvent<HTMLButtonElement>,
    target: AutomationTarget,
    point: AutomationPoint,
    graph: HTMLDivElement | null,
  ) => {
    if (event.button !== 0 || !graph) return
    event.preventDefault()
    event.stopPropagation()
    setSelectedPointId(point.id)
    const rect = graph.getBoundingClientRect()
    const basePoints = selectedTrack.automation[target]

    const move = (moveEvent: PointerEvent) => {
      const beat = clamp(
        snapBeat(((moveEvent.clientX - rect.left) / rect.width) * totalBeats),
        0,
        totalBeats,
      )
      const value = valueForRatio(
        target,
        clamp((moveEvent.clientY - rect.top) / rect.height, 0, 1),
      )
      const next = basePoints
        .map((item) => (item.id === point.id ? { ...item, beat, value } : item))
        .sort((a, b) => a.beat - b.beat)
      onChange(selectedTrack.id, target, next)
    }

    const up = () => {
      window.removeEventListener('pointermove', move)
      window.removeEventListener('pointerup', up)
      dragCleanup.current = null
    }

    dragCleanup.current?.()
    dragCleanup.current = () => {
      window.removeEventListener('pointermove', move)
      window.removeEventListener('pointerup', up)
    }
    window.addEventListener('pointermove', move)
    window.addEventListener('pointerup', up)
  }

  const removePoint = (target: AutomationTarget, id: string) => {
    const next = selectedTrack.automation[target].filter((point) => point.id !== id)
    onChange(selectedTrack.id, target, next)
    if (selectedPointId === id) setSelectedPointId(null)
  }

  const lane = (target: AutomationTarget) => {
    const points = [...selectedTrack.automation[target]].sort((a, b) => a.beat - b.beat)
    const fallback = defaultForTarget(selectedTrack, target)
    const padded =
      points.length > 0
        ? [
            { beat: 0, value: points[0].value },
            ...points,
            { beat: totalBeats, value: points[points.length - 1].value },
          ]
        : [
            { beat: 0, value: fallback },
            { beat: totalBeats, value: fallback },
          ]
    const path = padded
      .map((point) => `${(point.beat / totalBeats) * 100},${yForValue(target, point.value)}`)
      .join(' ')
    const isActive = points.length > 0
    const label = target === 'volume' ? 'VOLUME' : 'PAN'
    const format = (value: number) => formatValue(target, value)

    return (
      <div className={`automation-lane-row target-${target}`} key={target}>
        <div className="automation-lane-meta">
          <div className="automation-lane-heading">
            <span className="automation-color" />
            <div>
              <span className="automation-label">{label}</span>
              <span className={`automation-state${isActive ? ' is-on' : ''}`}>
                {isActive ? `${points.length} POINTS` : 'CLICK TO WRITE'}
              </span>
            </div>
          </div>
          <div className="automation-current">
            <span>CURRENT</span>
            <strong>{format(fallback)}</strong>
          </div>
          <button
            type="button"
            className="automation-clear"
            onClick={() => {
              onChange(selectedTrack.id, target, [])
              onNotify(`${label.toLowerCase()} automation cleared.`)
            }}
            disabled={!isActive}
          >
            CLEAR
          </button>
        </div>
        <div
          className="automation-graph"
          style={
            {
              '--grid-beat': `${100 / totalBeats}%`,
              '--grid-bar': `${100 / project.bars}%`,
            } as React.CSSProperties
          }
          onPointerDown={(event) => addPoint(event, target)}
          role="application"
          aria-label={`${label} automation lane`}
        >
          <svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true">
            <polyline className="automation-path" points={path} />
          </svg>
          {points.map((point) => (
            <button
              key={point.id}
              type="button"
              className={`automation-point${selectedPointId === point.id ? ' is-selected' : ''}`}
              style={{
                left: `${(point.beat / totalBeats) * 100}%`,
                top: `${yForValue(target, point.value)}%`,
              }}
              onPointerDown={(event) =>
                startPointDrag(event, target, point, event.currentTarget.parentElement as HTMLDivElement)
              }
              onContextMenu={(event) => {
                event.preventDefault()
                event.stopPropagation()
                removePoint(target, point.id)
              }}
              title={`${format(point.value)} at beat ${point.beat.toFixed(2)} · drag · right-click to remove`}
            >
              <span />
            </button>
          ))}
          <div
            className="automation-playhead"
            style={{ left: `${(playhead / totalBeats) * 100}%` }}
          />
        </div>
      </div>
    )
  }

  return (
    <div className="automation-editor" ref={editorRef}>
      <div className="automation-toolbar">
        <div className="editor-title">
          <Icon name="automation" size={15} />
          <span>AUTOMATION</span>
          <span className="editor-count">
            {selectedTrack.name.toUpperCase()} · {project.bars} BARS
          </span>
        </div>
        <div className="automation-toolbar-hint">
          Click a lane to add points. Drag points to shape the curve. Right-click a point to remove it.
        </div>
        <div className="automation-toolbar-right">
          <span className="automation-snap">
            <Icon name="magnet" size={12} />
            {project.snap > 0 ? 'SNAP ON' : 'SNAP OFF'}
          </span>
          <button type="button" className="small-action" onClick={onOpenMixer}>
            <Icon name="mixer" size={13} />
            MIXER
          </button>
        </div>
      </div>
      <div className="automation-ruler">
        <span className="automation-ruler-spacer">TRACK AUTOMATION</span>
        <div className="automation-ruler-scale">
          {Array.from({ length: project.bars }, (_, index) => (
            <span
              key={index}
              style={{ left: `${((index * project.beatsPerBar) / totalBeats) * 100}%` }}
            >
              {index + 1}
            </span>
          ))}
        </div>
      </div>
      <div className="automation-lanes">
        {lane('volume')}
        {lane('pan')}
      </div>
    </div>
  )
}
