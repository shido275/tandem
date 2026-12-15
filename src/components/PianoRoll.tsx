import { useEffect, useRef, useState } from 'react'
import type { ClipUpdate, MidiClip, Note, Project } from '../types'
import { uid } from '../lib/id'
import { Icon } from './Icon'

const MIN_PITCH = 36
const MAX_PITCH = 84
const ROW_HEIGHT = 15
const PITCHES = Array.from({ length: MAX_PITCH - MIN_PITCH + 1 }, (_, index) => MAX_PITCH - index)
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
const BLACK_KEYS = new Set([1, 3, 6, 8, 10])

interface PianoRollProps {
  project: Project
  clip: MidiClip | null
  baseOctave: number
  onUpdateClip: (id: string, patch: ClipUpdate) => void
  onDeleteClip: (id: string) => void
}

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function noteName(pitch: number, baseOctave = 4): string {
  return `${NOTE_NAMES[pitch % 12]}${Math.floor(pitch / 12) - 1 + (baseOctave - 4)}`
}

function snapTo(value: number, unit: number): number {
  if (unit <= 0) return value
  return Math.round(value / unit) * unit
}

export function PianoRoll({
  project,
  clip,
  baseOctave,
  onUpdateClip,
  onDeleteClip,
}: PianoRollProps) {
  const [selectedNoteId, setSelectedNoteId] = useState<string | null>(null)
  const gridRef = useRef<HTMLDivElement>(null)
  const scrollRef = useRef<HTMLDivElement>(null)
  const dragCleanup = useRef<(() => void) | null>(null)

  const track = clip ? project.tracks.find((item) => item.id === clip.trackId) : undefined
  const selectedNote = clip?.notes.find((note) => note.id === selectedNoteId) ?? null
  const snapUnit = project.snap
  const noteCount = clip?.notes.length ?? 0

  useEffect(() => {
    setSelectedNoteId(null)
    if (!clip || !scrollRef.current) return
    const pitches = clip.notes.map((note) => note.pitch)
    const center = pitches.length > 0 ? (Math.min(...pitches) + Math.max(...pitches)) / 2 : 60
    const body = scrollRef.current
    const frame = requestAnimationFrame(() => {
      body.scrollTop = Math.max(
        0,
        (MAX_PITCH - center) * ROW_HEIGHT - body.clientHeight / 2 + ROW_HEIGHT / 2,
      )
    })
    return () => cancelAnimationFrame(frame)
  }, [clip?.id])

  useEffect(
    () => () => {
      dragCleanup.current?.()
    },
    [],
  )

  useEffect(() => {
    if (!clip) return
    const onKeyDown = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement | null
      if (target && ['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName)) return
      if ((event.key === 'Delete' || event.key === 'Backspace') && selectedNoteId) {
        event.preventDefault()
        onUpdateClip(clip.id, { notes: clip.notes.filter((note) => note.id !== selectedNoteId) })
        setSelectedNoteId(null)
      }
    }
    window.addEventListener('keydown', onKeyDown)
    return () => window.removeEventListener('keydown', onKeyDown)
  }, [clip, selectedNoteId, onUpdateClip])

  if (!clip) {
    return (
      <div className="editor-empty">
        <div className="empty-illustration">
          <Icon name="piano" size={30} />
          <span className="empty-wave" />
        </div>
        <h3>Nothing in the editor</h3>
        <p>Double-click any MIDI clip in the arrangement to open its piano roll.</p>
        <div className="empty-hints">
          <span>
            <kbd>DOUBLE-CLICK</kbd> add notes
          </span>
          <span>
            <kbd>DRAG</kbd> move notes
          </span>
          <span>
            <kbd>DEL</kbd> remove
          </span>
        </div>
      </div>
    )
  }

  const updateNotes = (notes: Note[]) => onUpdateClip(clip.id, { notes })
  const replaceNote = (id: string, patch: Partial<Note>, base: Note[] = clip.notes) => {
    updateNotes(base.map((note) => (note.id === id ? { ...note, ...patch } : note)))
  }

  const startNoteDrag = (
    event: React.PointerEvent<HTMLElement>,
    note: Note,
    mode: 'move' | 'resize',
  ) => {
    if (event.button !== 0) return
    event.preventDefault()
    event.stopPropagation()
    setSelectedNoteId(note.id)
    const grid = gridRef.current
    if (!grid) return
    const rect = grid.getBoundingClientRect()
    const startX = event.clientX
    const startY = event.clientY
    const baseNotes = clip.notes
    const original = { ...note }

    const move = (moveEvent: PointerEvent) => {
      const deltaBeats = ((moveEvent.clientX - startX) / rect.width) * clip.length
      if (mode === 'resize') {
        const minimum = snapUnit > 0 ? snapUnit : 0.125
        const length = clamp(
          snapTo(original.length + deltaBeats, snapUnit),
          minimum,
          clip.length - original.start,
        )
        replaceNote(note.id, { length }, baseNotes)
        return
      }
      const start = clamp(
        snapTo(original.start + deltaBeats, snapUnit),
        0,
        Math.max(0, clip.length - original.length),
      )
      const pitchDelta = -Math.round((moveEvent.clientY - startY) / ROW_HEIGHT)
      const pitch = clamp(original.pitch + pitchDelta, MIN_PITCH, MAX_PITCH)
      replaceNote(note.id, { start, pitch }, baseNotes)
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

  const addNote = (event: React.MouseEvent<HTMLDivElement>) => {
    if (event.button !== 0) return
    const grid = gridRef.current
    if (!grid) return
    const rect = grid.getBoundingClientRect()
    const rawBeat = ((event.clientX - rect.left) / rect.width) * clip.length
    const start = clamp(snapTo(rawBeat, snapUnit), 0, Math.max(0, clip.length - 0.25))
    const row = Math.floor((event.clientY - rect.top) / ROW_HEIGHT)
    const pitch = clamp(MAX_PITCH - row, MIN_PITCH, MAX_PITCH)
    const length = Math.min(
      Math.max(snapUnit || 0.25, 0.5),
      Math.max(0.25, clip.length - start),
    )
    const note: Note = {
      id: uid('note'),
      pitch,
      start,
      length,
      velocity: 96,
    }
    updateNotes([...clip.notes, note])
    setSelectedNoteId(note.id)
  }

  const deleteSelected = () => {
    if (!selectedNoteId) return
    updateNotes(clip.notes.filter((note) => note.id !== selectedNoteId))
    setSelectedNoteId(null)
  }

  const quantize = () => {
    const unit = snapUnit > 0 ? snapUnit : 0.25
    const next = clip.notes.map((note) => {
      const start = clamp(Math.round(note.start / unit) * unit, 0, clip.length - 0.125)
      const length = Math.max(
        unit,
        Math.round(note.length / unit) * unit,
      )
      return {
        ...note,
        start,
        length: Math.min(length, clip.length - start),
      }
    })
    updateNotes(next)
  }

  const humanize = () => {
    const timing = snapUnit > 0 ? snapUnit * 0.2 : 0.035
    const next = clip.notes.map((note) => ({
      ...note,
      start: clamp(
        note.start + (Math.random() - 0.5) * timing * 2,
        0,
        Math.max(0, clip.length - 0.0625),
      ),
      velocity: clamp(Math.round(note.velocity + (Math.random() - 0.5) * 18), 1, 127),
    }))
    updateNotes(next)
  }

  const transpose = (delta: number) => {
    const next = clip.notes.map((note) => ({
      ...note,
      pitch: clamp(note.pitch + delta, MIN_PITCH, MAX_PITCH),
    }))
    updateNotes(next)
  }

  const selectedPitch = selectedNote ? noteName(selectedNote.pitch, baseOctave) : '—'

  return (
    <div className="piano-roll">
      <div className="editor-toolbar">
        <div className="editor-title">
          <Icon name="piano" size={15} />
          <span>PIANO ROLL</span>
          <span className="editor-count">{noteCount} NOTES</span>
        </div>
        <input
          className="clip-name-input"
          value={clip.name}
          onChange={(event) => onUpdateClip(clip.id, { name: event.target.value })}
          aria-label="Clip name"
          spellCheck={false}
        />
        <div className="editor-selection">
          {selectedNote ? (
            <>
              <span className="note-readout">{selectedPitch}</span>
              <label className="velocity-control">
                <span>VEL</span>
                <input
                  type="range"
                  min={1}
                  max={127}
                  value={selectedNote.velocity}
                  onChange={(event) =>
                    replaceNote(selectedNote.id, { velocity: Number(event.target.value) })
                  }
                  aria-label="Note velocity"
                />
                <span className="velocity-value">{selectedNote.velocity}</span>
              </label>
            </>
          ) : (
            <span className="editor-hint">Double-click the grid to add a note</span>
          )}
        </div>
        <div className="editor-actions">
          <button type="button" className="small-action" onClick={quantize} title="Quantize all notes to grid">
            <Icon name="magnet" size={13} />
            <span>QUANTIZE</span>
          </button>
          <button
            type="button"
            className="small-action"
            onClick={humanize}
            title="Humanize timing and velocity"
          >
            <Icon name="spark" size={13} />
            <span>HUMANIZE</span>
          </button>
          <button
            type="button"
            className="icon-action octave-action"
            onClick={() => transpose(-12)}
            title="Transpose all notes down one octave"
            aria-label="Transpose down one octave"
          >
            −12
          </button>
          <button
            type="button"
            className="icon-action octave-action"
            onClick={() => transpose(12)}
            title="Transpose all notes up one octave"
            aria-label="Transpose up one octave"
          >
            +12
          </button>
          <button
            type="button"
            className="icon-action"
            onClick={deleteSelected}
            disabled={!selectedNote}
            title="Delete selected note"
            aria-label="Delete selected note"
          >
            <Icon name="trash" size={14} />
          </button>
          <button
            type="button"
            className="icon-action danger"
            onClick={() => onDeleteClip(clip.id)}
            title="Delete clip"
            aria-label="Delete clip"
          >
            <Icon name="x" size={14} />
          </button>
        </div>
      </div>

      <div className="piano-body" ref={scrollRef}>
        <div className="piano-keys" aria-hidden="true">
          {PITCHES.map((pitch) => {
            const black = BLACK_KEYS.has(pitch % 12)
            const label = pitch % 12 === 0 ? noteName(pitch, baseOctave) : ''
            return (
              <div
                key={pitch}
                className={`piano-key${black ? ' is-black' : ''}`}
                style={{ height: ROW_HEIGHT }}
              >
                {label && <span>{label}</span>}
              </div>
            )
          })}
        </div>
        <div
          className="piano-grid"
          ref={gridRef}
          style={
            {
              height: PITCHES.length * ROW_HEIGHT,
              '--note-color': track?.color ?? '#7ea2ff',
              backgroundSize: `${100 / (clip.length * 4)}% 100%, ${100 / clip.length}% 100%`,
            } as React.CSSProperties
          }
          onPointerDown={(event) => {
            if (event.target === event.currentTarget) setSelectedNoteId(null)
          }}
          onDoubleClick={addNote}
        >
          {PITCHES.map((pitch) => (
            <div
              key={pitch}
              className={`pitch-row${BLACK_KEYS.has(pitch % 12) ? ' is-black' : ''}`}
              style={{ top: (MAX_PITCH - pitch) * ROW_HEIGHT, height: ROW_HEIGHT }}
            />
          ))}
          {clip.notes.map((note) => (
            <div
              key={note.id}
              className={`piano-note${note.id === selectedNoteId ? ' is-selected' : ''}`}
              style={{
                left: `${(note.start / clip.length) * 100}%`,
                width: `${Math.max(0.6, (note.length / clip.length) * 100)}%`,
                top: (MAX_PITCH - note.pitch) * ROW_HEIGHT + 1,
                height: ROW_HEIGHT - 2,
                opacity: 0.66 + (note.velocity / 127) * 0.34,
              }}
              onPointerDown={(event) => startNoteDrag(event, note, 'move')}
              onDoubleClick={(event) => event.stopPropagation()}
              onContextMenu={(event) => {
                event.preventDefault()
                event.stopPropagation()
                updateNotes(clip.notes.filter((item) => item.id !== note.id))
              }}
              title={`${noteName(note.pitch, baseOctave)} · drag to move · right-click to remove`}
            >
              <span className="piano-note-label">{noteName(note.pitch, baseOctave)}</span>
              <span
                className="piano-note-resize"
                onPointerDown={(event) => startNoteDrag(event, note, 'resize')}
                aria-hidden="true"
              />
            </div>
          ))}
        </div>
      </div>
    </div>
  )
}
