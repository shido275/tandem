import { useEffect } from 'react'
import { Icon } from './Icon'

const GROUPS = [
  {
    title: 'TRANSPORT',
    rows: [
      ['Space', 'Play / pause'],
      ['Home', 'Return to start'],
      ['R', 'Record from the armed audio track'],
      ['Click ruler', 'Move the playhead'],
      ['Drag loop strip', 'Set the loop range'],
    ],
  },
  {
    title: 'EDITING',
    rows: [
      ['Ctrl / Cmd + Z', 'Undo'],
      ['Ctrl / Cmd + Shift + Z', 'Redo'],
      ['Ctrl / Cmd + D', 'Duplicate selected clip'],
      ['Ctrl / Cmd + C', 'Copy selected clip'],
      ['Ctrl / Cmd + V', 'Paste clip at playhead'],
      ['S', 'Split selected clip at playhead'],
      ['Delete', 'Delete selected clip or note'],
      ['M', 'Add a marker at playhead'],
      ['Alt + ↑ / ↓', 'Change selected clip gain'],
    ],
  },
  {
    title: 'SESSION',
    rows: [
      ['Ctrl / Cmd + S', 'Session saves automatically'],
      ['Ctrl / Cmd + E', 'Export mixdown as WAV'],
      ['?', 'Show or hide this panel'],
      [',', 'Open Preferences'],
      ['Double-click lane', 'Create a MIDI clip'],
      ['Double-click clip', 'Open piano roll'],
      ['Right-click clip', 'Open clip actions'],
      ['Right-click track', 'Track actions'],
    ],
  },
]

export function ShortcutsOverlay({ onClose }: { onClose: () => void }) {
  useEffect(() => {
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') onClose()
    }
    window.addEventListener('keydown', onKey)
    return () => window.removeEventListener('keydown', onKey)
  }, [onClose])

  return (
    <div className="shortcuts-backdrop" onPointerDown={onClose}>
      <div
        className="shortcuts-modal"
        role="dialog"
        aria-modal="true"
        aria-label="Keyboard shortcuts"
        onPointerDown={(event) => event.stopPropagation()}
      >
        <div className="shortcuts-head">
          <div>
            <span className="shortcuts-eyebrow">TANDEM · COMMAND REFERENCE</span>
            <h2>Work faster</h2>
          </div>
          <button type="button" onClick={onClose} aria-label="Close shortcuts">
            <Icon name="x" size={16} />
          </button>
        </div>
        <div className="shortcuts-grid">
          {GROUPS.map((group) => (
            <section className="shortcuts-group" key={group.title}>
              <h3>{group.title}</h3>
              {group.rows.map(([keys, action]) => (
                <div className="shortcut-row" key={keys}>
                  <kbd>{keys}</kbd>
                  <span>{action}</span>
                </div>
              ))}
            </section>
          ))}
        </div>
        <div className="shortcuts-foot">
          <span>
            <span className="status-dot" /> CHANGES SAVE LOCALLY
          </span>
          <button type="button" className="small-action" onClick={onClose}>
            CLOSE
            <kbd>ESC</kbd>
          </button>
        </div>
      </div>
    </div>
  )
}
