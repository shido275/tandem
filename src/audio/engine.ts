import { automationValueAt } from '../lib/project'
import type { AudioClip, AutomationPoint, Clip, InstrumentPreset, MidiClip, Project, Track } from '../types'

interface Channel {
  input: GainNode
  drive: WaveShaperNode
  driveAmount: number
  filter: BiquadFilterNode
  low: BiquadFilterNode
  mid: BiquadFilterNode
  high: BiquadFilterNode
  compressor: DynamicsCompressorNode
  panner: StereoPannerNode
  fader: GainNode
  mute: GainNode
  analyser: AnalyserNode
  reverbSend: GainNode
  delaySend: GainNode
}

export interface VoiceConfig {
  wave: OscillatorType
  wave2?: OscillatorType
  detune2: number
  ratio2: number
  mix2: number
  cutoff: number
  peak: number
  attack: number
  decay: number
  sustain: number
  release: number
}

export const VOICES: Record<Exclude<InstrumentPreset, 'drums'>, VoiceConfig> = {
  bass: {
    wave: 'sawtooth',
    wave2: 'sine',
    detune2: 0,
    ratio2: 0.5,
    mix2: 0.62,
    cutoff: 560,
    peak: 0.2,
    attack: 0.006,
    decay: 0.18,
    sustain: 0.62,
    release: 0.14,
  },
  keys: {
    wave: 'triangle',
    wave2: 'sine',
    detune2: 7,
    ratio2: 2,
    mix2: 0.24,
    cutoff: 2300,
    peak: 0.13,
    attack: 0.012,
    decay: 0.45,
    sustain: 0.58,
    release: 0.52,
  },
  lead: {
    wave: 'sawtooth',
    wave2: 'square',
    detune2: 9,
    ratio2: 1,
    mix2: 0.32,
    cutoff: 3100,
    peak: 0.12,
    attack: 0.01,
    decay: 0.28,
    sustain: 0.48,
    release: 0.3,
  },
  pad: {
    wave: 'sawtooth',
    wave2: 'triangle',
    detune2: -11,
    ratio2: 1,
    mix2: 0.5,
    cutoff: 1050,
    peak: 0.075,
    attack: 0.65,
    decay: 1.1,
    sustain: 0.7,
    release: 1.2,
  },
}

export const midiToHz = (pitch: number): number => 440 * Math.pow(2, (pitch - 69) / 12)

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

export function scheduleClipEnvelope(
  param: AudioParam,
  clip: Clip,
  fromBeat: number,
  atTime: number,
  spb: number,
): number {
  const gain = clamp(clip.gain ?? 1, 0, 2)
  const length = Math.max(0.01, clip.length)
  const fadeIn = clamp(clip.fadeIn ?? 0, 0, length)
  const fadeOut = clamp(clip.fadeOut ?? 0, 0, length)
  const playbackBeat = Math.max(fromBeat, clip.start)
  const position = clamp(playbackBeat - clip.start, 0, length)
  const clipStartOffset = Math.max(0, playbackBeat - fromBeat) * spb
  const startTime = atTime + clipStartOffset
  const valueAt = (pos: number) => {
    let envelope = 1
    if (fadeIn > 0 && pos < fadeIn) envelope = Math.min(envelope, pos / fadeIn)
    if (fadeOut > 0 && pos > length - fadeOut) {
      envelope = Math.min(envelope, (length - pos) / fadeOut)
    }
    return clamp(envelope, 0, 1)
  }
  param.setValueAtTime(Math.max(0.0001, gain * valueAt(position)), startTime)
  if (fadeIn > 0 && position < fadeIn) {
    param.linearRampToValueAtTime(
      Math.max(0.0001, gain),
      startTime + (fadeIn - position) * spb,
    )
  }
  if (fadeOut > 0) {
    const fadeStart = Math.max(position, length - fadeOut)
    if (fadeStart > position) {
      param.setValueAtTime(Math.max(0.0001, gain), startTime + (fadeStart - position) * spb)
    }
    param.linearRampToValueAtTime(0.0001, startTime + (length - position) * spb)
  }
  return clipStartOffset + Math.max(0.03, (length - position) * spb)
}

export function makeDriveCurve(amount: number): Float32Array {
  const curve = new Float32Array(2048)
  const k = Math.max(0, amount) * 90
  for (let index = 0; index < curve.length; index += 1) {
    const x = (index / (curve.length - 1)) * 2 - 1
    curve[index] = ((1 + k) * x) / (1 + k * Math.abs(x))
  }
  return curve
}

export class AudioEngine {
  private ctx: AudioContext | null = null
  private masterGain!: GainNode
  private masterAnalyser!: AnalyserNode
  private compressor!: DynamicsCompressorNode
  private reverb!: ConvolverNode
  private reverbReturn!: GainNode
  private delay!: DelayNode
  private delayFeedback!: GainNode
  private delayFilter!: BiquadFilterNode
  private delayReturn!: GainNode
  private channels = new Map<string, Channel>()
  private buffers = new Map<string, AudioBuffer>()
  private sources = new Set<AudioScheduledSourceNode>()
  private noiseBuffer: AudioBuffer | null = null
  private loopTimer: number | undefined
  private token = 0
  private activeProject: Project | null = null
  private startBeat = 0
  private startTime = 0
  private spb = 0.5
  private playing = false
  private clickLevel = 0.7
  private clickSound: 'click' | 'wood' | 'beep' = 'click'
  private clickAccent = true
  private limiterEnabled = true

  ensureContext(): AudioContext {
    if (this.ctx) return this.ctx
    const Ctor =
      window.AudioContext ??
      (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext
    if (!Ctor) throw new Error('This browser does not support the Web Audio API.')
    const ctx = new Ctor({ latencyHint: 'interactive' })
    this.ctx = ctx

    this.masterGain = ctx.createGain()
    this.masterGain.gain.value = 0.8
    this.compressor = ctx.createDynamicsCompressor()
    this.applyLimiter()
    this.masterAnalyser = ctx.createAnalyser()
    this.masterAnalyser.fftSize = 1024
    this.masterAnalyser.smoothingTimeConstant = 0.76

    this.reverb = ctx.createConvolver()
    this.reverb.buffer = this.makeImpulse(ctx, 2.8, 2.6)
    this.reverbReturn = ctx.createGain()
    this.reverbReturn.gain.value = 0.42
    this.reverb.connect(this.reverbReturn)
    this.reverbReturn.connect(this.masterGain)

    this.delay = ctx.createDelay(2)
    this.delay.delayTime.value = 0.34
    this.delayFilter = ctx.createBiquadFilter()
    this.delayFilter.type = 'lowpass'
    this.delayFilter.frequency.value = 4400
    this.delayFeedback = ctx.createGain()
    this.delayFeedback.gain.value = 0.32
    this.delayReturn = ctx.createGain()
    this.delayReturn.gain.value = 0.32
    this.delay.connect(this.delayFilter)
    this.delayFilter.connect(this.delayFeedback)
    this.delayFeedback.connect(this.delay)
    this.delayFilter.connect(this.delayReturn)
    this.delayReturn.connect(this.masterGain)

    this.masterGain.connect(this.compressor)
    this.compressor.connect(this.masterAnalyser)
    this.masterAnalyser.connect(ctx.destination)
    return ctx
  }

  get context(): AudioContext | null {
    return this.ctx
  }

  async decodeFile(file: File): Promise<AudioBuffer> {
    const ctx = this.ensureContext()
    const data = await file.arrayBuffer()
    return await ctx.decodeAudioData(data)
  }

  async decodeData(data: ArrayBuffer): Promise<AudioBuffer> {
    const ctx = this.ensureContext()
    return await ctx.decodeAudioData(data)
  }

  registerBuffer(key: string, buffer: AudioBuffer): void {
    this.buffers.set(key, buffer)
  }

  setMetronomeLevel(level: number): void {
    this.clickLevel = clamp(level, 0, 1)
  }

  setMetronomeTone(sound: 'click' | 'wood' | 'beep', accent: boolean): void {
    this.clickSound = sound
    this.clickAccent = accent
  }

  setLimiter(enabled: boolean): void {
    this.limiterEnabled = enabled
    this.applyLimiter()
  }

  private applyLimiter(): void {
    if (!this.compressor) return
    this.compressor.threshold.value = this.limiterEnabled ? -10 : 0
    this.compressor.knee.value = this.limiterEnabled ? 16 : 0
    this.compressor.ratio.value = this.limiterEnabled ? 3 : 1
    this.compressor.attack.value = 0.004
    this.compressor.release.value = 0.2
  }

  clearBuffers(): void {
    this.buffers.clear()
  }

  hasBuffer(key: string): boolean {
    return this.buffers.has(key)
  }

  getBuffer(key: string): AudioBuffer | undefined {
    return this.buffers.get(key)
  }

  async play(project: Project, fromBeat: number): Promise<void> {
    const ctx = this.ensureContext()
    await ctx.resume()
    this.stop()
    this.activeProject = project
    this.spb = 60 / project.bpm

    const total = project.bars * project.beatsPerBar
    let start = Math.max(0, Math.min(fromBeat, total - 0.001))
    if (fromBeat >= total - 0.01) start = 0
    if (
      project.loopEnabled &&
      (start < project.loopStart || start >= project.loopEnd)
    ) {
      start = project.loopStart
    }

    this.token += 1
    const token = this.token
    this.startBeat = start
    this.startTime = ctx.currentTime + 0.08
    this.playing = true

    const end = project.loopEnabled ? project.loopEnd : total
    this.schedulePass(project, start, end, this.startTime, token)
  }

  stop(): void {
    const ctx = this.ctx
    if (!ctx) {
      this.playing = false
      return
    }
    this.token += 1
    this.playing = false
    if (this.loopTimer !== undefined) {
      window.clearTimeout(this.loopTimer)
      this.loopTimer = undefined
    }
    this.sources.forEach((source) => {
      try {
        source.stop()
      } catch {
        // The source may already have ended.
      }
    })
    this.sources.clear()
  }

  get isPlaying(): boolean {
    return this.playing
  }

  getPosition(): number {
    if (!this.playing || !this.ctx || !this.activeProject) return this.startBeat
    const project = this.activeProject
    const elapsed = Math.max(0, this.ctx.currentTime - this.startTime)
    let beat = this.startBeat + elapsed / this.spb
    if (project.loopEnabled) {
      const length = Math.max(0.25, project.loopEnd - project.loopStart)
      if (beat >= project.loopEnd) {
        beat = project.loopStart + ((beat - project.loopStart) % length)
      }
    }
    return Math.max(0, beat)
  }

  syncMixer(project: Project): void {
    if (!this.ctx) return
    const now = this.ctx.currentTime
    const anySolo = project.tracks.some((track) => track.soloed)
    project.tracks.forEach((track) => {
      const channel = this.ensureChannel(track)
      const audible = !track.muted && (!anySolo || track.soloed)
      this.applyChannelStrip(channel, track, now)
      channel.mute.gain.setTargetAtTime(audible ? 1 : 0, now, 0.015)
      if (track.automation.volume.length === 0) {
        channel.fader.gain.setTargetAtTime(Math.pow(track.volume, 1.6), now, 0.018)
      }
      if (track.automation.pan.length === 0) {
        channel.panner.pan.setTargetAtTime(track.pan, now, 0.018)
      }
    })
    this.masterGain.gain.setTargetAtTime(project.masterVolume, now, 0.02)
  }

  getLevel(trackId: string): number {
    const channel = this.channels.get(trackId)
    if (!channel) return 0
    return this.readAnalyser(channel.analyser)
  }

  getMasterLevel(): number {
    if (!this.masterAnalyser) return 0
    return this.readAnalyser(this.masterAnalyser)
  }

  private readAnalyser(analyser: AnalyserNode): number {
    const data = new Uint8Array(analyser.fftSize)
    analyser.getByteTimeDomainData(data)
    let sum = 0
    for (let i = 0; i < data.length; i += 1) {
      const value = (data[i] - 128) / 128
      sum += value * value
    }
    const rms = Math.sqrt(sum / data.length)
    return Math.min(1, rms * 2.6)
  }

  private ensureChannel(track: Track): Channel {
    const existing = this.channels.get(track.id)
    if (existing) return existing
    const ctx = this.ensureContext()
    const input = ctx.createGain()
    const drive = ctx.createWaveShaper()
    drive.curve = makeDriveCurve(track.drive)
    drive.oversample = '2x'
    const filter = ctx.createBiquadFilter()
    filter.type = 'lowpass'
    filter.frequency.value = Math.min(20000, track.lowpass)
    filter.Q.value = 0.65
    const low = ctx.createBiquadFilter()
    low.type = 'lowshelf'
    low.frequency.value = 180
    low.gain.value = track.lowGain
    const mid = ctx.createBiquadFilter()
    mid.type = 'peaking'
    mid.frequency.value = 1000
    mid.Q.value = 0.85
    mid.gain.value = track.midGain
    const high = ctx.createBiquadFilter()
    high.type = 'highshelf'
    high.frequency.value = 6200
    high.gain.value = track.highGain
    const compressor = ctx.createDynamicsCompressor()
    const compressorAmount = Math.max(0, Math.min(1, track.compressor))
    compressor.threshold.value = -4 - compressorAmount * 28
    compressor.knee.value = 16
    compressor.ratio.value = 1 + compressorAmount * 7
    compressor.attack.value = 0.004
    compressor.release.value = 0.18
    const panner = ctx.createStereoPanner()
    panner.pan.value = track.pan
    const fader = ctx.createGain()
    fader.gain.value = Math.pow(track.volume, 1.6)
    const mute = ctx.createGain()
    mute.gain.value = track.muted ? 0 : 1
    const analyser = ctx.createAnalyser()
    analyser.fftSize = 512
    analyser.smoothingTimeConstant = 0.68
    const reverbSend = ctx.createGain()
    reverbSend.gain.value = track.reverbSend * 0.75
    const delaySend = ctx.createGain()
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
    mute.connect(analyser)
    analyser.connect(this.masterGain)
    mute.connect(reverbSend)
    reverbSend.connect(this.reverb)
    mute.connect(delaySend)
    delaySend.connect(this.delay)

    const channel = {
      input,
      drive,
      driveAmount: track.drive,
      filter,
      low,
      mid,
      high,
      compressor,
      panner,
      fader,
      mute,
      analyser,
      reverbSend,
      delaySend,
    }
    this.channels.set(track.id, channel)
    return channel
  }

  private applyChannelStrip(channel: Channel, track: Track, when: number): void {
    channel.filter.frequency.setTargetAtTime(Math.min(20000, track.lowpass), when, 0.02)
    channel.low.gain.setTargetAtTime(track.lowGain, when, 0.02)
    channel.mid.gain.setTargetAtTime(track.midGain, when, 0.02)
    channel.high.gain.setTargetAtTime(track.highGain, when, 0.02)
    if (channel.driveAmount !== track.drive) {
      channel.drive.curve = makeDriveCurve(track.drive)
      channel.driveAmount = track.drive
    }
    const amount = Math.max(0, Math.min(1, track.compressor))
    channel.compressor.threshold.setTargetAtTime(-4 - amount * 28, when, 0.03)
    channel.compressor.ratio.setTargetAtTime(1 + amount * 7, when, 0.03)
    channel.reverbSend.gain.setTargetAtTime(track.reverbSend * 0.75, when, 0.02)
    channel.delaySend.gain.setTargetAtTime(track.delaySend * 0.55, when, 0.02)
  }

  private scheduleAutomation(
    channel: Channel,
    track: Track,
    fromBeat: number,
    toBeat: number,
    atTime: number,
    spb: number,
  ): void {
    const passSeconds = Math.max(0, (toBeat - fromBeat) * spb)
    const volumePoints = [...track.automation.volume].sort((a, b) => a.beat - b.beat)
    const panPoints = [...track.automation.pan].sort((a, b) => a.beat - b.beat)

    channel.fader.gain.cancelScheduledValues(atTime)
    if (volumePoints.length > 0) {
      channel.fader.gain.setValueAtTime(
        Math.pow(Math.max(0, Math.min(1, automationValueAt(volumePoints, fromBeat, track.volume))), 1.6),
        atTime,
      )
      this.rampAutomationPoints(
        channel.fader.gain,
        volumePoints,
        fromBeat,
        toBeat,
        atTime,
        spb,
        (value) => Math.pow(Math.max(0, Math.min(1, value)), 1.6),
      )
      channel.fader.gain.linearRampToValueAtTime(
        Math.pow(Math.max(0, Math.min(1, automationValueAt(volumePoints, toBeat, track.volume))), 1.6),
        atTime + passSeconds,
      )
    } else {
      channel.fader.gain.setValueAtTime(Math.pow(track.volume, 1.6), atTime)
    }

    channel.panner.pan.cancelScheduledValues(atTime)
    if (panPoints.length > 0) {
      channel.panner.pan.setValueAtTime(
        Math.max(-1, Math.min(1, automationValueAt(panPoints, fromBeat, track.pan))),
        atTime,
      )
      this.rampAutomationPoints(
        channel.panner.pan,
        panPoints,
        fromBeat,
        toBeat,
        atTime,
        spb,
        (value) => Math.max(-1, Math.min(1, value)),
      )
      channel.panner.pan.linearRampToValueAtTime(
        Math.max(-1, Math.min(1, automationValueAt(panPoints, toBeat, track.pan))),
        atTime + passSeconds,
      )
    } else {
      channel.panner.pan.setValueAtTime(track.pan, atTime)
    }
  }

  private rampAutomationPoints(
    param: AudioParam,
    points: AutomationPoint[],
    fromBeat: number,
    toBeat: number,
    atTime: number,
    spb: number,
    transform: (value: number) => number,
  ): void {
    points.forEach((point) => {
      if (point.beat <= fromBeat || point.beat >= toBeat) return
      param.linearRampToValueAtTime(
        transform(point.value),
        atTime + (point.beat - fromBeat) * spb,
      )
    })
  }

  private schedulePass(
    project: Project,
    fromBeat: number,
    toBeat: number,
    atTime: number,
    token: number,
  ): void {
    if (!this.ctx || token !== this.token) return
    const ctx = this.ctx
    const spb = 60 / project.bpm
    const anySolo = project.tracks.some((track) => track.soloed)
    const trackMap = new Map(project.tracks.map((track) => [track.id, track]))

    project.tracks.forEach((track) => {
      const channel = this.ensureChannel(track)
      const audible = !track.muted && (!anySolo || track.soloed)
      this.applyChannelStrip(channel, track, ctx.currentTime)
      channel.mute.gain.setTargetAtTime(audible ? 1 : 0, ctx.currentTime, 0.015)
      this.scheduleAutomation(channel, track, fromBeat, toBeat, atTime, spb)
    })

    project.clips.forEach((clip) => {
      if (clip.start + clip.length <= fromBeat || clip.start >= toBeat) return
      const track = trackMap.get(clip.trackId)
      if (!track) return
      const channel = this.ensureChannel(track)

      if (clip.kind === 'midi') {
        const midi = clip as MidiClip
        if (midi.notes.length === 0) return
        const clipGain = ctx.createGain()
        const envelopeSeconds = scheduleClipEnvelope(clipGain.gain, clip, fromBeat, atTime, spb)
        clipGain.connect(channel.input)
        window.setTimeout(() => {
          try {
            clipGain.disconnect()
          } catch {
            // The clip node can already be disconnected after a transport stop.
          }
        }, (envelopeSeconds + 1.5) * 1000)
        midi.notes.forEach((note) => {
          const absoluteBeat = clip.start + note.start
          if (absoluteBeat < fromBeat || absoluteBeat >= toBeat) return
          const available = Math.max(0, clip.length - note.start)
          const noteLength = Math.min(note.length, available)
          if (noteLength <= 0.01) return
          const when = atTime + (absoluteBeat - fromBeat) * spb
          const duration = Math.min(noteLength * spb, (toBeat - absoluteBeat) * spb)
          if (duration <= 0.01) return
          this.playNote(track, note.pitch, when, duration, note.velocity, clipGain)
        })
        return
      }

      const audio = clip as AudioClip
      const buffer = this.buffers.get(audio.bufferKey)
      if (!buffer) return
      const clippedStart = Math.max(clip.start, fromBeat)
      const startOffsetBeat = clippedStart - clip.start
      const offset = audio.offset + startOffsetBeat * spb
      const duration = Math.min(
        (clip.start + clip.length - clippedStart) * spb,
        buffer.duration - offset,
      )
      if (duration <= 0.02 || offset >= buffer.duration) return
      const when = atTime + Math.max(0, clip.start - fromBeat) * spb

      const source = ctx.createBufferSource()
      source.buffer = buffer
      const fade = ctx.createGain()
      scheduleClipEnvelope(fade.gain, clip, fromBeat, atTime, spb)
      source.connect(fade)
      fade.connect(channel.input)
      source.start(when, offset, duration)
      this.trackSource(source)
    })

    if (project.metronome) {
      const first = Math.ceil(fromBeat - 0.0001)
      for (let beat = first; beat < toBeat; beat += 1) {
        if (beat < fromBeat) continue
        const when = atTime + (beat - fromBeat) * spb
        this.playClick(when, beat % project.beatsPerBar === 0)
      }
    }

    if (project.loopEnabled && token === this.token) {
      const passEnd = atTime + (toBeat - fromBeat) * spb
      const delay = Math.max(0, (passEnd - ctx.currentTime - 0.12) * 1000)
      this.loopTimer = window.setTimeout(() => {
        if (token !== this.token) return
        this.schedulePass(project, project.loopStart, project.loopEnd, passEnd, token)
      }, delay)
    }
  }

  private playNote(
    track: Track,
    pitch: number,
    when: number,
    duration: number,
    velocity: number,
    destination: AudioNode,
  ): void {
    if (!this.ctx) return
    if (track.preset === 'drums' || track.kind === 'audio') {
      this.playDrum(when, pitch, velocity, destination)
      return
    }
    const config = VOICES[track.preset as Exclude<InstrumentPreset, 'drums'>] ?? VOICES.keys
    const ctx = this.ctx
    const frequency = midiToHz(pitch)
    const velocityGain = 0.45 + (velocity / 127) * 0.55

    const oscA = ctx.createOscillator()
    oscA.type = config.wave
    oscA.frequency.setValueAtTime(frequency, when)
    const filter = ctx.createBiquadFilter()
    filter.type = 'lowpass'
    filter.Q.value = 1.05
    filter.frequency.setValueAtTime(
      Math.min(18000, config.cutoff * 2.3 + velocity * 12),
      when,
    )
    filter.frequency.exponentialRampToValueAtTime(
      Math.max(180, config.cutoff),
      when + Math.min(duration, 0.8),
    )

    const amp = ctx.createGain()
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
      const oscB = ctx.createOscillator()
      oscB.type = config.wave2
      oscB.frequency.setValueAtTime(frequency * config.ratio2, when)
      oscB.detune.setValueAtTime(config.detune2, when)
      const mix = ctx.createGain()
      mix.gain.value = config.mix2
      oscB.connect(mix)
      mix.connect(filter)
      oscB.start(when)
      oscB.stop(relStart + config.release + 0.06)
      this.trackSource(oscB)
    }
    filter.connect(amp)
    amp.connect(destination)
    oscA.start(when)
    oscA.stop(relStart + config.release + 0.06)
    this.trackSource(oscA)
  }

  private playDrum(when: number, pitch: number, velocity: number, destination: AudioNode): void {
    if (!this.ctx) return
    const ctx = this.ctx
    const vel = 0.35 + (velocity / 127) * 0.65
    const noise = this.getNoiseBuffer()

    if (pitch === 36 || pitch === 35) {
      const osc = ctx.createOscillator()
      const gain = ctx.createGain()
      osc.type = 'sine'
      osc.frequency.setValueAtTime(150, when)
      osc.frequency.exponentialRampToValueAtTime(44, when + 0.17)
      gain.gain.setValueAtTime(0.9 * vel, when)
      gain.gain.exponentialRampToValueAtTime(0.001, when + 0.42)
      osc.connect(gain)
      gain.connect(destination)
      osc.start(when)
      osc.stop(when + 0.45)
      this.trackSource(osc)
      return
    }

    if (pitch === 38 || pitch === 40) {
      const source = ctx.createBufferSource()
      source.buffer = noise
      const band = ctx.createBiquadFilter()
      band.type = 'bandpass'
      band.frequency.value = 1900
      band.Q.value = 0.7
      const gain = ctx.createGain()
      gain.gain.setValueAtTime(0.5 * vel, when)
      gain.gain.exponentialRampToValueAtTime(0.001, when + 0.22)
      source.connect(band)
      band.connect(gain)
      gain.connect(destination)
      source.start(when, 0, 0.25)
      this.trackSource(source)

      const body = ctx.createOscillator()
      const bodyGain = ctx.createGain()
      body.type = 'triangle'
      body.frequency.setValueAtTime(185, when)
      body.frequency.exponentialRampToValueAtTime(120, when + 0.08)
      bodyGain.gain.setValueAtTime(0.22 * vel, when)
      bodyGain.gain.exponentialRampToValueAtTime(0.001, when + 0.11)
      body.connect(bodyGain)
      bodyGain.connect(destination)
      body.start(when)
      body.stop(when + 0.14)
      this.trackSource(body)
      return
    }

    if (pitch === 39) {
      const source = ctx.createBufferSource()
      source.buffer = noise
      const band = ctx.createBiquadFilter()
      band.type = 'bandpass'
      band.frequency.value = 1250
      band.Q.value = 1.8
      const gain = ctx.createGain()
      gain.gain.setValueAtTime(0.38 * vel, when)
      gain.gain.exponentialRampToValueAtTime(0.06 * vel, when + 0.035)
      gain.gain.setValueAtTime(0.28 * vel, when + 0.05)
      gain.gain.exponentialRampToValueAtTime(0.001, when + 0.17)
      source.connect(band)
      band.connect(gain)
      gain.connect(destination)
      source.start(when, 0, 0.2)
      this.trackSource(source)
      return
    }

    if (pitch === 46 || pitch === 49) {
      const duration = pitch === 49 ? 1.15 : 0.32
      const source = ctx.createBufferSource()
      source.buffer = noise
      const high = ctx.createBiquadFilter()
      high.type = 'highpass'
      high.frequency.value = pitch === 49 ? 3800 : 6500
      const gain = ctx.createGain()
      gain.gain.setValueAtTime(0.24 * vel, when)
      gain.gain.exponentialRampToValueAtTime(0.001, when + duration)
      source.connect(high)
      high.connect(gain)
      gain.connect(destination)
      source.start(when, 0, duration)
      this.trackSource(source)
      return
    }

    // Closed hat is the default for any remaining percussion note.
    const source = ctx.createBufferSource()
    source.buffer = noise
    const high = ctx.createBiquadFilter()
    high.type = 'highpass'
    high.frequency.value = 7600
    const gain = ctx.createGain()
    gain.gain.setValueAtTime(0.17 * vel, when)
    gain.gain.exponentialRampToValueAtTime(0.001, when + 0.055)
    source.connect(high)
    high.connect(gain)
    gain.connect(destination)
    source.start(when, 0, 0.065)
    this.trackSource(source)
  }

  private playClick(when: number, downbeat: boolean): void {
    if (!this.ctx) return
    const ctx = this.ctx
    const accent = this.clickAccent && downbeat
    const osc = ctx.createOscillator()
    const gain = ctx.createGain()
    const tone = this.clickSound
    const base = tone === 'wood' ? 1480 : tone === 'beep' ? 720 : 1080
    const peak = (accent ? 0.06 : 0.035) * this.clickLevel * (tone === 'beep' ? 0.7 : 1)
    const decay = tone === 'wood' ? 0.032 : tone === 'beep' ? 0.085 : 0.055
    osc.type = tone === 'wood' ? 'triangle' : tone === 'beep' ? 'square' : 'sine'
    osc.frequency.value = accent ? base * 1.45 : base
    gain.gain.setValueAtTime(0.0001, when)
    gain.gain.linearRampToValueAtTime(peak, when + 0.002)
    gain.gain.exponentialRampToValueAtTime(0.0001, when + decay)
    osc.connect(gain)
    gain.connect(this.masterGain)
    osc.start(when)
    osc.stop(when + decay + 0.015)
    this.trackSource(osc)
  }

  private trackSource(source: AudioScheduledSourceNode): void {
    this.sources.add(source)
    source.addEventListener(
      'ended',
      () => {
        this.sources.delete(source)
      },
      { once: true },
    )
  }

  private getNoiseBuffer(): AudioBuffer {
    if (!this.ctx) throw new Error('Audio context is not ready.')
    if (this.noiseBuffer) return this.noiseBuffer
    const length = Math.floor(this.ctx.sampleRate * 1.5)
    const buffer = this.ctx.createBuffer(1, length, this.ctx.sampleRate)
    const data = buffer.getChannelData(0)
    for (let i = 0; i < data.length; i += 1) {
      data[i] = Math.random() * 2 - 1
    }
    this.noiseBuffer = buffer
    return buffer
  }

  private makeImpulse(ctx: AudioContext, seconds: number, decay: number): AudioBuffer {
    const rate = ctx.sampleRate
    const length = Math.floor(rate * seconds)
    const impulse = ctx.createBuffer(2, length, rate)
    for (let channel = 0; channel < 2; channel += 1) {
      const data = impulse.getChannelData(channel)
      for (let i = 0; i < length; i += 1) {
        const envelope = Math.pow(1 - i / length, decay)
        data[i] = (Math.random() * 2 - 1) * envelope * (channel === 0 ? 0.82 : 1)
      }
    }
    return impulse
  }
}

export const audioEngine = new AudioEngine()
