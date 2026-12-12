// Musiquinha da Sumi. Não é carregada com a página: sound.js traz este arquivo
// só quando a pessoa pede som, e entrega um AudioContext criado dentro do gesto dela.
//
// A música se desenha como uma ilustração: começa no rascunho calmo (vinil quente,
// pad e baixo), recebe o groove, depois os stabs e o brilho, até virar a arte-final.

(() => {
  const FADE_S = 0.25;
  const LOOKAHEAD_S = 1.6;
  const SCHEDULE_MS = 500;
  const BPM = 72;
  const BEAT_S = 60 / BPM;
  const CHORD_S = BEAT_S * 4;
  const BARS_PER_LOOP = 8;
  const START_DELAY_S = 0.06;

  const BUILD_BARS = 16;
  const BUILD_CURVE = 1.25;
  const RAMP_MIN = 0;
  const RAMP_MAX = 1;

  const SEMITONES_PER_OCTAVE = 12;
  const A4_MIDI = 69;
  const A4_HZ = 440;
  const NOTE_SEMITONES = { C: 0, 'C#': 1, D: 2, 'D#': 3, E: 4, F: 5, 'F#': 6, G: 7, 'G#': 8, A: 9, 'A#': 10, B: 11 };

  const FILTER_HZ = 1150;
  const FILTER_Q = 0.65;
  const TAPE_FILTER_HZ = 2350;
  const TAPE_FILTER_START_HZ = 1750;
  const TAPE_FILTER_RAMP_S = 0.45;
  const TAPE_WOW_HZ = 0.24;
  const TAPE_WOW_DEPTH_HZ = 420;

  const PAD_PEAK = 0.068;
  const PAD_START_BOOST = 1.22;
  const PAD_ATTACK_S = 0.14;
  const PAD_STEP_S = 0.085;
  const PAD_DETUNE_CENTS = 9;
  const PAD_RELEASE_S = CHORD_S * 0.96;

  const BASS_PEAK = 0.088;
  const BASS_START_GAIN = 0.82;
  const BASS_ATTACK_S = 0.035;
  const BASS_RHYTHM = [0, 1.5, 2.5];

  const STAB_PEAK = 0.019;
  const STAB_ATTACK_S = 0.014;
  const STAB_HOLD_S = 0.34;
  const STAB_FILTER_HZ = 1650;
  const STAB_OFFSETS = [0.75, 2.75];

  const BELL_PEAK = 0.054;
  const BELL_ACCENT = 1.08;
  const BELL_ATTACK_S = 0.014;
  const BELL_DECAY_S = 1.35;
  const BELL_DETUNE_CENTS = 7;
  const BELL_HARMONIC = 2;
  const BELL_HARMONIC_GAIN = 0.22;
  const BELL_START_GAIN = 0.78;
  const BELL_DELAY_SEND = 0.28;
  const HOOK_RHYTHM = [0, 0.75, 1.5, 2.5];

  const KICK_START_HZ = 122;
  const KICK_END_HZ = 46;
  const KICK_DROP_S = 0.095;
  const KICK_PEAK = 0.125;
  const KICK_DECAY_S = 0.3;
  const KICK_OFFSETS = [0, 2.5];

  const SNARE_PEAK = 0.052;
  const SNARE_DECAY_S = 0.17;
  const SNARE_HZ = 1650;
  const SNARE_Q = 0.75;
  const SNARE_OFFSETS = [1, 3];
  const FILL_OFFSETS = [3.25, 3.5, 3.75];
  const FILL_FADE = 0.22;

  const HAT_PEAK = 0.022;
  const HAT_SOFT = HAT_PEAK * 0.58;
  const HAT_DECAY_S = 0.045;
  const HAT_HZ = 6400;
  const HATS_PER_BAR = 8;
  const SWING = 0.18;

  const PUMP_LEVEL = 0.87;
  const PUMP_RECOVER_S = 0.24;

  const KICK_FROM = 0.16;
  const SNARE_FROM = 0.32;
  const HAT_FROM = 0.22;
  const STAB_FROM = 0.36;
  const FILL_FROM = 0.78;

  const DELAY_S = 0.36;
  const DELAY_FEEDBACK = 0.16;

  const VINYL_GAIN = 0.0055;
  const VINYL_WARM_EXTRA = 1.85;
  const VINYL_RAMP_S = 0.5;
  const VINYL_HIGHPASS_HZ = 165;
  const VINYL_LOOP_S = 2;
  const STOP_PAD_MS = 80;

  // O mix soma muitos osciladores; o limitador segura os picos sem deixar o som
  // quadrado quando o volume vai ao máximo.
  const LIMITER_THRESHOLD_DB = -6;
  const LIMITER_KNEE_DB = 8;
  const LIMITER_RATIO = 12;
  const LIMITER_ATTACK_S = 0.004;
  const LIMITER_RELEASE_S = 0.2;

  const PROGRESSION_A = [
    ['C3', 'E3', 'G3', 'B3'],
    ['A2', 'C3', 'E3', 'G3'],
    ['D3', 'F3', 'A3', 'C4'],
    ['G2', 'B2', 'D3', 'F3'],
    ['C3', 'E3', 'G3', 'B3'],
    ['A2', 'C#3', 'E3', 'G3'],
    ['D3', 'F3', 'A3', 'C4'],
    ['G2', 'B2', 'D3', 'F3'],
  ];

  const PROGRESSION_B = [
    ['F2', 'A2', 'C3', 'E3'],
    ['E2', 'G2', 'B2', 'D3'],
    ['D3', 'F3', 'A3', 'C4'],
    ['C3', 'E3', 'G3', 'B3'],
    ['F2', 'A2', 'C3', 'E3'],
    ['E2', 'G2', 'B2', 'D3'],
    ['D3', 'F3', 'A3', 'C4'],
    ['G2', 'B2', 'D3', 'F3'],
  ];

  const BASS_A = [
    ['C3', 'G3', 'A3'],
    ['A2', 'E3', 'G3'],
    ['D3', 'A3', 'C4'],
    ['G2', 'D3', 'F3'],
    ['C3', 'G3', 'B3'],
    ['A2', 'E3', 'G3'],
    ['D3', 'A3', 'C4'],
    ['G2', 'F3', 'D3'],
  ];

  const BASS_B = [
    ['F2', 'C3', 'D3'],
    ['E2', 'B2', 'D3'],
    ['D3', 'A3', 'C4'],
    ['C3', 'G3', 'E3'],
    ['F2', 'C3', 'A2'],
    ['E2', 'B2', 'G2'],
    ['D3', 'A3', 'F3'],
    ['G2', 'F3', 'D3'],
  ];

  const HOOK_A = ['E5', 'G5', 'A5'];
  const HOOK_B = ['G5', 'B5', 'C6'];
  const HOOK_END_A = ['G5', 'G5', 'F5', 'D5', 'G5', 'G5', 'F5', 'D5'];
  const HOOK_END_B = ['B5', 'B5', 'A5', 'G5', 'B5', 'B5', 'A5', 'G5'];

  let audio = null;
  let master = null;
  let musicBus = null;
  let tapeFilter = null;
  let wowLfo = null;
  let wowStarted = false;
  let delay = null;
  let vinyl = null;
  let vinylGain = null;
  let noise = null;
  let scheduleTimer = 0;
  let suspendTimer = 0;
  let nextChordAt = 0;
  let chordIndex = 0;
  let running = false;
  let starting = false;
  const sources = [];

  function stopSources() {
    for (const source of sources) {
      try {
        source.stop();
      } catch { /* já parou */ }
    }
    sources.length = 0;
  }

  function hz(name) {
    const match = /^([A-G]#?)(-?\d)$/.exec(name);
    const midi = (Number(match[2]) + 1) * SEMITONES_PER_OCTAVE + NOTE_SEMITONES[match[1]];
    return A4_HZ * 2 ** ((midi - A4_MIDI) / SEMITONES_PER_OCTAVE);
  }

  function ramp(param, value, seconds) {
    const now = audio.currentTime;
    param.cancelScheduledValues(now);
    param.setValueAtTime(param.value, now);
    param.linearRampToValueAtTime(value, now + seconds);
  }

  function setVolume(value, seconds) {
    if (master) ramp(master.gain, value, seconds);
  }

  function intensityAt(index) {
    return Math.min(RAMP_MAX, (index / BUILD_BARS) ** BUILD_CURVE);
  }

  function ramp01(t, from) {
    return Math.min(RAMP_MAX, Math.max(RAMP_MIN, (t - from) / (RAMP_MAX - from)));
  }

  function pump(at, t) {
    const level = 1 - (1 - PUMP_LEVEL) * t;
    musicBus.gain.setValueAtTime(level, at);
    musicBus.gain.linearRampToValueAtTime(1, at + PUMP_RECOVER_S);
  }

  function makeNoise() {
    const length = Math.floor(audio.sampleRate);
    const buffer = audio.createBuffer(1, length, audio.sampleRate);
    const data = buffer.getChannelData(0);
    for (let i = 0; i < length; i++) data[i] = Math.random() * 2 - 1;
    return buffer;
  }

  function makeVinyl() {
    const length = Math.floor(audio.sampleRate * VINYL_LOOP_S);
    const buffer = audio.createBuffer(1, length, audio.sampleRate);
    const data = buffer.getChannelData(0);
    let brown = 0;
    for (let i = 0; i < length; i++) {
      brown = (brown + 0.02 * (Math.random() * 2 - 1)) / 1.02;
      data[i] = brown * 3.5;
    }
    const source = audio.createBufferSource();
    sources.push(source);
    source.buffer = buffer;
    source.loop = true;
    const highpass = audio.createBiquadFilter();
    highpass.type = 'highpass';
    highpass.frequency.value = VINYL_HIGHPASS_HZ;
    vinylGain = audio.createGain();
    vinylGain.gain.value = VINYL_GAIN * (1 + VINYL_WARM_EXTRA);
    source.connect(highpass).connect(vinylGain).connect(master);
    source.start();
    return source;
  }

  function playPad(freq, at, peak, hold) {
    const osc = audio.createOscillator();
    sources.push(osc);
    osc.type = 'triangle';
    osc.frequency.value = freq;
    osc.detune.value = (Math.random() - 0.5) * PAD_DETUNE_CENTS;
    const filter = audio.createBiquadFilter();
    filter.type = 'lowpass';
    filter.frequency.value = FILTER_HZ;
    filter.Q.value = FILTER_Q;
    const env = audio.createGain();
    env.gain.setValueAtTime(0.0001, at);
    env.gain.linearRampToValueAtTime(peak, at + PAD_ATTACK_S);
    env.gain.exponentialRampToValueAtTime(0.0001, at + hold);
    osc.connect(filter).connect(env).connect(musicBus);
    osc.start(at);
    osc.stop(at + hold + 0.05);
  }

  function playStab(freq, at, t) {
    const osc = audio.createOscillator();
    sources.push(osc);
    osc.type = 'triangle';
    osc.frequency.value = freq;
    const filter = audio.createBiquadFilter();
    filter.type = 'lowpass';
    filter.frequency.value = STAB_FILTER_HZ;
    const env = audio.createGain();
    env.gain.setValueAtTime(0.0001, at);
    env.gain.linearRampToValueAtTime(STAB_PEAK * ramp01(t, STAB_FROM), at + STAB_ATTACK_S);
    env.gain.exponentialRampToValueAtTime(0.0001, at + STAB_HOLD_S);
    osc.connect(filter).connect(env).connect(musicBus);
    osc.start(at);
    osc.stop(at + STAB_HOLD_S + 0.05);
  }

  function playBass(freq, at, hold, t) {
    const osc = audio.createOscillator();
    sources.push(osc);
    osc.type = 'sine';
    osc.frequency.value = freq;
    const env = audio.createGain();
    env.gain.setValueAtTime(0.0001, at);
    env.gain.linearRampToValueAtTime(BASS_PEAK * (BASS_START_GAIN + (1 - BASS_START_GAIN) * t), at + BASS_ATTACK_S);
    env.gain.exponentialRampToValueAtTime(0.0001, at + hold);
    osc.connect(env).connect(musicBus);
    osc.start(at);
    osc.stop(at + hold + 0.05);
  }

  function playBell(freq, at, peak, t) {
    const brightness = BELL_START_GAIN + (1 - BELL_START_GAIN) * t;
    const osc = audio.createOscillator();
    sources.push(osc);
    osc.type = 'sine';
    osc.frequency.value = freq;
    osc.detune.value = (Math.random() - 0.5) * BELL_DETUNE_CENTS;
    const env = audio.createGain();
    env.gain.setValueAtTime(0.0001, at);
    env.gain.linearRampToValueAtTime(peak * brightness, at + BELL_ATTACK_S);
    env.gain.exponentialRampToValueAtTime(0.0001, at + BELL_DECAY_S);
    osc.connect(env).connect(musicBus);
    const harmonic = audio.createOscillator();
    sources.push(harmonic);
    harmonic.type = 'sine';
    harmonic.frequency.value = freq * BELL_HARMONIC;
    const harmonicGain = audio.createGain();
    harmonicGain.gain.value = BELL_HARMONIC_GAIN * t;
    harmonic.connect(harmonicGain).connect(env);
    const wet = audio.createGain();
    wet.gain.value = BELL_DELAY_SEND * brightness;
    env.connect(wet).connect(delay);
    osc.start(at);
    osc.stop(at + BELL_DECAY_S + 0.05);
    harmonic.start(at);
    harmonic.stop(at + BELL_DECAY_S + 0.05);
  }

  function playNoise(at, peak, decay, type, freq, q) {
    const source = audio.createBufferSource();
    sources.push(source);
    source.buffer = noise;
    const filter = audio.createBiquadFilter();
    filter.type = type;
    filter.frequency.value = freq;
    filter.Q.value = q;
    const env = audio.createGain();
    env.gain.setValueAtTime(peak, at);
    env.gain.exponentialRampToValueAtTime(0.0001, at + decay);
    source.connect(filter).connect(env).connect(musicBus);
    source.start(at);
    source.stop(at + decay + 0.01);
  }

  function playKick(at, t) {
    const osc = audio.createOscillator();
    sources.push(osc);
    osc.type = 'sine';
    osc.frequency.setValueAtTime(KICK_START_HZ, at);
    osc.frequency.exponentialRampToValueAtTime(KICK_END_HZ, at + KICK_DROP_S);
    const env = audio.createGain();
    env.gain.setValueAtTime(0.0001, at);
    env.gain.linearRampToValueAtTime(KICK_PEAK * ramp01(t, KICK_FROM), at + 0.005);
    env.gain.exponentialRampToValueAtTime(0.0001, at + KICK_DECAY_S);
    osc.connect(env).connect(musicBus);
    osc.start(at);
    osc.stop(at + KICK_DECAY_S + 0.05);
    pump(at, t);
  }

  function playHook(hook, ending, bar, at, t) {
    const skipFourth = bar === 3 && Math.floor(chordIndex / BARS_PER_LOOP) % 2 === 1;
    const notes = skipFourth ? [...hook] : [...hook, ending];
    notes.forEach((name, i) => {
      const jitter = i === 0 ? 0 : (Math.random() - 0.5) * 0.014;
      const vel = i === 0 ? BELL_PEAK * BELL_ACCENT : BELL_PEAK * (0.94 + Math.random() * 0.12);
      playBell(hz(name), at + HOOK_RHYTHM[i] * BEAT_S + jitter, vel, t);
    });
  }

  function playGroove(at, fill, t) {
    const kickGain = ramp01(t, KICK_FROM);
    const snareGain = ramp01(t, SNARE_FROM);
    const hatGain = ramp01(t, HAT_FROM);
    if (kickGain > RAMP_MIN) {
      KICK_OFFSETS.forEach((offset) => playKick(at + offset * BEAT_S, t));
    }
    if (snareGain > RAMP_MIN) {
      SNARE_OFFSETS.forEach((offset) => {
        playNoise(at + offset * BEAT_S, SNARE_PEAK * snareGain, SNARE_DECAY_S, 'bandpass', SNARE_HZ, SNARE_Q);
      });
    }
    if (hatGain > RAMP_MIN) {
      for (let i = 0; i < HATS_PER_BAR; i++) {
        const swing = i % 2 ? SWING * t * BEAT_S / 2 : 0;
        const softJitter = i % 2 ? (0.85 + Math.random() * 0.3) : 1;
        playNoise(at + i * BEAT_S / 2 + swing, (i % 2 ? HAT_SOFT * softJitter : HAT_PEAK) * hatGain, HAT_DECAY_S, 'highpass', HAT_HZ, FILTER_Q);
      }
    }
    if (fill && t > FILL_FROM) {
      FILL_OFFSETS.forEach((offset, i) => {
        playNoise(at + offset * BEAT_S, SNARE_PEAK * (1 - i * FILL_FADE) * snareGain, SNARE_DECAY_S, 'bandpass', SNARE_HZ, SNARE_Q);
      });
      playKick(at + BEAT_S * 3.5, t);
    }
  }

  function playBar(bar, at, t) {
    const sectionB = Math.floor(chordIndex / BARS_PER_LOOP) % 2 === 1;
    const chords = sectionB ? PROGRESSION_B : PROGRESSION_A;
    const bass = sectionB ? BASS_B : BASS_A;
    const hook = sectionB ? HOOK_B : HOOK_A;
    const endings = sectionB ? HOOK_END_B : HOOK_END_A;
    const chord = chords[bar];
    const padPeak = PAD_PEAK * (PAD_START_BOOST - (PAD_START_BOOST - 1) * t);

    const now = audio.currentTime;
    vinylGain.gain.setTargetAtTime(VINYL_GAIN * (1 + VINYL_WARM_EXTRA * (1 - t)), now, VINYL_RAMP_S);
    tapeFilter.frequency.setTargetAtTime(TAPE_FILTER_START_HZ + (TAPE_FILTER_HZ - TAPE_FILTER_START_HZ) * t, now, TAPE_FILTER_RAMP_S);

    chord.forEach((name, i) => {
      playPad(hz(name), at + i * PAD_STEP_S, padPeak, PAD_RELEASE_S);
    });
    bass[bar].forEach((name, i) => {
      playBass(hz(name), at + BASS_RHYTHM[i] * BEAT_S, BEAT_S * 0.82, t);
    });
    if (t > STAB_FROM) {
      STAB_OFFSETS.forEach((offset, idx) => {
        const notes = idx === 1 && bar % 2 === 1 ? [chord[1], chord[2], chord[3]] : [chord[0], chord[2], chord[3]];
        notes.forEach((name) => playStab(hz(name), at + offset * BEAT_S, t));
      });
    }
    playHook(hook, endings[bar], bar, at, t);
    playGroove(at, bar === BARS_PER_LOOP - 1, t);
  }

  function schedule() {
    while (nextChordAt < audio.currentTime + LOOKAHEAD_S) {
      playBar(chordIndex % BARS_PER_LOOP, nextChordAt, intensityAt(chordIndex));
      nextChordAt += CHORD_S;
      chordIndex++;
    }
  }

  function attach(ctx) {
    if (audio) return;
    audio = ctx;
    noise = makeNoise();
    master = audio.createGain();
    master.gain.value = 0;
    const limiter = audio.createDynamicsCompressor();
    limiter.threshold.value = LIMITER_THRESHOLD_DB;
    limiter.knee.value = LIMITER_KNEE_DB;
    limiter.ratio.value = LIMITER_RATIO;
    limiter.attack.value = LIMITER_ATTACK_S;
    limiter.release.value = LIMITER_RELEASE_S;
    master.connect(limiter).connect(audio.destination);
    tapeFilter = audio.createBiquadFilter();
    tapeFilter.type = 'lowpass';
    tapeFilter.frequency.value = TAPE_FILTER_START_HZ;
    tapeFilter.Q.value = FILTER_Q;
    tapeFilter.connect(master);
    wowLfo = audio.createOscillator();
    wowLfo.frequency.value = TAPE_WOW_HZ;
    const wowDepth = audio.createGain();
    wowDepth.gain.value = TAPE_WOW_DEPTH_HZ;
    wowLfo.connect(wowDepth).connect(tapeFilter.frequency);
    musicBus = audio.createGain();
    musicBus.gain.value = 1;
    musicBus.connect(tapeFilter);
    delay = audio.createDelay(1);
    delay.delayTime.value = DELAY_S;
    const feedback = audio.createGain();
    feedback.gain.value = DELAY_FEEDBACK;
    delay.connect(feedback).connect(delay);
    delay.connect(musicBus);
  }

  async function start(targetGain) {

    if (running || starting || !audio) return false;
    starting = true;
    clearTimeout(suspendTimer);
    // O controlador já retomou dentro do gesto; só reforça se o sistema suspendeu depois.
    if (audio.state !== 'running') {
      try {
        await audio.resume();
      } catch {
        starting = false;
        return false;
      }
    }
    if (!wowStarted) {
      wowLfo.start();
      wowStarted = true;
    }
    if (vinyl) vinyl.stop();
    vinyl = makeVinyl();
    nextChordAt = audio.currentTime + START_DELAY_S;
    chordIndex = 0;
    ramp(master.gain, targetGain, FADE_S);
    schedule();
    clearInterval(scheduleTimer);
    scheduleTimer = setInterval(schedule, SCHEDULE_MS);
    running = true;
    starting = false;
    console.log("start song");
    return true;
  }

  function stop() {
    if (!running || !master) return;
    running = false;
    clearInterval(scheduleTimer);
    scheduleTimer = 0;
    ramp(master.gain, 0, FADE_S);
    suspendTimer = setTimeout(() => {
      if (running) return;
      audio.suspend();
      if (vinyl) {
        vinyl.stop();
        vinyl = null;
      }
      stopSources();
    }, FADE_S * 1000 + STOP_PAD_MS);
  }

  function suspend() {
    if (audio) audio.suspend();
  }

  function resume() {

    if (audio && running) audio.resume();

  }


  window.drawSoundPlayer = { attach, start, stop, setVolume, suspend, resume };
})();
