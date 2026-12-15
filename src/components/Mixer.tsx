import type { Project, Track } from '../types'
import { Icon } from './Icon'
import { Meter } from './Meter'

interface MixerProps {
  project: Project
  selectedTrackId: string
  onSelectTrack: (id: string) => void
  onUpdateTrack: (id: string, patch: Partial<Track>) => void
  onMasterVolume: (volume: number) => void
  onAddTrack: () => void
  limiter: boolean
}

function dbLabel(value: number): string {
  if (value <= 0.001) return '−∞'
  const db = 20 * Math.log10(value)
  return `${db > 0 ? '+' : ''}${db.toFixed(1)}`
}

function panLabel(value: number): string {
  if (Math.abs(value) < 0.02) return 'C'
  return `${Math.round(Math.abs(value) * 100)}${value < 0 ? 'L' : 'R'}`
}

export function Mixer({
  project,
  selectedTrackId,
  onSelectTrack,
  onUpdateTrack,
  onMasterVolume,
  onAddTrack,
  limiter,
}: MixerProps) {
  return (
    <div className="mixer">
      <div className="mixer-topline">
        <div className="mixer-title">
          <Icon name="mixer" size={15} />
          <span>CONSOLE</span>
          <span className="mixer-sub">{project.tracks.length} CHANNELS · MASTER BUS</span>
        </div>
        <div className="mixer-legend">
          <span>POST-FADER METERS</span>
          <span className={`legend-dot${limiter ? '' : ' is-off'}`} />
          <span>{limiter ? 'LIMITER ON' : 'LIMITER OFF'}</span>
        </div>
      </div>

      <div className="mixer-body">
        <div className="channel-scroll">
          {project.tracks.map((track, index) => (
            <div
              key={track.id}
              className={`channel-strip${selectedTrackId === track.id ? ' is-selected' : ''}${
                track.muted ? ' is-muted' : ''
              }`}
              style={{ '--channel-color': track.color } as React.CSSProperties}
              onClick={() => onSelectTrack(track.id)}
            >
              <div className="channel-color" />
              <div className="channel-heading">
                <span className="channel-number">{String(index + 1).padStart(2, '0')}</span>
                <span className="channel-name" title={track.name}>
                  {track.name}
                </span>
                <span className="channel-kind">{track.kind === 'audio' ? 'AUD' : track.preset.toUpperCase()}</span>
              </div>

              <div className="channel-pan">
                <div className="control-label-row">
                  <span>PAN</span>
                  <span>{panLabel(track.pan)}</span>
                </div>
                <input
                  type="range"
                  min={-1}
                  max={1}
                  step={0.01}
                  value={track.pan}
                  onChange={(event) => onUpdateTrack(track.id, { pan: Number(event.target.value) })}
                  className="pan-slider"
                  aria-label={`Pan for ${track.name}`}
                  onClick={(event) => event.stopPropagation()}
                />
              </div>

              <div className="channel-fader-row">
                <div className="fader-wrap">
                  <div className="fader-scale">
                    <span>+6</span>
                    <span>0</span>
                    <span>−12</span>
                    <span>−24</span>
                    <span>−48</span>
                  </div>
                  <input
                    type="range"
                    min={0}
                    max={1}
                    step={0.01}
                    value={track.volume}
                    onChange={(event) => onUpdateTrack(track.id, { volume: Number(event.target.value) })}
                    className="vertical-fader"
                    aria-label={`Volume for ${track.name}`}
                    onClick={(event) => event.stopPropagation()}
                  />
                  <Meter trackId={track.id} />
                </div>
                <span className="channel-db">{dbLabel(track.volume)}</span>
              </div>

              <div className="channel-insert-row" aria-hidden="true">
                <span className={track.lowGain !== 0 || track.midGain !== 0 || track.highGain !== 0 ? 'is-on' : ''}>
                  EQ
                </span>
                <span className={track.compressor > 0.01 ? 'is-on' : ''}>CMP</span>
                <span className={track.delaySend > 0.01 ? 'is-on' : ''}>DLY</span>
                <span className={track.automation.volume.length + track.automation.pan.length > 0 ? 'is-on is-auto' : ''}>
                  AUTO
                </span>
              </div>

              <div className="channel-buttons">
                <button
                  type="button"
                  className={`channel-button${track.muted ? ' is-muted' : ''}`}
                  onClick={(event) => {
                    event.stopPropagation()
                    onUpdateTrack(track.id, { muted: !track.muted })
                  }}
                  aria-label={`Mute ${track.name}`}
                >
                  M
                </button>
                <button
                  type="button"
                  className={`channel-button${track.soloed ? ' is-solo' : ''}`}
                  onClick={(event) => {
                    event.stopPropagation()
                    onUpdateTrack(track.id, { soloed: !track.soloed })
                  }}
                  aria-label={`Solo ${track.name}`}
                >
                  S
                </button>
                {track.kind === 'audio' ? (
                  <button
                    type="button"
                    className={`channel-button${track.armed ? ' is-armed' : ''}`}
                    onClick={(event) => {
                      event.stopPropagation()
                      onUpdateTrack(track.id, { armed: !track.armed })
                    }}
                    aria-label={`Arm ${track.name} for recording`}
                  >
                    R
                  </button>
                ) : (
                  <button
                    type="button"
                    className="channel-button channel-icon-button"
                    onClick={(event) => {
                      event.stopPropagation()
                      onSelectTrack(track.id)
                    }}
                    aria-label={`Edit ${track.name}`}
                    title="Edit track"
                  >
                    <Icon name="sliders" size={12} />
                  </button>
                )}
              </div>
            </div>
          ))}

          <button type="button" className="add-channel" onClick={onAddTrack}>
            <span className="add-channel-icon">
              <Icon name="plus" size={16} />
            </span>
            <span>ADD TRACK</span>
          </button>
        </div>

        <div className="master-strip">
          <div className="master-badge">
            <span>MASTER</span>
            <span className="master-led" />
          </div>
          <div className="master-fader-row">
            <div className="master-fader-column">
              <span className="master-scale-label">OUT</span>
              <input
                type="range"
                min={0}
                max={1}
                step={0.01}
                value={project.masterVolume}
                onChange={(event) => onMasterVolume(Number(event.target.value))}
                className="vertical-fader master"
                aria-label="Master volume"
              />
            </div>
            <Meter master />
          </div>
          <span className="master-db">{dbLabel(project.masterVolume)} dB</span>
          <div className="master-meter-labels">
            <span>L</span>
            <span>R</span>
          </div>
          <div className="master-bus-label">
            <Icon name="headphones" size={13} />
            <span>MAIN OUT</span>
          </div>
        </div>
      </div>
    </div>
  )
}
