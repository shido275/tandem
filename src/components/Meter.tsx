import { useEffect, useRef } from 'react'
import { audioEngine } from '../audio/engine'

export function Meter({ trackId, master = false }: { trackId?: string; master?: boolean }) {
  const levelRef = useRef<HTMLDivElement>(null)
  const peakRef = useRef<HTMLDivElement>(null)

  useEffect(() => {
    let peak = 0
    const update = () => {
      const level = master ? audioEngine.getMasterLevel() : trackId ? audioEngine.getLevel(trackId) : 0
      peak = Math.max(level, peak - 0.024)
      if (levelRef.current) {
        const visible = Math.max(0.015, level)
        levelRef.current.style.clipPath = `inset(${(1 - visible) * 100}% 0 0 0)`
      }
      if (peakRef.current) {
        peakRef.current.style.bottom = `${Math.min(98, peak * 100)}%`
      }
    }
    update()
    const timer = window.setInterval(update, 45)
    return () => window.clearInterval(timer)
  }, [master, trackId])

  return (
    <div className="meter" aria-hidden="true">
      <div className="meter-ticks" />
      <div className="meter-level" ref={levelRef} />
      <div className="meter-peak" ref={peakRef} />
    </div>
  )
}
