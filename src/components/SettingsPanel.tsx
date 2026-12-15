import { useEffect, useState } from 'react'
import type { CSSProperties, ReactNode } from 'react'
import { audioEngine } from '../audio/engine'
import {
  defaultPreferences,
  preferenceStorageKey,
  trackColorChoices,
  type NewTrackPreset,
  type Preferences,
} from '../lib/preferences'
import type { Project, SaveStatus } from '../types'
import { Icon } from './Icon'

interface SettingsPanelProps {
  project: Project
  preferences: Preferences
  saveStatus: SaveStatus
  onUpdate: (patch: Partial<Preferences>) => void
  onBarsChange: (bars: number) => void
  onSnapChange: (snap: number) => void
  onResetSession: () => void
  onShowShortcuts: () => void
  onClose: () => void
}

interface PageDef {
  id: string
  label: string
  summary: string
  advanced?: boolean
}

interface GroupDef {
  id: string
  label: string
  pages: PageDef[]
}

const GROUPS: GroupDef[] = [
  {
    id: 'audio',
    label: 'Audio',
    pages: [
      {
        id: 'audio-devices',
        label: 'Devices',
        summary: 'Audio driver and the devices used for playback and recording.',
      },
      {
        id: 'audio-driver',
        label: 'Driver Settings',
        summary: 'Timing masters, mixing engine and the master bus limiter.',
      },
      {
        id: 'audio-playback',
        label: 'Playback and Recording',
        summary: 'How the audio engine behaves during playback and recording.',
      },
      {
        id: 'audio-profiles',
        label: 'Audio Profiles',
        advanced: true,
        summary: 'The active audio profile and its live engine values.',
      },
      {
        id: 'audio-config',
        label: 'Configuration File',
        advanced: true,
        summary: 'The audio configuration Tandem uses in this browser.',
      },
      {
        id: 'audio-sync',
        label: 'Sync and Caching',
        advanced: true,
        summary: 'Buffering, latency and offline rendering.',
      },
    ],
  },
  {
    id: 'midi',
    label: 'MIDI',
    pages: [
      {
        id: 'midi-devices',
        label: 'Devices',
        summary: 'MIDI inputs and outputs that Tandem can use.',
      },
      {
        id: 'midi-playback',
        label: 'Playback and Recording',
        summary: 'MIDI recording filters and playback options.',
      },
      {
        id: 'midi-instruments',
        label: 'Instruments',
        summary: 'The instrument that new instrument tracks start with.',
      },
      {
        id: 'midi-control',
        label: 'Control Surfaces',
        summary: 'Hardware controllers connected to Tandem.',
      },
      {
        id: 'midi-drummap',
        label: 'Drum Map Manager',
        advanced: true,
        summary: 'The drum map that the drum instrument follows.',
      },
    ],
  },
  {
    id: 'file',
    label: 'File',
    pages: [
      {
        id: 'file-folders',
        label: 'Folder Locations',
        summary: 'Where Tandem keeps sessions, audio and exports.',
      },
      {
        id: 'file-audio-data',
        label: 'Audio Data',
        summary: 'Render format for WAV export and the recorded take format.',
      },
      {
        id: 'file-vst',
        label: 'VST Settings',
        summary: 'Plug-in hosting and the built-in instrument list.',
      },
      {
        id: 'file-init',
        label: 'Initialization File',
        advanced: true,
        summary: 'Local storage names used by this build.',
      },
      {
        id: 'file-advanced',
        label: 'Advanced',
        advanced: true,
        summary: 'Autosave timing and local session data.',
      },
    ],
  },
  {
    id: 'project',
    label: 'Project',
    pages: [
      {
        id: 'project-record',
        label: 'Record',
        summary: 'Recording mode and the length of the arrangement.',
      },
      {
        id: 'project-midi',
        label: 'MIDI',
        summary: 'Tempo and time signature of the open project.',
      },
      {
        id: 'project-metronome',
        label: 'Metronome',
        summary: 'Click sound, level and when the metronome plays.',
      },
      {
        id: 'project-audiosnap',
        label: 'AudioSnap',
        summary: 'Time stretching of audio clips.',
      },
      {
        id: 'project-clock',
        label: 'Clock',
        advanced: true,
        summary: 'Clock source and tick resolution.',
      },
      {
        id: 'project-surround',
        label: 'Surround',
        advanced: true,
        summary: 'Output channel format.',
      },
    ],
  },
  {
    id: 'customization',
    label: 'Customization',
    pages: [
      {
        id: 'display',
        label: 'Display',
        summary: 'Note naming, automation overlay and language.',
      },
      {
        id: 'themes',
        label: 'Themes',
        summary: 'Accent color, density and background of the workstation.',
      },
      {
        id: 'colors',
        label: 'Colors',
        advanced: true,
        summary: 'Default color for new tracks.',
      },
      {
        id: 'nudge',
        label: 'Nudge',
        advanced: true,
        summary: 'How far the N keys move the selected clip.',
      },
      {
        id: 'snap',
        label: 'Snap to Grid',
        advanced: true,
        summary: 'Grid unit used by clips, notes and the timeline.',
      },
      {
        id: 'editing',
        label: 'Editing',
        advanced: true,
        summary: 'New clip length and the fade made by a split.',
      },
      {
        id: 'keyboard',
        label: 'Keyboard Shortcuts',
        advanced: true,
        summary: 'Shortcut reference for the workstation.',
      },
      {
        id: 'meter',
        label: 'Audio Meter',
        advanced: true,
        summary: 'Scale of the channel and master meters.',
      },
      {
        id: 'analytics',
        label: 'Analytics',
        summary: 'Usage data collection.',
      },
    ],
  },
]

const PAGE_KEYS: Record<string, Array<keyof Preferences>> = {
  'audio-driver': ['limiter'],
  'audio-playback': ['suspendWhenHidden'],
  'file-audio-data': ['exportSampleRate', 'exportBitDepth'],
  'file-advanced': ['autosave', 'autosaveSeconds'],
  'project-metronome': [
    'metronomeLevel',
    'metronomeSound',
    'metronomeAccent',
    'metronomePlayback',
    'metronomeRecord',
  ],
  display: ['baseOctave', 'showAutomation'],
  themes: ['accent', 'density', 'wallpaper'],
  colors: ['defaultTrackColor'],
  nudge: ['nudgeBeats'],
  editing: ['newClipBeats', 'splitFadeMs'],
  'project-clock': ['tickResolution'],
  'midi-instruments': ['defaultPreset'],
}

const ACCENTS: Array<{ id: Preferences['accent']; label: string; color: string }> = [
  { id: 'teal', label: 'Mint', color: '#68ddc5' },
  { id: 'blue', label: 'Sky', color: '#86a8ff' },
  { id: 'amber', label: 'Amber', color: '#f0b35f' },
  { id: 'violet', label: 'Violet', color: '#c49bff' },
]

const PRESET_LABELS: Record<NewTrackPreset, string> = {
  drums: 'Drums',
  bass: 'Bass',
  keys: 'Keys',
  lead: 'Lead',
  pad: 'Pad',
}

function Switch({
  checked,
  label,
  onChange,
  disabled,
}: {
  checked: boolean
  label: string
  onChange: (value: boolean) => void
  disabled?: boolean
}) {
  return (
    <button
      type="button"
      className={`prefs-switch${checked ? ' is-on' : ''}`}
      role="switch"
      aria-checked={checked}
      aria-label={label}
      disabled={disabled}
      onClick={() => onChange(!checked)}
    >
      <span />
    </button>
  )
}

function ToggleRow({
  label,
  hint,
  checked,
  onChange,
}: {
  label: string
  hint?: string
  checked: boolean
  onChange: (value: boolean) => void
}) {
  return (
    <div className="prefs-row">
      <div className="prefs-row-text">
        <span className="prefs-row-label">{label}</span>
        {hint && <span className="prefs-row-hint">{hint}</span>}
      </div>
      <Switch checked={checked} label={label} onChange={onChange} />
    </div>
  )
}

function Segment<T extends string | number>({
  value,
  options,
  onChange,
  label,
}: {
  value: T
  options: Array<{ value: T; label: string }>
  onChange: (value: T) => void
  label: string
}) {
  return (
    <div className="prefs-segment" role="group" aria-label={label}>
      {options.map((option) => (
        <button
          key={String(option.value)}
          type="button"
          className={option.value === value ? 'is-active' : ''}
          aria-pressed={option.value === value}
          onClick={() => onChange(option.value)}
        >
          {option.label}
        </button>
      ))}
    </div>
  )
}

function SegmentRow<T extends string | number>({
  label,
  hint,
  value,
  options,
  onChange,
}: {
  label: string
  hint?: string
  value: T
  options: Array<{ value: T; label: string }>
  onChange: (value: T) => void
}) {
  return (
    <div className="prefs-row">
      <div className="prefs-row-text">
        <span className="prefs-row-label">{label}</span>
        {hint && <span className="prefs-row-hint">{hint}</span>}
      </div>
      <Segment value={value} options={options} onChange={onChange} label={label} />
    </div>
  )
}

function Info({ label, value }: { label: string; value: string }) {
  return (
    <div className="prefs-row">
      <div className="prefs-row-text">
        <span className="prefs-row-label">{label}</span>
      </div>
      <span className="prefs-value">{value}</span>
    </div>
  )
}

function SliderRow({
  label,
  hint,
  value,
  min,
  max,
  step,
  display,
  onChange,
  disabled,
}: {
  label: string
  hint?: string
  value: number
  min: number
  max: number
  step: number
  display: string
  onChange: (value: number) => void
  disabled?: boolean
}) {
  return (
    <div className="prefs-row is-stacked">
      <div className="prefs-row-text">
        <span className="prefs-row-label">{label}</span>
        {hint && <span className="prefs-row-hint">{hint}</span>}
      </div>
      <div className="prefs-slider">
        <input
          type="range"
          min={min}
          max={max}
          step={step}
          value={value}
          disabled={disabled}
          aria-label={label}
          onChange={(event) => onChange(Number(event.target.value))}
        />
        <span>{display}</span>
      </div>
    </div>
  )
}

function Section({ title, children }: { title: string; children: ReactNode }) {
  return (
    <section className="prefs-section">
      <div className="prefs-section-head">{title}</div>
      <div className="prefs-section-body">{children}</div>
    </section>
  )
}

export function SettingsPanel({
  project,
  preferences,
  saveStatus,
  onUpdate,
  onBarsChange,
  onSnapChange,
  onResetSession,
  onShowShortcuts,
  onClose,
}: SettingsPanelProps) {
  const [draft, setDraft] = useState(preferences)
  const [applied, setApplied] = useState(preferences)
  const [advanced, setAdvanced] = useState(false)
  const [pageId, setPageId] = useState('themes')
  const [audioInfo, setAudioInfo] = useState('')

  useEffect(() => {
    setDraft(preferences)
  }, [preferences])

  const set = (patch: Partial<Preferences>) => {
    setDraft((previous) => ({ ...previous, ...patch }))
    onUpdate(patch)
  }

  const visibleGroups = GROUPS.map((group) => ({
    ...group,
    pages: group.pages.filter((page) => advanced || !page.advanced),
  }))
  const page = GROUPS.flatMap((group) => group.pages).find((item) => item.id === pageId) ?? GROUPS[4].pages[0]
  const keybinds = PAGE_KEYS[pageId] ?? []
  const dirty = JSON.stringify(draft) !== JSON.stringify(applied)

  const resetPage = () => {
    if (keybinds.length === 0) return
    const patch: Partial<Preferences> = {}
    for (const key of keybinds) {
      ;(patch as Record<string, unknown>)[key] = defaultPreferences[key]
    }
    set(patch)
  }

  const scanDevices = () => {
    try {
      const context = audioEngine.ensureContext()
      void context.resume()
      const latency = Number.isFinite(context.baseLatency) ? context.baseLatency * 1000 : 0
      setAudioInfo(`${context.sampleRate} Hz · ${latency.toFixed(1)} ms buffer`)
    } catch {
      setAudioInfo('Audio is not available in this browser.')
    }
  }

  const saveLabel =
    saveStatus === 'off'
      ? 'AUTOSAVE OFF'
      : saveStatus === 'saving'
        ? 'SAVING'
        : saveStatus === 'error'
          ? 'LOCAL ONLY'
          : 'SAVED'

  const renderPage = () => {
    switch (pageId) {
      case 'audio-devices':
        return (
          <>
            <Section title="Devices">
              <Info label="DRIVER" value="Web Audio (browser)" />
              <Info label="PLAYBACK DEVICE" value="System default output" />
              <Info label="RECORD DEVICE" value="Default microphone" />
              <Info label="ENGINE" value={audioInfo || 'Not started'} />
            </Section>
            <div className="prefs-actions">
              <button type="button" className="prefs-button" onClick={scanDevices}>
                SCAN DEVICES
              </button>
            </div>
            <p className="prefs-note">
              Web Audio uses the output that your operating system selects. Tandem cannot list
              exclusive devices or open a driver panel from the browser.
            </p>
          </>
        )
      case 'audio-driver':
        return (
          <>
            <Section title="Driver">
              <Info label="PLAYBACK TIMING MASTER" value="System default output" />
              <Info label="RECORD TIMING MASTER" value="Default microphone" />
              <Info label="MIXING ENGINE" value="32-bit float Web Audio" />
              <Info label="STEREO PANNING LAW" value="−3 dB center balance" />
            </Section>
            <Section title="Master">
              <ToggleRow
                label="Master limiter"
                hint="Gentle 3:1 limiter on the master bus and on WAV render."
                checked={draft.limiter}
                onChange={(limiter) => set({ limiter })}
              />
            </Section>
          </>
        )
      case 'audio-playback':
        return (
          <>
            <Section title="Engine">
              <ToggleRow
                label="Suspend audio when Tandem is hidden"
                hint="Stops playback when you switch to another tab."
                checked={draft.suspendWhenHidden}
                onChange={(suspendWhenHidden) => set({ suspendWhenHidden })}
              />
              <Info label="DRIVER MODE" value="Web Audio · interactive" />
              <Info label="DITHER" value="None" />
            </Section>
            <p className="prefs-note">
              Buffer size and driver mode are managed by your browser. Tandem cannot open ASIO or
              WASAPI control panels.
            </p>
          </>
        )
      case 'audio-profiles':
        return (
          <>
            <Section title="Active profile">
              <Info label="PROFILE" value="Tandem Studio (built in)" />
              <Info
                label="SAMPLE RATE"
                value={audioInfo ? audioInfo.split(' · ')[0] : 'Starts with audio'}
              />
              <Info label="OUTPUT" value="Stereo · 2 channels" />
            </Section>
            <p className="prefs-note">This build has one fixed audio profile. Tandem cannot load extra profiles.</p>
          </>
        )
      case 'audio-config':
        return (
          <>
            <Section title="Audio configuration">
              <Info label="DRIVER" value="Web Audio" />
              <Info label="LATENCY HINT" value="interactive" />
              <Info label="PREFERENCES" value={preferenceStorageKey} />
              <Info label="SESSION STORE" value="IndexedDB · tandem-workstation" />
            </Section>
            <p className="prefs-note">The configuration is part of the browser page. It is not an editable file.</p>
          </>
        )
      case 'audio-sync':
        return (
          <>
            <Section title="Sync and caching">
              <Info label="PLAYBACK BUFFER" value="Managed by the browser" />
              <Info label="OFFLINE RENDER" value="Faster than real time" />
              <Info label="AUDIO CACHE" value="In memory, cleared on reset" />
            </Section>
            <p className="prefs-note">Tandem has no external clock or disk cache to configure.</p>
          </>
        )
      case 'midi-devices':
        return (
          <>
            <Section title="MIDI devices">
              <Info label="MIDI INPUTS" value="None connected" />
              <Info label="MIDI OUTPUTS" value="None connected" />
            </Section>
            <p className="prefs-note">
              This build has no MIDI input. Use the piano roll to draw and edit notes.
            </p>
          </>
        )
      case 'midi-playback':
        return (
          <>
            <Section title="Playback and recording">
              <Info label="RECORD FILTERS" value="Notes only" />
              <Info label="ECHO CURRENT TRACK" value="On (piano roll preview)" />
              <Info label="MIDI RECORDING" value="Not available in this build" />
            </Section>
            <p className="prefs-note">Piano roll notes play through the built-in instrument on their track.</p>
          </>
        )
      case 'midi-instruments':
        return (
          <>
            <Section title="Default instrument">
              <div className="prefs-row">
                <div className="prefs-row-text">
                  <span className="prefs-row-label">NEW TRACK INSTRUMENT</span>
                  <span className="prefs-row-hint">Used by the Add Track button.</span>
                </div>
                <select
                  className="prefs-select"
                  value={draft.defaultPreset}
                  aria-label="Default new track instrument"
                  onChange={(event) => set({ defaultPreset: event.target.value as NewTrackPreset })}
                >
                  {(Object.keys(PRESET_LABELS) as NewTrackPreset[]).map((preset) => (
                    <option key={preset} value={preset}>
                      {PRESET_LABELS[preset]}
                    </option>
                  ))}
                </select>
              </div>
            </Section>
            <p className="prefs-note">The built-in instruments are Drums, Bass, Keys, Lead and Pad.</p>
          </>
        )
      case 'midi-control':
        return (
          <>
            <Section title="Control surfaces">
              <Info label="CONNECTED" value="None" />
              <Info label="ACTIVE CONTROLLER" value="None" />
            </Section>
            <p className="prefs-note">Tandem does not support hardware control surfaces yet.</p>
          </>
        )
      case 'midi-drummap':
        return (
          <>
            <Section title="Drum map">
              <Info label="KICK" value="36" />
              <Info label="SNARE" value="38" />
              <Info label="CLAP" value="39" />
              <Info label="CLOSED HAT" value="42" />
              <Info label="OPEN HAT" value="46" />
              <Info label="TOMS" value="45 · 47 · 50" />
            </Section>
            <p className="prefs-note">The drum instrument follows this General MIDI map.</p>
          </>
        )
      case 'file-folders':
        return (
          <>
            <Section title="Locations">
              <Info label="PROJECT FILES" value="Browser session storage" />
              <Info label="IMPORTED AUDIO" value="Browser database" />
              <Info label="EXPORTS" value="Browser download folder" />
            </Section>
            <p className="prefs-note">
              A web page cannot choose folders. Your browser asks where to save each WAV export.
            </p>
          </>
        )
      case 'file-audio-data':
        return (
          <>
            <Section title="Render format">
              <SegmentRow
                label="SAMPLE RATE"
                hint="Used by WAV export."
                value={draft.exportSampleRate}
                options={[
                  { value: 44100, label: '44.1 kHz' },
                  { value: 48000, label: '48 kHz' },
                ]}
                onChange={(exportSampleRate) => set({ exportSampleRate })}
              />
              <SegmentRow
                label="BIT DEPTH"
                hint="PCM depth of the WAV file."
                value={draft.exportBitDepth}
                options={[
                  { value: 16, label: '16-bit' },
                  { value: 24, label: '24-bit' },
                ]}
                onChange={(exportBitDepth) => set({ exportBitDepth })}
              />
              <Info label="RECORD FORMAT" value="WebM · browser codec" />
              <Info label="IMPORT FORMATS" value="WAV · MP3 · FLAC · OGG" />
            </Section>
            <p className="prefs-note">Export renders the full arrangement with the current master limiter setting.</p>
          </>
        )
      case 'file-vst':
        return (
          <>
            <Section title="Plug-ins">
              <Info label="VST HOST" value="Not available in a browser" />
              <Info label="BUILT-IN INSTRUMENTS" value="Drums · Bass · Keys · Lead · Pad" />
              <Info label="BUILT-IN EFFECTS" value="Filter · drive · EQ · delay · reverb" />
            </Section>
            <p className="prefs-note">Tandem runs its own instruments and effects. It cannot scan VST folders.</p>
          </>
        )
      case 'file-init':
        return (
          <>
            <Section title="Initialization">
              <Info label="PREFERENCES KEY" value={preferenceStorageKey} />
              <Info label="SESSION DATABASE" value="tandem-workstation" />
              <Info label="BUILD" value="Browser client" />
            </Section>
            <p className="prefs-note">These names are fixed. Tandem does not write a configuration file on disk.</p>
          </>
        )
      case 'file-advanced':
        return (
          <>
            <Section title="Autosave">
              <ToggleRow
                label="Autosave this session"
                hint="Write every edit to the browser database."
                checked={draft.autosave}
                onChange={(autosave) => set({ autosave })}
              />
              <SliderRow
                label="AUTOSAVE DELAY"
                hint="Wait after the last edit before saving."
                value={draft.autosaveSeconds}
                min={0.5}
                max={10}
                step={0.5}
                display={`${draft.autosaveSeconds.toFixed(1)} s`}
                disabled={!draft.autosave}
                onChange={(autosaveSeconds) => set({ autosaveSeconds })}
              />
            </Section>
            <Section title="Local data">
              <div className="prefs-row">
                <div className="prefs-row-text">
                  <span className="prefs-row-label">SESSION RESET</span>
                  <span className="prefs-row-hint">Clears every edit, recording and import.</span>
                </div>
                <button type="button" className="prefs-button is-danger" onClick={onResetSession}>
                  RESET SESSION
                </button>
              </div>
            </Section>
          </>
        )
      case 'project-record':
        return (
          <>
            <Section title="Recording">
              <Info label="RECORD MODE" value="Sound on Sound" />
              <Info label="AUTO PUNCH" value="Off" />
              <Info label="TAKE HANDLING" value="New clip on the armed track" />
              <Info label="INPUT" value="Default microphone" />
            </Section>
            <Section title="Project">
              <SegmentRow
                label="ARRANGEMENT LENGTH"
                hint="Changes the project now, not a preference."
                value={project.bars}
                options={[4, 8, 16, 32].map((bars) => ({ value: bars, label: `${bars}` }))}
                onChange={onBarsChange}
              />
            </Section>
            <p className="prefs-note">Arm an audio track with its R button, then press Record. Takes are placed at the playhead.</p>
          </>
        )
      case 'project-midi':
        return (
          <>
            <Section title="Project tempo">
              <Info label="TEMPO" value={`${project.bpm} BPM`} />
              <Info label="TIME SIGNATURE" value={`${project.beatsPerBar}/4`} />
              <Info label="DEFAULT NOTE LENGTH" value="Grid unit" />
            </Section>
            <p className="prefs-note">Change tempo and time signature in the transport. They belong to the project, not to this device.</p>
          </>
        )
      case 'project-metronome':
        return (
          <>
            <Section title="General">
              <ToggleRow
                label="Play the click during playback"
                checked={draft.metronomePlayback}
                onChange={(metronomePlayback) => set({ metronomePlayback })}
              />
              <ToggleRow
                label="Play the click during recording"
                checked={draft.metronomeRecord}
                onChange={(metronomeRecord) => set({ metronomeRecord })}
              />
              <ToggleRow
                label="Accent the first beat of the bar"
                checked={draft.metronomeAccent}
                onChange={(metronomeAccent) => set({ metronomeAccent })}
              />
            </Section>
            <Section title="Click">
              <SliderRow
                label="LEVEL"
                value={draft.metronomeLevel}
                min={0}
                max={1}
                step={0.01}
                display={`${Math.round(draft.metronomeLevel * 100)}%`}
                onChange={(metronomeLevel) => set({ metronomeLevel })}
              />
              <SegmentRow
                label="SOUND"
                value={draft.metronomeSound}
                options={[
                  { value: 'click', label: 'CLICK' },
                  { value: 'wood', label: 'WOOD' },
                  { value: 'beep', label: 'BEEP' },
                ]}
                onChange={(metronomeSound) => set({ metronomeSound })}
              />
            </Section>
            <p className="prefs-note">The metronome button in the transport is the master on and off switch.</p>
          </>
        )
      case 'project-audiosnap':
        return (
          <>
            <Section title="AudioSnap">
              <Info label="STRETCH METHOD" value="None" />
              <Info label="AUDIO FOLLOWS TEMPO" value="No. Clips keep their recorded speed." />
            </Section>
            <p className="prefs-note">Changing tempo moves MIDI clips. Audio clips keep their original timing.</p>
          </>
        )
      case 'project-clock':
        return (
          <>
            <Section title="Clock">
              <Info label="CLOCK SOURCE" value="Internal" />
              <SegmentRow
                label="TICKS PER QUARTER-NOTE"
                hint="Used by the transport tick display."
                value={draft.tickResolution}
                options={[
                  { value: 96, label: '96' },
                  { value: 480, label: '480' },
                  { value: 960, label: '960' },
                ]}
                onChange={(tickResolution) => set({ tickResolution })}
              />
            </Section>
            <p className="prefs-note">MIDI sync, SMPTE and audio clock are not available in this build.</p>
          </>
        )
      case 'project-surround':
        return (
          <Section title="Surround">
            <Info label="OUTPUT FORMAT" value="Stereo" />
            <Info label="SURROUND BUSES" value="None" />
          </Section>
        )
      case 'display':
        return (
          <>
            <Section title="Display">
              <SegmentRow
                label="BASE OCTAVE"
                hint="Name of the octave that starts at MIDI note 60."
                value={draft.baseOctave}
                options={[
                  { value: 3, label: 'C3' },
                  { value: 4, label: 'C4' },
                  { value: 5, label: 'C5' },
                ]}
                onChange={(baseOctave) => set({ baseOctave })}
              />
              <ToggleRow
                label="Show automation overlay"
                hint="Draw volume and pan automation on the timeline."
                checked={draft.showAutomation}
                onChange={(showAutomation) => set({ showAutomation })}
              />
              <Info label="LANGUAGE" value="English" />
            </Section>
          </>
        )
      case 'themes':
        return (
          <>
            <Section title="Color theme">
              <div className="prefs-swatches" role="group" aria-label="Accent color">
                {ACCENTS.map((accent) => (
                  <button
                    key={accent.id}
                    type="button"
                    className={`prefs-swatch${draft.accent === accent.id ? ' is-active' : ''}`}
                    style={{ '--swatch': accent.color } as CSSProperties}
                    aria-label={`${accent.label} accent`}
                    aria-pressed={draft.accent === accent.id}
                    onClick={() => set({ accent: accent.id })}
                  >
                    <span />
                    <em>{accent.label}</em>
                  </button>
                ))}
              </div>
            </Section>
            <Section title="Interface">
              <SegmentRow
                label="DENSITY"
                value={draft.density}
                options={[
                  { value: 'comfortable', label: 'NORMAL' },
                  { value: 'compact', label: 'COMPACT' },
                ]}
                onChange={(density) => set({ density })}
              />
              <SegmentRow
                label="WALLPAPER"
                value={draft.wallpaper}
                options={[
                  { value: 'studio', label: 'STUDIO' },
                  { value: 'graphite', label: 'GRAPHITE' },
                  { value: 'black', label: 'BLACK' },
                ]}
                onChange={(wallpaper) => set({ wallpaper })}
              />
            </Section>
          </>
        )
      case 'colors':
        return (
          <>
            <Section title="Track color">
              <div className="prefs-swatches is-colors" role="group" aria-label="Default track color">
                {trackColorChoices.map((choice) => (
                  <button
                    key={choice.value}
                    type="button"
                    className={`prefs-swatch${draft.defaultTrackColor === choice.value ? ' is-active' : ''}`}
                    style={{ '--swatch': choice.value } as CSSProperties}
                    aria-label={`${choice.label} track color`}
                    aria-pressed={draft.defaultTrackColor === choice.value}
                    onClick={() => set({ defaultTrackColor: choice.value })}
                  >
                    <span />
                    <em>{choice.label}</em>
                  </button>
                ))}
              </div>
            </Section>
            <p className="prefs-note">New tracks use this color. Existing tracks keep their own color.</p>
          </>
        )
      case 'nudge':
        return (
          <>
            <Section title="Nudge">
              <SegmentRow
                label="NUDGE AMOUNT"
                value={draft.nudgeBeats}
                options={[
                  { value: 0.25, label: '1/16' },
                  { value: 0.5, label: '1/8' },
                  { value: 1, label: '1/4' },
                ]}
                onChange={(nudgeBeats) => set({ nudgeBeats })}
              />
            </Section>
            <p className="prefs-note">Press N to move the selected clip right. Press Shift+N to move it left.</p>
          </>
        )
      case 'snap':
        return (
          <>
            <Section title="Snap to grid">
              <SegmentRow
                label="GRID UNIT"
                hint="Also changes the project snap setting."
                value={project.snap}
                options={[
                  { value: 0.25, label: '1/16' },
                  { value: 0.5, label: '1/8' },
                  { value: 1, label: '1/4' },
                  { value: 2, label: '1/2' },
                ]}
                onChange={onSnapChange}
              />
            </Section>
            <p className="prefs-note">Snap to zero crossings and magnetic snap are not available in this build.</p>
          </>
        )
      case 'editing':
        return (
          <>
            <Section title="Clips">
              <SegmentRow
                label="NEW CLIP LENGTH"
                hint="Length of a clip drawn on the timeline."
                value={draft.newClipBeats}
                options={[1, 2, 4, 8].map((beats) => ({ value: beats, label: `${beats} beat${beats > 1 ? 's' : ''}` }))}
                onChange={(newClipBeats) => set({ newClipBeats })}
              />
              <SliderRow
                label="SPLIT FADE"
                hint="Fade out and fade in at a new clip boundary."
                value={draft.splitFadeMs}
                min={0}
                max={50}
                step={1}
                display={`${draft.splitFadeMs} ms`}
                onChange={(splitFadeMs) => set({ splitFadeMs })}
              />
            </Section>
          </>
        )
      case 'keyboard':
        return (
          <>
            <Section title="Shortcuts">
              <Info label="NUDGE CLIP" value="N · Shift+N" />
              <Info label="SPLIT CLIP" value="S" />
              <Info label="DUPLICATE CLIP" value="Ctrl+D" />
              <Info label="PREVIOUS TAB" value="," />
            </Section>
            <div className="prefs-actions">
              <button type="button" className="prefs-button" onClick={onShowShortcuts}>
                <Icon name="help" size={13} /> OPEN SHORTCUT LIST
              </button>
            </div>
          </>
        )
      case 'meter':
        return (
          <Section title="Audio meter">
            <Info label="SCALE" value="dBFS · −60 to 0" />
            <Info label="PEAK HOLD" value="Live metering only" />
            <Info label="MASTER METER" value="Stereo" />
          </Section>
        )
      case 'analytics':
        return (
          <>
            <Section title="Analytics">
              <Info label="USAGE DATA" value="Off" />
              <Info label="NETWORK REQUESTS" value="None from this page" />
            </Section>
            <p className="prefs-note">Tandem sends no analytics or usage data. This setting cannot be turned on.</p>
          </>
        )
      default:
        return null
    }
  }

  return (
    <div className="prefs">
      <header className="prefs-head">
        <div className="prefs-head-title">
          <span className="prefs-mark">
            <Icon name="settings" size={14} />
          </span>
          <div>
            <span className="prefs-eyebrow">TANDEM · EDIT</span>
            <strong>Preferences</strong>
          </div>
        </div>
        <div className="prefs-mode" role="group" aria-label="Preferences mode">
          <button
            type="button"
            className={advanced ? '' : 'is-active'}
            aria-pressed={!advanced}
            onClick={() => {
              setAdvanced(false)
              if (page.advanced) setPageId('themes')
            }}
          >
            BASIC
          </button>
          <button
            type="button"
            className={advanced ? 'is-active' : ''}
            aria-pressed={advanced}
            onClick={() => setAdvanced(true)}
          >
            ADVANCED
          </button>
        </div>
        <span className={`prefs-save is-${saveStatus}`}>{saveLabel}</span>
      </header>

      <div className="prefs-body">
        <nav className="prefs-tree" aria-label="Preferences pages">
          {visibleGroups.map((group) => (
            <div className="prefs-group" key={group.id}>
              <div className="prefs-group-label">
                <Icon name="chevronDown" size={10} />
                {group.label}
              </div>
              {group.pages.map((item) => (
                <button
                  key={item.id}
                  type="button"
                  className={`prefs-link${item.id === pageId ? ' is-active' : ''}`}
                  aria-current={item.id === pageId ? 'page' : undefined}
                  onClick={() => setPageId(item.id)}
                >
                  {item.label}
                  {item.advanced && <em>ADV</em>}
                </button>
              ))}
            </div>
          ))}
        </nav>

        <main className="prefs-page">
          <div className="prefs-page-head">
            <div>
              <span className="prefs-breadcrumb">
                {GROUPS.find((group) => group.pages.some((item) => item.id === page.id))?.label} ·
                {' '}
                {page.label}
              </span>
              <h2>{page.label}</h2>
              <p>{page.summary}</p>
            </div>
            <span className="prefs-page-mode">{advanced ? 'ADVANCED VIEW' : 'BASIC VIEW'}</span>
          </div>
          <div className="prefs-page-body">{renderPage()}</div>
        </main>
      </div>

      <footer className="prefs-foot">
        <div className="prefs-foot-left">
          <button type="button" className="prefs-button" onClick={resetPage} disabled={keybinds.length === 0}>
            RESET PAGE
          </button>
          <button type="button" className="prefs-button" onClick={onShowShortcuts}>
            <Icon name="help" size={12} /> HELP
          </button>
        </div>
        <div className="prefs-foot-right">
          <button
            type="button"
            className="prefs-button"
            onClick={() => {
              setDraft(applied)
              onUpdate(applied)
            }}
            disabled={!dirty}
          >
            CANCEL
          </button>
          <button
            type="button"
            className="prefs-button"
            onClick={() => setApplied(draft)}
            disabled={!dirty}
          >
            APPLY
          </button>
          <button
            type="button"
            className="prefs-button is-primary"
            onClick={() => {
              setApplied(draft)
              onClose()
            }}
          >
            OK
          </button>
        </div>
      </footer>
    </div>
  )
}
