import { useEffect, useRef } from 'react'
import { audioEngine } from '../audio/engine'
import type { Project, SaveStatus } from '../types'
import { Icon } from './Icon'

interface TransportProps {
  project: Project
  playing: boolean
  recording: boolean
  playhead: number
  onPlay: () => void
  onStop: () => void
  onRecord: () => void
  onReturnToZero: () => void
  onNameChange: (name: string) => void
  onBpmChange: (bpm: number) => void
  onToggleLoop: () => void
  onToggleMetronome: () => void
  onImport: () => void
  onExport: () => void
  onShowShortcuts: () => void
  onOpenSettings: () => void
  exporting: boolean
  tickResolution: number
  saveStatus: SaveStatus
}

function TransportClock({
  playing,
  playhead,
  bpm,
  beatsPerBar,
  tickResolution,
}: {
  playing: boolean
  playhead: number
  bpm: number
  beatsPerBar: number
  tickResolution: number
}) {
  const barsRef = useRef<HTMLSpanElement>(null)
  const beatsRef = useRef<HTMLSpanElement>(null)
  const ticksRef = useRef<HTMLSpanElement>(null)
  const timeRef = useRef<HTMLSpanElement>(null)

  useEffect(() => {
    let frame = 0
    let last = 0

    const draw = (timestamp: number) => {
      const beat = playing ? audioEngine.getPosition() : playhead
      if (timestamp - last > 28 || !playing) {
        last = timestamp
        const absolute = Math.max(0, beat)
        const bar = Math.floor(absolute / beatsPerBar) + 1
        const beatInBar = Math.floor(absolute % beatsPerBar) + 1
        const tick = Math.floor((absolute % 1) * tickResolution)
        const seconds = absolute * (60 / bpm)
        const minutes = Math.floor(seconds / 60)
        const secs = Math.floor(seconds % 60)
        const centis = Math.floor((seconds % 1) * 100)

        if (barsRef.current) barsRef.current.textContent = String(bar).padStart(3, '0')
        if (beatsRef.current) beatsRef.current.textContent = String(beatInBar).padStart(2, '0')
        if (ticksRef.current) {
          ticksRef.current.textContent = String(tick).padStart(tickResolution > 100 ? 3 : 2, '0')
        }
        if (timeRef.current) {
          timeRef.current.textContent = `${minutes}:${String(secs).padStart(2, '0')}.${String(centis).padStart(2, '0')}`
        }
      }
      if (playing) frame = requestAnimationFrame(draw)
    }

    draw(0)
    if (playing) frame = requestAnimationFrame(draw)
    return () => cancelAnimationFrame(frame)
  }, [playing, playhead, bpm, beatsPerBar, tickResolution])

  return (
    <div className="transport-clock" aria-label="Playhead position">
      <div className="clock-main">
        <span className="clock-label">BAR</span>
        <span ref={barsRef} className="clock-bars">001</span>
        <span className="clock-dot">·</span>
        <span ref={beatsRef} className="clock-beats">01</span>
        <span className="clock-dot">·</span>
        <span ref={ticksRef} className="clock-ticks">00</span>
      </div>
      <div className="clock-time">
        <span className="clock-label">TIME</span>
        <span ref={timeRef}>0:00.00</span>
      </div>
    </div>
  )
}

export function Transport({
  project,
  playing,
  recording,
  playhead,
  onPlay,
  onStop,
  onRecord,
  onReturnToZero,
  onNameChange,
  onBpmChange,
  onToggleLoop,
  onToggleMetronome,
  onImport,
  onExport,
  onShowShortcuts,
  onOpenSettings,
  exporting,
  tickResolution,
  saveStatus,
}: TransportProps) {
  return (
    <header className="topbar">
      <div className="brand-block">
        <div className="brand-mark" aria-hidden="true">
          <span />
          <span />
          <span />
          <span />
        </div>
        <div className="brand-text">
          <div className="brand-name">
            TANDEM<span>.</span>
          </div>
          <div className="brand-sub">HYBRID WORKSTATION</div>
        </div>
        <div className="brand-divider" />
        <label className="project-name">
          <span className="project-eyebrow">
            SESSION
            <span className={`project-save-state is-${saveStatus}`}>
              {saveStatus === 'loading'
                ? 'RESTORING'
                : saveStatus === 'saving'
                  ? 'SAVING'
                  : saveStatus === 'error'
                    ? 'SESSION ONLY'
                    : saveStatus === 'off'
                      ? 'AUTOSAVE OFF'
                      : 'SAVED LOCALLY'}
            </span>
          </span>
          <input
            value={project.name}
            onChange={(event) => onNameChange(event.target.value)}
            aria-label="Project name"
            spellCheck={false}
          />
        </label>
      </div>

      <div className="transport">
        <div className="transport-buttons">
          <button
            type="button"
            className="transport-button"
            onClick={onReturnToZero}
            title="Return to start (Home)"
            aria-label="Return to start"
          >
            <Icon name="rewind" size={17} />
          </button>
          <button
            type="button"
            className={`transport-button play-button${playing ? ' is-playing' : ''}`}
            onClick={onPlay}
            title={playing ? 'Pause (Space)' : 'Play (Space)'}
            aria-label={playing ? 'Pause' : 'Play'}
            aria-pressed={playing}
          >
            <Icon name={playing ? 'pause' : 'play'} size={20} />
          </button>
          <button
            type="button"
            className="transport-button"
            onClick={onStop}
            title="Stop (Space)"
            aria-label="Stop"
          >
            <Icon name="stop" size={16} />
          </button>
          <button
            type="button"
            className={`transport-button record-button${recording ? ' is-recording' : ''}`}
            onClick={onRecord}
            title="Record from microphone (R)"
            aria-label={recording ? 'Stop recording' : 'Record'}
            aria-pressed={recording}
          >
            <Icon name="record" size={15} />
          </button>
        </div>

        <TransportClock
          playing={playing}
          playhead={playhead}
          bpm={project.bpm}
          beatsPerBar={project.beatsPerBar}
          tickResolution={tickResolution}
        />

        <div className="transport-toggles">
          <button
            type="button"
            className={`pill-toggle${project.loopEnabled ? ' is-active' : ''}`}
            onClick={onToggleLoop}
            title="Toggle loop"
            aria-label="Toggle loop"
            aria-pressed={project.loopEnabled}
          >
            <Icon name="loop" size={15} />
            <span>LOOP</span>
          </button>
          <button
            type="button"
            className={`pill-toggle${project.metronome ? ' is-active' : ''}`}
            onClick={onToggleMetronome}
            title="Toggle metronome"
            aria-label="Toggle metronome"
            aria-pressed={project.metronome}
          >
            <Icon name="metronome" size={15} />
            <span>CLICK</span>
          </button>
        </div>
      </div>

      <div className="topbar-actions">
        <div className="tempo-block">
          <span className="tempo-label">TEMPO</span>
          <div className="tempo-input-row">
            <input
              type="number"
              className="tempo-input"
              value={project.bpm}
              min={40}
              max={240}
              onChange={(event) => {
                const value = Number(event.target.value)
                if (Number.isFinite(value)) onBpmChange(Math.min(240, Math.max(40, value)))
              }}
              aria-label="Tempo in beats per minute"
            />
            <span className="tempo-unit">BPM</span>
          </div>
          <span className="time-signature">4 / 4</span>
        </div>
        <button type="button" className="import-button" onClick={onImport}>
          <Icon name="upload" size={15} />
          <span>IMPORT AUDIO</span>
        </button>
        <button
          type="button"
          className={`import-button export-button${exporting ? ' is-busy' : ''}`}
          onClick={onExport}
          disabled={exporting}
          title="Export the full arrangement as a WAV file"
        >
          <Icon name={exporting ? 'wave' : 'download'} size={15} />
          <span>{exporting ? 'RENDERING' : 'EXPORT WAV'}</span>
        </button>
        <button
          type="button"
          className="help-button settings-button"
          onClick={onOpenSettings}
          title="Preferences ( , )"
          aria-label="Open preferences"
        >
          <Icon name="settings" size={16} />
        </button>
        <button
          type="button"
          className="help-button"
          onClick={onShowShortcuts}
          title="Keyboard shortcuts"
          aria-label="Show keyboard shortcuts"
        >
          <Icon name="help" size={16} />
          <span>?</span>
        </button>
      </div>
    </header>
  )
}
