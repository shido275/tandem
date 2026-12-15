import type { AudioClip, Clip, ClipUpdate, MidiClip, Project, Track } from '../types'
import { Icon } from './Icon'
import { trackColors } from './Timeline'

interface InspectorProps {
  project: Project
  track: Track | undefined
  clip: Clip | null
  onUpdateTrack: (id: string, patch: Partial<Track>) => void
  onUpdateClip: (id: string, patch: ClipUpdate) => void
  onDeleteTrack: (id: string) => void
  onDeleteClip: (id: string) => void
  onOpenAutomation: () => void
  onDuplicateTrack: (id: string) => void
  onMoveTrack: (id: string, direction: -1 | 1) => void
}

function formatHz(value: number): string {
  return value >= 1000 ? `${(value / 1000).toFixed(1)} kHz` : `${Math.round(value)} Hz`
}

function formatDb(value: number): string {
  return `${value > 0 ? '+' : ''}${value.toFixed(1)} dB`
}

function gainDb(value: number): string {
  if (value <= 0.001) return '−∞ dB'
  const db = 20 * Math.log10(value)
  return `${db > 0 ? '+' : ''}${db.toFixed(1)} dB`
}

export function Inspector({
  project,
  track,
  clip,
  onUpdateTrack,
  onUpdateClip,
  onDeleteTrack,
  onDeleteClip,
  onOpenAutomation,
  onDuplicateTrack,
  onMoveTrack,
}: InspectorProps) {
  if (!track) {
    return (
      <aside className="inspector">
        <div className="inspector-head">
          <span>INSPECTOR</span>
        </div>
        <div className="inspector-empty">Select a track to inspect its channel.</div>
      </aside>
    )
  }

  const selectedClip = clip && clip.trackId === track.id ? clip : null
  const trackIndex = project.tracks.findIndex((item) => item.id === track.id) + 1
  const presetLabel = track.kind === 'audio' ? 'AUDIO' : track.preset.toUpperCase()

  return (
    <aside className="inspector" aria-label="Track inspector">
      <div className="inspector-head">
        <span>INSPECTOR</span>
        <span className="inspector-track-number">{String(trackIndex).padStart(2, '0')}</span>
      </div>

      <div className="inspector-scroll">
        <div className="inspector-identity">
          <span className="inspector-color" style={{ background: track.color }} />
          <div className="inspector-identity-text">
            <span className="inspector-eyebrow">{track.kind === 'audio' ? 'AUDIO CHANNEL' : `${presetLabel} INSTRUMENT`}</span>
            <input
              className="inspector-name"
              value={track.name}
              onChange={(event) => onUpdateTrack(track.id, { name: event.target.value })}
              aria-label="Track name"
              spellCheck={false}
            />
          </div>
          <span className={`inspector-status${track.muted ? ' is-off' : ''}`} title={track.muted ? 'Muted' : 'Live'}>
            {track.muted ? 'MUTED' : 'LIVE'}
          </span>
        </div>

        <div className="color-swatches" aria-label="Track color">
          {trackColors.map((color) => (
            <button
              key={color}
              type="button"
              className={`color-swatch${track.color === color ? ' is-active' : ''}`}
              style={{ background: color }}
              onClick={() => onUpdateTrack(track.id, { color })}
              aria-label={`Set track color ${color}`}
            />
          ))}
        </div>

        {selectedClip && (
          <section className="inspector-section clip-section">
            <div className="section-heading">
              <span>SELECTED CLIP</span>
              <span className="section-tag">{selectedClip.kind.toUpperCase()}</span>
            </div>
            <input
              className="inspector-field-input"
              value={selectedClip.name}
              onChange={(event) => onUpdateClip(selectedClip.id, { name: event.target.value })}
              aria-label="Clip name"
              spellCheck={false}
            />
            <div className="clip-facts">
              <div>
                <span>START</span>
                <strong>{selectedClip.start.toFixed(2)}</strong>
              </div>
              <div>
                <span>LENGTH</span>
                <strong>{selectedClip.length.toFixed(2)}</strong>
              </div>
              <div>
                <span>{selectedClip.kind === 'midi' ? 'NOTES' : 'SOURCE'}</span>
                <strong>
                  {selectedClip.kind === 'midi'
                    ? (selectedClip as MidiClip).notes.length
                    : (selectedClip as AudioClip).bufferKey
                      ? 'LOADED'
                      : 'MISSING'}
                </strong>
              </div>
            </div>

            <label className="slider-field clip-control">
              <div className="slider-label">
                <span>CLIP GAIN</span>
                <span>{gainDb(selectedClip.gain ?? 1)}</span>
              </div>
              <input
                type="range"
                min={0}
                max={2}
                step={0.01}
                value={selectedClip.gain ?? 1}
                onChange={(event) =>
                  onUpdateClip(selectedClip.id, { gain: Number(event.target.value) })
                }
                aria-label="Clip gain"
              />
            </label>
            <div className="clip-fade-grid">
              <label className="slider-field clip-control">
                <div className="slider-label">
                  <span>FADE IN</span>
                  <span>{(selectedClip.fadeIn ?? 0).toFixed(2)} b</span>
                </div>
                <input
                  type="range"
                  min={0}
                  max={Math.max(0.25, selectedClip.length / 2)}
                  step={0.0625}
                  value={selectedClip.fadeIn ?? 0}
                  onChange={(event) => {
                    const fadeIn = Number(event.target.value)
                    onUpdateClip(selectedClip.id, {
                      fadeIn,
                      fadeOut: Math.min(selectedClip.fadeOut ?? 0, selectedClip.length - fadeIn),
                    })
                  }}
                  aria-label="Clip fade in"
                />
              </label>
              <label className="slider-field clip-control">
                <div className="slider-label">
                  <span>FADE OUT</span>
                  <span>{(selectedClip.fadeOut ?? 0).toFixed(2)} b</span>
                </div>
                <input
                  type="range"
                  min={0}
                  max={Math.max(0.25, selectedClip.length / 2)}
                  step={0.0625}
                  value={selectedClip.fadeOut ?? 0}
                  onChange={(event) => {
                    const fadeOut = Number(event.target.value)
                    onUpdateClip(selectedClip.id, {
                      fadeOut,
                      fadeIn: Math.min(selectedClip.fadeIn ?? 0, selectedClip.length - fadeOut),
                    })
                  }}
                  aria-label="Clip fade out"
                />
              </label>
            </div>
            <button type="button" className="inspector-delete" onClick={() => onDeleteClip(selectedClip.id)}>
              <Icon name="trash" size={13} />
              DELETE CLIP
            </button>
          </section>
        )}

        <section className="inspector-section">
          <div className="section-heading">
            <span>VOICE</span>
            <span className="section-tag">{track.kind === 'audio' ? 'INPUT' : 'SYNTH'}</span>
          </div>
          {track.kind === 'instrument' ? (
            <label className="field-row">
              <span>INSTRUMENT</span>
              <select
                value={track.preset}
                onChange={(event) =>
                  onUpdateTrack(track.id, { preset: event.target.value as Track['preset'] })
                }
                aria-label="Instrument preset"
              >
                <option value="drums">Drum Machine</option>
                <option value="bass">Sub Bass</option>
                <option value="keys">Night Keys</option>
                <option value="lead">Glass Lead</option>
                <option value="pad">Air Pad</option>
              </select>
            </label>
          ) : (
            <div className="audio-setup">
              <div className="audio-input-row">
                <span className="mic-dot" />
                <span>MIC / INPUT 1</span>
                <span className="input-state">{track.armed ? 'ARMED' : 'STANDBY'}</span>
              </div>
              <button
                type="button"
                className={`arm-track-button${track.armed ? ' is-armed' : ''}`}
                onClick={() => onUpdateTrack(track.id, { armed: !track.armed })}
              >
                <Icon name="record" size={12} />
                {track.armed ? 'DISARM TRACK' : 'ARM FOR RECORDING'}
              </button>
            </div>
          )}
        </section>

        <section className="inspector-section">
          <div className="section-heading">
            <span>LEVEL &amp; SPACE</span>
            <span className="section-tag">POST</span>
          </div>

          <label className="slider-field">
            <div className="slider-label">
              <span>
                VOLUME
                {track.automation.volume.length > 0 && <em className="automated-tag">AUTO</em>}
              </span>
              <span>{Math.round(track.volume * 100)}%</span>
            </div>
            <input
              type="range"
              min={0}
              max={1}
              step={0.01}
              value={track.volume}
              onChange={(event) => onUpdateTrack(track.id, { volume: Number(event.target.value) })}
            />
          </label>

          <label className="slider-field">
            <div className="slider-label">
              <span>
                PAN
                {track.automation.pan.length > 0 && <em className="automated-tag">AUTO</em>}
              </span>
              <span>
                {Math.abs(track.pan) < 0.02 ? 'CENTER' : `${Math.round(Math.abs(track.pan) * 100)} ${track.pan < 0 ? 'L' : 'R'}`}
              </span>
            </div>
            <input
              type="range"
              min={-1}
              max={1}
              step={0.01}
              value={track.pan}
              onChange={(event) => onUpdateTrack(track.id, { pan: Number(event.target.value) })}
            />
          </label>

          <button type="button" className="open-automation-button" onClick={onOpenAutomation}>
            <Icon name="automation" size={13} />
            EDIT AUTOMATION
            <span>{track.automation.volume.length + track.automation.pan.length} POINTS</span>
          </button>

          <label className="slider-field">
            <div className="slider-label">
              <span>LOW-PASS</span>
              <span>{formatHz(track.lowpass)}</span>
            </div>
            <input
              type="range"
              min={180}
              max={18000}
              step={20}
              value={track.lowpass}
              onChange={(event) => onUpdateTrack(track.id, { lowpass: Number(event.target.value) })}
            />
          </label>

          <label className="slider-field">
            <div className="slider-label">
              <span>REVERB SEND</span>
              <span>{Math.round(track.reverbSend * 100)}%</span>
            </div>
            <input
              type="range"
              min={0}
              max={1}
              step={0.01}
              value={track.reverbSend}
              onChange={(event) => onUpdateTrack(track.id, { reverbSend: Number(event.target.value) })}
            />
          </label>
        </section>

        <section className="inspector-section">
          <div className="section-heading">
            <span>CHANNEL STRIP</span>
            <span className="section-tag">INSERT</span>
          </div>

          <div className="eq-bank">
            {(
              [
                ['LOW', 'lowGain'],
                ['MID', 'midGain'],
                ['HIGH', 'highGain'],
              ] as const
            ).map(([label, key]) => (
              <label className="eq-band" key={key}>
                <span>{label}</span>
                <strong>{formatDb(track[key])}</strong>
                <input
                  type="range"
                  min={-15}
                  max={15}
                  step={0.5}
                  value={track[key]}
                  onChange={(event) =>
                    onUpdateTrack(track.id, { [key]: Number(event.target.value) })
                  }
                  aria-label={`${label} equalizer gain`}
                />
              </label>
            ))}
          </div>

          <label className="slider-field">
            <div className="slider-label">
              <span>DRIVE / SATURATION</span>
              <span>{Math.round(track.drive * 100)}%</span>
            </div>
            <input
              type="range"
              min={0}
              max={1}
              step={0.01}
              value={track.drive}
              onChange={(event) => onUpdateTrack(track.id, { drive: Number(event.target.value) })}
            />
          </label>

          <label className="slider-field">
            <div className="slider-label">
              <span>COMPRESSOR</span>
              <span>{Math.round(track.compressor * 100)}%</span>
            </div>
            <input
              type="range"
              min={0}
              max={1}
              step={0.01}
              value={track.compressor}
              onChange={(event) =>
                onUpdateTrack(track.id, { compressor: Number(event.target.value) })
              }
            />
          </label>

          <label className="slider-field">
            <div className="slider-label">
              <span>DELAY SEND</span>
              <span>{Math.round(track.delaySend * 100)}%</span>
            </div>
            <input
              type="range"
              min={0}
              max={1}
              step={0.01}
              value={track.delaySend}
              onChange={(event) =>
                onUpdateTrack(track.id, { delaySend: Number(event.target.value) })
              }
            />
          </label>
        </section>

        <section className="inspector-section routing-section">
          <div className="section-heading">
            <span>ROUTING</span>
            <span className="section-tag">FLOW</span>
          </div>
          <div className="route-row">
            <span className="route-source">{track.kind === 'audio' ? 'INPUT 1' : 'SYNTH VOICE'}</span>
            <span className="route-arrow">→</span>
            <span className="route-destination">DRIVE</span>
          </div>
          <div className="route-row">
            <span className="route-source">DRIVE</span>
            <span className="route-arrow">→</span>
            <span className="route-destination">EQ / COMP</span>
          </div>
          <div className="route-row is-send">
            <span className="route-source">SEND A</span>
            <span className="route-arrow">→</span>
            <span className="route-destination">PLATE REVERB</span>
          </div>
          <div className="route-row is-send">
            <span className="route-source">SEND B</span>
            <span className="route-arrow">→</span>
            <span className="route-destination">TAPE DELAY</span>
          </div>
        </section>

        <div className="inspector-footer">
          <div className="track-tools-row">
            <button
              type="button"
              className="track-move-button"
              onClick={() => onMoveTrack(track.id, -1)}
              disabled={trackIndex <= 1}
              title="Move track up"
              aria-label="Move track up"
            >
              ↑
            </button>
            <button
              type="button"
              className="track-move-button"
              onClick={() => onMoveTrack(track.id, 1)}
              disabled={trackIndex >= project.tracks.length}
              title="Move track down"
              aria-label="Move track down"
            >
              ↓
            </button>
            <button
              type="button"
              className="track-duplicate-button"
              onClick={() => onDuplicateTrack(track.id)}
              title="Duplicate this track and its clips"
            >
              <Icon name="copy" size={12} />
              DUPLICATE TRACK
            </button>
          </div>
          <button type="button" className="inspector-delete" onClick={() => onDeleteTrack(track.id)}>
            <Icon name="trash" size={13} />
            DELETE TRACK
          </button>
          <span className="inspector-version">TANDEM ENGINE 1.1</span>
        </div>
      </div>
    </aside>
  )
}
