type IconName =
  | 'play'
  | 'pause'
  | 'stop'
  | 'record'
  | 'rewind'
  | 'skipBack'
  | 'upload'
  | 'plus'
  | 'minus'
  | 'trash'
  | 'mixer'
  | 'piano'
  | 'metronome'
  | 'loop'
  | 'volume'
  | 'mic'
  | 'magnet'
  | 'zoomIn'
  | 'zoomOut'
  | 'chevronDown'
  | 'x'
  | 'wave'
  | 'sliders'
  | 'headphones'
  | 'grid'
  | 'spark'
  | 'undo'
  | 'redo'
  | 'save'
  | 'folder'
  | 'download'
  | 'help'
  | 'settings'
  | 'automation'
  | 'scissors'
  | 'copy'
  | 'flag'

export function Icon({
  name,
  size = 16,
  strokeWidth = 1.7,
  className = '',
}: {
  name: IconName
  size?: number
  strokeWidth?: number
  className?: string
}) {
  const common = {
    width: size,
    height: size,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    className,
    'aria-hidden': true,
  }

  switch (name) {
    case 'play':
      return (
        <svg {...common} fill="currentColor" stroke="none">
          <path d="M8 5.4c0-.9 1-1.4 1.7-.9l9 6.6c.6.4.6 1.3 0 1.7l-9 6.6c-.7.5-1.7 0-1.7-.9V5.4Z" />
        </svg>
      )
    case 'pause':
      return (
        <svg {...common} fill="currentColor" stroke="none">
          <rect x="7" y="5" width="3.6" height="14" rx="1.2" />
          <rect x="13.4" y="5" width="3.6" height="14" rx="1.2" />
        </svg>
      )
    case 'stop':
      return (
        <svg {...common} fill="currentColor" stroke="none">
          <rect x="6" y="6" width="12" height="12" rx="2" />
        </svg>
      )
    case 'record':
      return (
        <svg {...common} fill="currentColor" stroke="none">
          <circle cx="12" cy="12" r="6" />
        </svg>
      )
    case 'rewind':
      return (
        <svg {...common}>
          <path d="M5 5v14" />
          <path d="m18 6-9 6 9 6V6Z" fill="currentColor" stroke="none" />
        </svg>
      )
    case 'skipBack':
      return (
        <svg {...common}>
          <path d="M6 4v16" />
          <path d="M18 5 9 12l9 7V5Z" fill="currentColor" stroke="none" />
        </svg>
      )
    case 'upload':
      return (
        <svg {...common}>
          <path d="M12 16V4" />
          <path d="m7 9 5-5 5 5" />
          <path d="M4 20h16" />
        </svg>
      )
    case 'plus':
      return (
        <svg {...common}>
          <path d="M12 5v14M5 12h14" />
        </svg>
      )
    case 'minus':
      return (
        <svg {...common}>
          <path d="M5 12h14" />
        </svg>
      )
    case 'trash':
      return (
        <svg {...common}>
          <path d="M4 7h16M9 7V4h6v3M7 7l1 13h8l1-13M10 11v5M14 11v5" />
        </svg>
      )
    case 'mixer':
      return (
        <svg {...common}>
          <path d="M5 4v16M12 4v16M19 4v16" />
          <rect x="3" y="8" width="4" height="4" rx="1" fill="currentColor" stroke="none" />
          <rect x="10" y="14" width="4" height="4" rx="1" fill="currentColor" stroke="none" />
          <rect x="17" y="6" width="4" height="4" rx="1" fill="currentColor" stroke="none" />
        </svg>
      )
    case 'piano':
      return (
        <svg {...common}>
          <rect x="3" y="5" width="18" height="14" rx="2" />
          <path d="M8 5v8M12 5v8M16 5v8" />
          <path d="M7 13v6M11 13v6M15 13v6" />
        </svg>
      )
    case 'metronome':
      return (
        <svg {...common}>
          <path d="M9 4h6l4 16H5L9 4Z" />
          <path d="m10 16 5-8" />
          <path d="M8 17h8" />
        </svg>
      )
    case 'loop':
      return (
        <svg {...common}>
          <path d="M17 3l3 3-3 3" />
          <path d="M4 11V9a3 3 0 0 1 3-3h13" />
          <path d="M7 21l-3-3 3-3" />
          <path d="M20 13v2a3 3 0 0 1-3 3H4" />
        </svg>
      )
    case 'volume':
      return (
        <svg {...common}>
          <path d="M11 5 6 9H3v6h3l5 4V5Z" />
          <path d="M15 9a4 4 0 0 1 0 6M18 6a8 8 0 0 1 0 12" />
        </svg>
      )
    case 'mic':
      return (
        <svg {...common}>
          <rect x="9" y="3" width="6" height="11" rx="3" />
          <path d="M5 11a7 7 0 0 0 14 0M12 18v3M9 21h6" />
        </svg>
      )
    case 'magnet':
      return (
        <svg {...common}>
          <path d="M6 4v8a6 6 0 0 0 12 0V4h-4v8a2 2 0 0 1-4 0V4H6Z" />
          <path d="M6 8h4M14 8h4" />
        </svg>
      )
    case 'zoomIn':
      return (
        <svg {...common}>
          <circle cx="10.5" cy="10.5" r="6.5" />
          <path d="m16 16 4 4M10.5 8v5M8 10.5h5" />
        </svg>
      )
    case 'zoomOut':
      return (
        <svg {...common}>
          <circle cx="10.5" cy="10.5" r="6.5" />
          <path d="m16 16 4 4M8 10.5h5" />
        </svg>
      )
    case 'chevronDown':
      return (
        <svg {...common}>
          <path d="m6 9 6 6 6-6" />
        </svg>
      )
    case 'x':
      return (
        <svg {...common}>
          <path d="M6 6l12 12M18 6 6 18" />
        </svg>
      )
    case 'wave':
      return (
        <svg {...common}>
          <path d="M2 12h3l2-7 3 14 3-11 2 8 2-4h5" />
        </svg>
      )
    case 'sliders':
      return (
        <svg {...common}>
          <path d="M4 6h7M15 6h5M4 12h3M11 12h9M4 18h9M17 18h3" />
          <circle cx="13" cy="6" r="2" />
          <circle cx="9" cy="12" r="2" />
          <circle cx="15" cy="18" r="2" />
        </svg>
      )
    case 'headphones':
      return (
        <svg {...common}>
          <path d="M4 14v-2a8 8 0 0 1 16 0v2" />
          <rect x="3" y="13" width="4" height="7" rx="2" />
          <rect x="17" y="13" width="4" height="7" rx="2" />
        </svg>
      )
    case 'grid':
      return (
        <svg {...common}>
          <rect x="4" y="4" width="6" height="6" rx="1" />
          <rect x="14" y="4" width="6" height="6" rx="1" />
          <rect x="4" y="14" width="6" height="6" rx="1" />
          <rect x="14" y="14" width="6" height="6" rx="1" />
        </svg>
      )
    case 'spark':
      return (
        <svg {...common}>
          <path d="m12 3 1.6 5.4L19 10l-5.4 1.6L12 17l-1.6-5.4L5 10l5.4-1.6L12 3Z" />
          <path d="M19 16.5v4M17 18.5h4" />
        </svg>
      )
    case 'undo':
      return (
        <svg {...common}>
          <path d="m9 7-4 5 4 5" />
          <path d="M5 12h9a5 5 0 0 1 5 5v1" />
        </svg>
      )
    case 'redo':
      return (
        <svg {...common}>
          <path d="m15 7 4 5-4 5" />
          <path d="M19 12h-9a5 5 0 0 0-5 5v1" />
        </svg>
      )
    case 'save':
      return (
        <svg {...common}>
          <path d="M5 3h12l3 3v15H4V3h1Z" />
          <path d="M8 3v6h8V3M8 21v-7h8v7" />
        </svg>
      )
    case 'folder':
      return (
        <svg {...common}>
          <path d="M3 6h7l2 2h9v11H3V6Z" />
        </svg>
      )
    case 'download':
      return (
        <svg {...common}>
          <path d="M12 4v12" />
          <path d="m7 11 5 5 5-5" />
          <path d="M4 20h16" />
        </svg>
      )
    case 'help':
      return (
        <svg {...common}>
          <circle cx="12" cy="12" r="9" />
          <path d="M9.6 9.2a2.5 2.5 0 1 1 3.7 2.2c-.9.5-1.3 1-1.3 2.1" />
          <path d="M12 17h.01" />
        </svg>
      )
    case 'settings':
      return (
        <svg {...common}>
          <circle cx="12" cy="12" r="3" />
          <path d="M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M18.4 5.6 17 7M7 17l-1.4 1.4" />
        </svg>
      )
    case 'automation':
      return (
        <svg {...common}>
          <path d="M4 17h3l3-8 4 5 3-6h3" />
          <circle cx="7" cy="17" r="1.4" fill="currentColor" stroke="none" />
          <circle cx="14" cy="14" r="1.4" fill="currentColor" stroke="none" />
          <circle cx="17" cy="8" r="1.4" fill="currentColor" stroke="none" />
        </svg>
      )
    case 'scissors':
      return (
        <svg {...common}>
          <circle cx="7" cy="6" r="2.5" />
          <circle cx="7" cy="18" r="2.5" />
          <path d="m9 7.5 10 8M9 16.5l10-8" />
        </svg>
      )
    case 'copy':
      return (
        <svg {...common}>
          <rect x="8" y="8" width="11" height="12" rx="2" />
          <path d="M16 8V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h3" />
        </svg>
      )
    case 'flag':
      return (
        <svg {...common}>
          <path d="M5 21V4" />
          <path d="M5 5h12l-2.5 4L17 13H5" />
        </svg>
      )
  }
}
