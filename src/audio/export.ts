import { automationValueAt } from '../lib/project'
import type { AudioClip, AutomationPoint, MidiClip, Project, Track } from '../types'
import { makeDriveCurve, midiToHz, scheduleClipEnvelope, VOICES } from './engine'

interface RenderChannel {
  input: GainNode
  panner: StereoPannerNode
  fader: GainNode
}

interface RenderContext {
  context: OfflineAudioContext
  master: GainNode
  reverb: ConvolverNode
  delay: DelayNode
  noise: AudioBuffer
}

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function createImpulse(context: OfflineAudioContext, seconds: number, decay: number): AudioBuffer {
  const rate = context.sampleRate
  const length = Math.floor(rate * seconds)
  const impulse = context.createBuffer(2, length, rate)
  for (let channel = 0; channel < 2; channel += 1) {
    const data = impulse.getChannelData(channel)
    for (let index = 0; index < length; index += 1) {
      const envelope = Math.pow(1 - index / length, decay)
      data[index] = (Math.random() * 2 - 1) * envelope * (channel === 0 ? 0.82 : 1)
    }
  }
  return impulse
}

function createNoise(context: OfflineAudioContext): AudioBuffer {
  const length = Math.floor(context.sampleRate * 1.5)
  const buffer = context.createBuffer(1, length, context.sampleRate)
  const data = buffer.getChannelData(0)
  for (let index = 0; index < data.length; index += 1) {
    data[index] = Math.random() * 2 - 1
  }
  return buffer
}

function buildMaster(context: OfflineAudioContext, limiter: boolean): RenderContext {
  const master = context.createGain()
  const compressor = context.createDynamicsCompressor()
  compressor.threshold.value = limiter ? -10 : 0
  compressor.knee.value = limiter ? 16 : 0
  compressor.ratio.value = limiter ? 3 : 1
  compressor.attack.value = 0.004
  compressor.release.value = 0.2
  master.connect(compressor)
  compressor.connect(context.destination)

  const reverb = context.createConvolver()
  reverb.buffer = createImpulse(context, 2.8, 2.6)
  const reverbReturn = context.createGain()
  reverbReturn.gain.value = 0.42
  reverb.connect(reverbReturn)
  reverbReturn.connect(master)

  const delay = context.createDelay(2)
  delay.delayTime.value = 0.34
  const delayFilter = context.createBiquadFilter()
  delayFilter.type = 'lowpass'
  delayFilter.frequency.value = 4400
  const feedback = context.createGain()
  feedback.gain.value = 0.32
  const delayReturn = context.createGain()
  delayReturn.gain.value = 0.32
  delay.connect(delayFilter)
  delayFilter.connect(feedback)
  feedback.connect(delay)
  delayFilter.connect(delayReturn)
  delayReturn.connect(master)

  return {
    context,
    master,
    reverb,
    delay,
    noise: createNoise(context),
  }
}

function buildChannel(render: RenderContext, track: Track): RenderChannel {
  const { context } = render
  const input = context.createGain()
  const drive = context.createWaveShaper()
  drive.curve = makeDriveCurve(track.drive)
  drive.oversample = '2x'
  const filter = context.createBiquadFilter()
  filter.type = 'lowpass'
  filter.frequency.value = Math.min(20000, track.lowpass)
  filter.Q.value = 0.65
  const low = context.createBiquadFilter()
  low.type = 'lowshelf'
  low.frequency.value = 180
  low.gain.value = track.lowGain
  const mid = context.createBiquadFilter()
  mid.type = 'peaking'
  mid.frequency.value = 1000
  mid.Q.value = 0.85
  mid.gain.value = track.midGain
  const high = context.createBiquadFilter()
  high.type = 'highshelf'
  high.frequency.value = 6200
  high.gain.value = track.highGain
  const compressor = context.createDynamicsCompressor()
  const amount = clamp(track.compressor, 0, 1)
  compressor.threshold.value = -4 - amount * 28
  compressor.knee.value = 16
  compressor.ratio.value = 1 + amount * 7
  compressor.attack.value = 0.004
  compressor.release.value = 0.18
  const panner = context.createStereoPanner()
  panner.pan.value = track.pan
  const fader = context.createGain()
  fader.gain.value = Math.pow(track.volume, 1.6)
  const mute = context.createGain()
  mute.gain.value = track.muted ? 0 : 1
  const reverbSend = context.createGain()
  reverbSend.gain.value = track.reverbSend * 0.75
  const delaySend = context.createGain()
  delaySend.gain.value = track.delaySend * 0.55

  input.connect(drive)
  drive.connect(filter)
  filter.connect(low)
  low.connect(mid)
  mid.connect(high)
  high.connect(compressor)
  compressor.connect(panner)
  panner.connect(fader)
  fader.connect(mute)
  mute.connect(render.master)
  mute.connect(reverbSend)
  reverbSend.connect(render.reverb)
  mute.connect(delaySend)
  delaySend.connect(render.delay)

  return { input, panner, fader }
}

function applyAutomation(
  channel: RenderChannel,
  track: Track,
  totalBeats: number,
  spb: number,
): void {
  const volumePoints = [...track.automation.volume].sort((a, b) => a.beat - b.beat)
  const panPoints = [...track.automation.pan].sort((a, b) => a.beat - b.beat)

  channel.fader.gain.setValueAtTime(
    Math.pow(clamp(automationValueAt(volumePoints, 0, track.volume), 0, 1), 1.6),
    0,
  )
  volumePoints.forEach((point) => {
    if (point.beat <= 0 || point.beat >= totalBeats) return
    channel.fader.gain.linearRampToValueAtTime(
      Math.pow(clamp(point.value, 0, 1), 1.6),
      point.beat * spb,
    )
  })
  channel.fader.gain.linearRampToValueAtTime(
    Math.pow(clamp(automationValueAt(volumePoints, totalBeats, track.volume), 0, 1), 1.6),
    totalBeats * spb,
  )

  channel.panner.pan.setValueAtTime(
    clamp(automationValueAt(panPoints, 0, track.pan), -1, 1),
    0,
  )
  panPoints.forEach((point) => {
    if (point.beat <= 0 || point.beat >= totalBeats) return
    channel.panner.pan.linearRampToValueAtTime(
      clamp(point.value, -1, 1),
      point.beat * spb,
    )
  })
  channel.panner.pan.linearRampToValueAtTime(
    clamp(automationValueAt(panPoints, totalBeats, track.pan), -1, 1),
    totalBeats * spb,
  )
}

function scheduleNote(
  render: RenderContext,
  track: Track,
  pitch: number,
  when: number,
  duration: number,
  velocity: number,
  destination: AudioNode,
): void {
  if (track.preset === 'drums') {
    scheduleDrum(render, pitch, when, velocity, destination)
    return
  }

  const { context } = render
  const config = VOICES[track.preset as Exclude<Track['preset'], 'drums'>] ?? VOICES.keys
  const frequency = midiToHz(pitch)
  const velocityGain = 0.45 + (velocity / 127) * 0.55
  const oscA = context.createOscillator()
  oscA.type = config.wave
  oscA.frequency.setValueAtTime(frequency, when)
  const filter = context.createBiquadFilter()
  filter.type = 'lowpass'
  filter.Q.value = 1.05
  filter.frequency.setValueAtTime(Math.min(18000, config.cutoff * 2.3 + velocity * 12), when)
  filter.frequency.exponentialRampToValueAtTime(
    Math.max(180, config.cutoff),
    when + Math.min(duration, 0.8),
  )
  const amp = context.createGain()
  const peak = config.peak * velocityGain
  const relStart = when + duration
  const attackEnd = when + Math.min(config.attack, Math.max(0.006, duration * 0.5))
  const decayEnd = Math.min(relStart, attackEnd + config.decay)
  amp.gain.setValueAtTime(0.0001, when)
  amp.gain.exponentialRampToValueAtTime(Math.max(0.0002, peak), attackEnd)
  if (decayEnd > attackEnd + 0.001) {
    amp.gain.exponentialRampToValueAtTime(
      Math.max(0.0002, peak * config.sustain),
      decayEnd,
    )
  }
  amp.gain.setValueAtTime(Math.max(0.0002, peak * config.sustain), relStart)
  amp.gain.exponentialRampToValueAtTime(0.0001, relStart + config.release)

  oscA.connect(filter)
  if (config.wave2) {
    const oscB = context.createOscillator()
    oscB.type = config.wave2
    oscB.frequency.setValueAtTime(frequency * config.ratio2, when)
    oscB.detune.setValueAtTime(config.detune2, when)
    const mix = context.createGain()
    mix.gain.value = config.mix2
    oscB.connect(mix)
    mix.connect(filter)
    oscB.start(when)
    oscB.stop(relStart + config.release + 0.06)
  }
  filter.connect(amp)
  amp.connect(destination)
  oscA.start(when)
  oscA.stop(relStart + config.release + 0.06)
}

function scheduleDrum(
  render: RenderContext,
  pitch: number,
  when: number,
  velocity: number,
  destination: AudioNode,
): void {
  const { context, noise } = render
  const vel = 0.35 + (velocity / 127) * 0.65

  if (pitch === 36 || pitch === 35) {
    const osc = context.createOscillator()
    const gain = context.createGain()
    osc.type = 'sine'
    osc.frequency.setValueAtTime(150, when)
    osc.frequency.exponentialRampToValueAtTime(44, when + 0.17)
    gain.gain.setValueAtTime(0.9 * vel, when)
    gain.gain.exponentialRampToValueAtTime(0.001, when + 0.42)
    osc.connect(gain)
    gain.connect(destination)
    osc.start(when)
    osc.stop(when + 0.45)
    return
  }

  if (pitch === 38 || pitch === 40) {
    const source = context.createBufferSource()
    source.buffer = noise
    const band = context.createBiquadFilter()
    band.type = 'bandpass'
    band.frequency.value = 1900
    band.Q.value = 0.7
    const gain = context.createGain()
    gain.gain.setValueAtTime(0.5 * vel, when)
    gain.gain.exponentialRampToValueAtTime(0.001, when + 0.22)
    source.connect(band)
    band.connect(gain)
    gain.connect(destination)
    source.start(when, 0, 0.25)

    const body = context.createOscillator()
    const bodyGain = context.createGain()
    body.type = 'triangle'
    body.frequency.setValueAtTime(185, when)
    body.frequency.exponentialRampToValueAtTime(120, when + 0.08)
    bodyGain.gain.setValueAtTime(0.22 * vel, when)
    bodyGain.gain.exponentialRampToValueAtTime(0.001, when + 0.11)
    body.connect(bodyGain)
    bodyGain.connect(destination)
    body.start(when)
    body.stop(when + 0.14)
    return
  }

  if (pitch === 39) {
    const source = context.createBufferSource()
    source.buffer = noise
    const band = context.createBiquadFilter()
    band.type = 'bandpass'
    band.frequency.value = 1250
    band.Q.value = 1.8
    const gain = context.createGain()
    gain.gain.setValueAtTime(0.38 * vel, when)
    gain.gain.exponentialRampToValueAtTime(0.06 * vel, when + 0.035)
    gain.gain.setValueAtTime(0.28 * vel, when + 0.05)
    gain.gain.exponentialRampToValueAtTime(0.001, when + 0.17)
    source.connect(band)
    band.connect(gain)
    gain.connect(destination)
    source.start(when, 0, 0.2)
    return
  }

  if (pitch === 46 || pitch === 49) {
    const duration = pitch === 49 ? 1.15 : 0.32
    const source = context.createBufferSource()
    source.buffer = noise
    const high = context.createBiquadFilter()
    high.type = 'highpass'
    high.frequency.value = pitch === 49 ? 3800 : 6500
    const gain = context.createGain()
    gain.gain.setValueAtTime(0.24 * vel, when)
    gain.gain.exponentialRampToValueAtTime(0.001, when + duration)
    source.connect(high)
    high.connect(gain)
    gain.connect(destination)
    source.start(when, 0, duration)
    return
  }

  const source = context.createBufferSource()
  source.buffer = noise
  const high = context.createBiquadFilter()
  high.type = 'highpass'
  high.frequency.value = 7600
  const gain = context.createGain()
  gain.gain.setValueAtTime(0.17 * vel, when)
  gain.gain.exponentialRampToValueAtTime(0.001, when + 0.055)
  source.connect(high)
  high.connect(gain)
  gain.connect(destination)
  source.start(when, 0, 0.065)
}

function encodeWav(buffer: AudioBuffer, bitDepth: 16 | 24): Blob {
  const channelCount = Math.min(2, buffer.numberOfChannels)
  const frameCount = buffer.length
  const bytesPerSample = bitDepth / 8
  const blockAlign = channelCount * bytesPerSample
  const dataSize = frameCount * blockAlign
  const array = new ArrayBuffer(44 + dataSize)
  const view = new DataView(array)

  const writeText = (offset: number, text: string) => {
    for (let index = 0; index < text.length; index += 1) {
      view.setUint8(offset + index, text.charCodeAt(index))
    }
  }

  const channels = Array.from({ length: channelCount }, (_, index) =>
    buffer.getChannelData(index),
  )
  let peak = 0
  for (let frame = 0; frame < frameCount; frame += 1) {
    for (let channel = 0; channel < channelCount; channel += 1) {
      peak = Math.max(peak, Math.abs(channels[channel][frame]))
    }
  }
  const scale = peak > 0.985 ? 0.96 / peak : 1

  writeText(0, 'RIFF')
  view.setUint32(4, 36 + dataSize, true)
  writeText(8, 'WAVE')
  writeText(12, 'fmt ')
  view.setUint32(16, 16, true)
  view.setUint16(20, 1, true)
  view.setUint16(22, channelCount, true)
  view.setUint32(24, buffer.sampleRate, true)
  view.setUint32(28, buffer.sampleRate * blockAlign, true)
  view.setUint16(32, blockAlign, true)
  view.setUint16(34, bitDepth, true)
  writeText(36, 'data')
  view.setUint32(40, dataSize, true)

  let offset = 44
  for (let frame = 0; frame < frameCount; frame += 1) {
    for (let channel = 0; channel < channelCount; channel += 1) {
      const sample = clamp(channels[channel][frame] * scale, -1, 1)
      if (bitDepth === 24) {
        let value = Math.round(sample < 0 ? sample * 0x800000 : sample * 0x7fffff)
        if (value < 0) value += 0x1000000
        view.setUint8(offset, value & 0xff)
        view.setUint8(offset + 1, (value >> 8) & 0xff)
        view.setUint8(offset + 2, (value >> 16) & 0xff)
      } else {
        view.setInt16(offset, sample < 0 ? sample * 0x8000 : sample * 0x7fff, true)
      }
      offset += bytesPerSample
    }
  }
  return new Blob([array], { type: 'audio/wav' })
}

export async function renderProjectToWav(
  project: Project,
  getBuffer: (key: string) => AudioBuffer | undefined,
  options: { sampleRate?: 44100 | 48000; bitDepth?: 16 | 24; limiter?: boolean } = {},
): Promise<{ blob: Blob; seconds: number }> {
  const spb = 60 / project.bpm
  const totalBeats = project.bars * project.beatsPerBar
  const musicSeconds = totalBeats * spb
  const tailSeconds = 2.6
  const sampleRate = options.sampleRate ?? 44100
  const bitDepth = options.bitDepth ?? 16
  const context = new OfflineAudioContext(
    2,
    Math.ceil((musicSeconds + tailSeconds) * sampleRate),
    sampleRate,
  )
  const render = buildMaster(context, options.limiter ?? true)
  render.master.gain.value = project.masterVolume

  const anySolo = project.tracks.some((track) => track.soloed)
  const channels = new Map<string, RenderChannel>()
  project.tracks.forEach((track) => {
    const channel = buildChannel(render, track)
    const audible = !track.muted && (!anySolo || track.soloed)
    if (!audible) channel.input.gain.value = 0
    channels.set(track.id, channel)
    applyAutomation(channel, track, totalBeats, spb)
  })

  project.clips.forEach((clip) => {
    const track = project.tracks.find((item) => item.id === clip.trackId)
    const channel = channels.get(clip.trackId)
    if (!track || !channel) return
    if (clip.kind === 'midi') {
      const midi = clip as MidiClip
      if (midi.notes.length === 0) return
      const clipGain = context.createGain()
      scheduleClipEnvelope(clipGain.gain, clip, 0, 0, spb)
      clipGain.connect(channel.input)
      midi.notes.forEach((note) => {
        const absoluteBeat = clip.start + note.start
        if (absoluteBeat < 0 || absoluteBeat >= totalBeats) return
        const available = Math.max(0, clip.length - note.start)
        const noteLength = Math.min(note.length, available)
        if (noteLength <= 0.01) return
        const when = absoluteBeat * spb
        const duration = Math.min(noteLength * spb, (totalBeats - absoluteBeat) * spb)
        if (duration <= 0.01) return
        scheduleNote(render, track, note.pitch, when, duration, note.velocity, clipGain)
      })
      return
    }

    const audio = clip as AudioClip
    const buffer = getBuffer(audio.bufferKey)
    if (!buffer) return
    const offset = Math.max(0, audio.offset)
    const duration = Math.min(
      audio.length * spb,
      buffer.duration - offset,
      (totalBeats - clip.start) * spb,
    )
    if (duration <= 0.02 || offset >= buffer.duration) return
    const when = Math.max(0, clip.start * spb)
    const source = context.createBufferSource()
    source.buffer = buffer
    const fade = context.createGain()
    scheduleClipEnvelope(fade.gain, clip, 0, 0, spb)
    source.connect(fade)
    fade.connect(channel.input)
    source.start(when, offset, duration)
  })

  const rendered = await context.startRendering()
  return { blob: encodeWav(rendered, bitDepth), seconds: musicSeconds }
}

export function downloadBlob(blob: Blob, filename: string): void {
  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = filename
  document.body.appendChild(anchor)
  anchor.click()
  anchor.remove()
  window.setTimeout(() => URL.revokeObjectURL(url), 1500)
}
