/*
 * Neo Pétanque — Native WebAssembly 60 FPS Frontend
 * Optimized for LG Smart TV (webOS), Xbox Series X|S / One (Edge), Mobile & Desktop.
 */
(() => {
  'use strict';

  const CNT = {
    UP:    0x01,
    DOWN:  0x02,
    LEFT:  0x04,
    RIGHT: 0x08,
    A:     0x10,
    B:     0x20,
    C:     0x40,
    D:     0x80,
  };
  const STAT = {
    START1:  0x01,
    SELECT1: 0x02,
    START2:  0x04,
    SELECT2: 0x08,
  };

  // Correspondance exacte avec src/gen/sons.h
  const SFX_NAMES = {
    4: 'choc',
    5: 'chute',
    6: 'roule',
    7: 'applaudissements',
    8: 'deception',
    9: 'applaudissements_courts',
    10: 'ovation',
    11: 'cigales',
    12: 'bip',
    13: 'valide',
  };
  const MUSIC_NAMES = {
    14: 'provence',
    15: 'sieste',
    16: 'fin',
    17: 'intro',
    18: 'titre',
  };
  const SND_MUSIQUE_STOP = 19;

  const KEY_P1 = {
    ArrowUp: CNT.UP, KeyW: CNT.UP,
    ArrowDown: CNT.DOWN, KeyS: CNT.DOWN,
    ArrowLeft: CNT.LEFT, KeyA: CNT.LEFT,
    ArrowRight: CNT.RIGHT, KeyD: CNT.RIGHT,
    KeyJ: CNT.A, KeyZ: CNT.A, Space: CNT.A,
    KeyK: CNT.B, KeyX: CNT.B, Escape: CNT.B, Backspace: CNT.B,
    KeyL: CNT.C, KeyC: CNT.C,
    KeyI: CNT.D, KeyV: CNT.D,
  };
  const KEY_STAT = {
    Enter: STAT.START1,
    Digit1: STAT.START1,
    Digit2: STAT.START2,
  };

  const ua = navigator.userAgent || '';
  const isXbox = /xbox/i.test(ua);
  const isSmartTV = isXbox || /web0s|webos|tizen|smart-?tv|googletv|android tv|crkey|aft[a-z]|netcast|viera|bravia/i.test(ua);
  const isTouchDevice = !isSmartTV && ((navigator.maxTouchPoints > 0) || ('ontouchstart' in window));

  // DOM
  const arcadeRoot = document.getElementById('arcade-stage');
  const canvas = document.getElementById('screen');
  const ctx = canvas.getContext('2d', { alpha: false });
  const screenWrapper = document.getElementById('screen-wrapper');
  const screenOverlay = document.getElementById('screen-overlay');
  const overlayTitle = document.getElementById('overlay-title');
  const overlayDesc = document.getElementById('overlay-desc');
  const audioUnlockBanner = document.getElementById('audio-unlock-banner');
  const xboxHintBanner = document.getElementById('xbox-hint-banner');
  const btnXboxHintClose = document.getElementById('btn-xbox-hint-close');
  const statusDot = document.getElementById('status-dot');
  const statusText = document.getElementById('status-text');
  const fpsCounter = document.getElementById('fps-counter');
  const gamepadBadge = document.getElementById('gamepad-badge');
  const btnAudio = document.getElementById('btn-audio');
  const btnCrt = document.getElementById('btn-crt');
  const btnTouchToggle = document.getElementById('btn-touch-toggle');
  const btnFullscreen = document.getElementById('btn-fullscreen');
  const btnHelp = document.getElementById('btn-help');
  const helpModal = document.getElementById('help-modal');
  const btnHelpClose = document.getElementById('btn-help-close');
  const virtualStick = document.getElementById('virtual-stick');
  const stickPuck = document.getElementById('stick-puck');

  const imageData = ctx.createImageData(320, 224);

  let Module = null;
  let fbPtr = 0;
  let running = false;

  // Inputs
  let keyP1 = 0;
  let keyStat = 0;
  let touchStick = 0;
  let touchBtns = 0;
  let touchStat = 0;
  let gamepadsConnected = 0;
  let hudHideTimer = null;
  let prevHelpCombo = false;

  // FPS & 60 Hz pacing
  const FRAME_MS = 1000 / 60;
  let lastTick = 0;
  let accum = 0;
  let fpsCount = 0;
  let fpsStamp = performance.now();

  // Audio (Web Audio API — MP3 SFX + 4-voice retro music sequencer)
  let audioCtx = null;
  let masterGain = null;
  let audioMuted = false;
  const sfxRaw = {};
  const sfxBuffers = {};
  let musiquesData = null;
  let currentMusic = null;
  let musicTimer = null;
  let musicVoices = [null, null, null, null];

  function setStatus(text, mode = 'idle') {
    statusText.textContent = text;
    statusDot.className = 'status-dot ' + mode;
  }

  function setTouchEnabled(enabled) {
    arcadeRoot.classList.toggle('touch-enabled', enabled);
    btnTouchToggle.classList.toggle('active', enabled);
  }

  function showHudTemporarily() {
    arcadeRoot.classList.remove('hud-hidden');
    if (hudHideTimer) {
      clearTimeout(hudHideTimer);
      hudHideTimer = null;
    }
    if ((isSmartTV || gamepadsConnected > 0) && !arcadeRoot.classList.contains('touch-enabled') && helpModal.classList.contains('hidden')) {
      hudHideTimer = setTimeout(() => {
        if (running && helpModal.classList.contains('hidden') && !arcadeRoot.classList.contains('touch-enabled')) {
          arcadeRoot.classList.add('hud-hidden');
        }
      }, 4500);
    }
  }

  function requestFullscreenSafe() {
    if (document.fullscreenElement) return;
    const fn = arcadeRoot.requestFullscreen || arcadeRoot.webkitRequestFullscreen;
    if (typeof fn === 'function') {
      try {
        const res = fn.call(arcadeRoot);
        if (res && res.catch) res.catch(() => {});
      } catch {}
    }
  }

  // ---- Web Audio ----

  function midiToFreq(midi) {
    return 440 * Math.pow(2, (midi - 69) / 12);
  }

  function stopVoice(ch) {
    const v = musicVoices[ch];
    if (!v) return;
    try {
      const now = audioCtx.currentTime;
      v.gain.gain.cancelScheduledValues(now);
      v.gain.gain.setTargetAtTime(0.0001, now, 0.02);
      v.osc.stop(now + 0.08);
    } catch {}
    musicVoices[ch] = null;
  }

  function stopMusic(keepName = false) {
    if (musicTimer) {
      clearInterval(musicTimer);
      musicTimer = null;
    }
    for (let ch = 0; ch < 4; ch++) stopVoice(ch);
    if (!keepName) currentMusic = null;
  }

  function startMusicVoice(ch, midi, volByte) {
    if (!audioCtx || audioMuted || !masterGain) return;
    stopVoice(ch);
    const osc = audioCtx.createOscillator();
    const gain = audioCtx.createGain();
    const now = audioCtx.currentTime;

    // 4-channel retro timbres matching composer.py (ch0 melody, ch1 bass, ch2-3 chords)
    if (ch === 0) {
      osc.type = 'triangle';
    } else if (ch === 1) {
      osc.type = 'sawtooth';
    } else {
      osc.type = 'sine';
    }
    osc.frequency.setValueAtTime(midiToFreq(midi), now);

    const baseVol = (volByte / 127) * (ch === 0 ? 0.14 : ch === 1 ? 0.09 : 0.055);
    gain.gain.setValueAtTime(0.0001, now);
    gain.gain.linearRampToValueAtTime(baseVol, now + 0.015);
    gain.gain.exponentialRampToValueAtTime(Math.max(0.0005, baseVol * 0.55), now + 0.25);

    if (ch === 1) {
      const lpf = audioCtx.createBiquadFilter();
      lpf.type = 'lowpass';
      lpf.frequency.setValueAtTime(420, now);
      osc.connect(lpf);
      lpf.connect(gain);
    } else {
      osc.connect(gain);
    }
    gain.connect(masterGain);
    osc.start(now);
    musicVoices[ch] = { osc, gain };
  }

  function playMusic(name) {
    stopMusic();
    if (!musiquesData || !musiquesData[name]) return;
    currentMusic = name;
    if (!audioCtx || audioCtx.state !== 'running' || audioMuted) return;

    const song = musiquesData[name];
    const rowMs = (song.vitesse / 60) * 1000;
    const maps = song.voices.map((evs) => {
      const m = new Map();
      for (const e of evs) m.set(e[0], e);
      return m;
    });

    let row = 0;
    const step = () => {
      if (currentMusic !== name || !audioCtx || audioMuted) return;
      for (let ch = 0; ch < 4; ch++) {
        const ev = maps[ch].get(row);
        if (!ev) continue;
        if (ev[1] < 0) stopVoice(ch);
        else startMusicVoice(ch, ev[1], ev[3]);
      }
      row++;
      if (row >= song.rows) {
        if (song.boucle) row = 0;
        else stopMusic();
      }
    };
    step();
    musicTimer = setInterval(step, rowMs);
  }

  function decodeAllSfx() {
    if (!audioCtx) return;
    for (const [id, ab] of Object.entries(sfxRaw)) {
      if (sfxBuffers[id]) continue;
      audioCtx.decodeAudioData(ab.slice(0)).then((buf) => {
        sfxBuffers[id] = buf;
      }).catch(() => {});
    }
  }

  function playSfx(name) {
    if (!audioCtx || audioCtx.state !== 'running' || audioMuted || !masterGain) return;
    const buf = sfxBuffers[name];
    if (!buf) return;
    try {
      const src = audioCtx.createBufferSource();
      const g = audioCtx.createGain();
      g.gain.value = 0.65;
      src.buffer = buf;
      src.connect(g);
      g.connect(masterGain);
      src.start();
    } catch {}
  }

  function ensureAudio() {
    const Ctor = window.AudioContext || window.webkitAudioContext;
    if (!Ctor) return;
    if (!audioCtx) {
      try {
        audioCtx = new Ctor();
        masterGain = audioCtx.createGain();
        masterGain.gain.value = audioMuted ? 0 : 1;
        masterGain.connect(audioCtx.destination);
        decodeAllSfx();
      } catch {
        return;
      }
    }
    if (audioCtx.state === 'suspended') {
      audioCtx.resume().then(() => {
        audioUnlockBanner.classList.add('hidden');
        if (currentMusic && !musicTimer) playMusic(currentMusic);
      }).catch(() => {});
    } else {
      audioUnlockBanner.classList.add('hidden');
      if (currentMusic && !musicTimer) playMusic(currentMusic);
    }
  }

  window.__neoPlaySound = (cmd) => {
    if (cmd === 3 || cmd === SND_MUSIQUE_STOP) {
      stopMusic();
      return;
    }
    if (SFX_NAMES[cmd]) {
      playSfx(SFX_NAMES[cmd]);
      return;
    }
    if (MUSIC_NAMES[cmd]) {
      playMusic(MUSIC_NAMES[cmd]);
    }
  };

  window.__neoPresentFrame = () => {
    if (!Module || !fbPtr) return;
    const bytes = Module.HEAPU8.subarray(fbPtr, fbPtr + 320 * 224 * 4);
    imageData.data.set(bytes);
    ctx.putImageData(imageData, 0, 0);
    fpsCount++;
  };

  // ---- Gamepads (1P & 2P — Xbox, LG TV USB/BT, PS4/PS5, 8BitDo) ----

  function readPad(gp) {
    let p = 0;
    let st = 0;
    const axX = gp.axes[0] || 0;
    const axY = gp.axes[1] || 0;
    const dz = 0.28;
    if (axY < -dz || gp.buttons[12]?.pressed) p |= CNT.UP;
    if (axY >  dz || gp.buttons[13]?.pressed) p |= CNT.DOWN;
    if (axX < -dz || gp.buttons[14]?.pressed) p |= CNT.LEFT;
    if (axX >  dz || gp.buttons[15]?.pressed) p |= CNT.RIGHT;

    if (gp.buttons[0]?.pressed) p |= CNT.A;
    if (gp.buttons[1]?.pressed) p |= CNT.B;
    if (gp.buttons[2]?.pressed) p |= CNT.C;
    if (gp.buttons[3]?.pressed) p |= CNT.D;
    if (gp.buttons[9]?.pressed) st |= 1; // START
    if (gp.buttons[8]?.pressed) st |= 2; // SELECT
    return { p, st, combo: !!(gp.buttons[4]?.pressed && gp.buttons[5]?.pressed) };
  }

  function updateGamepadState() {
    const raw = navigator.getGamepads ? navigator.getGamepads() : [];
    const pads = [];
    for (let i = 0; i < raw.length; i++) {
      if (raw[i] && raw[i].connected) pads.push(raw[i]);
    }
    if (pads.length !== gamepadsConnected) {
      gamepadsConnected = pads.length;
      if (pads.length > 0) {
        gamepadBadge.textContent = pads.length >= 2 ? '🎮 2P' : '🎮 1P';
        gamepadBadge.classList.remove('hidden');
        if (!isTouchDevice) {
          setTouchEnabled(false);
          showHudTemporarily();
        }
      } else {
        gamepadBadge.classList.add('hidden');
        arcadeRoot.classList.remove('hud-hidden');
      }
    }

    let gp1 = 0, gp2 = 0, st = 0, combo = false;
    if (pads[0]) {
      const r = readPad(pads[0]);
      gp1 = r.p;
      if (r.st & 1) st |= STAT.START1;
      if (r.st & 2) st |= STAT.SELECT1;
      if (r.combo) combo = true;
    }
    if (pads[1]) {
      const r = readPad(pads[1]);
      gp2 = r.p;
      if (r.st & 1) st |= STAT.START2;
      if (r.st & 2) st |= STAT.SELECT2;
      if (r.combo) combo = true;
    }

    if (combo && !prevHelpCombo) {
      helpModal.classList.toggle('hidden');
      if (!helpModal.classList.contains('hidden')) arcadeRoot.classList.remove('hud-hidden');
      else showHudTemporarily();
    }
    prevHelpCombo = combo;

    if (gp1 || gp2 || st) {
      ensureAudio();
      if (xboxHintBanner && !xboxHintBanner.classList.contains('hidden')) {
        xboxHintBanner.classList.add('hidden');
      }
      if (!hudHideTimer && !arcadeRoot.classList.contains('hud-hidden')) {
        showHudTemporarily();
      }
    }

    const p1 = keyP1 | touchStick | touchBtns | gp1;
    const statAll = keyStat | touchStat | st;
    return (p1 & 0xff) | ((gp2 & 0xff) << 8) | ((statAll & 0xff) << 16);
  }

  // ---- 60 Hz Master Loop ----

  function rafLoop(now) {
    requestAnimationFrame(rafLoop);
    if (!running) {
      lastTick = now;
      return;
    }
    const packedInput = updateGamepadState();

    const dt = Math.min(now - lastTick, 100);
    lastTick = now;
    accum += dt;

    if (accum >= FRAME_MS - 0.5 && window.__neoNextFrame) {
      accum -= FRAME_MS;
      if (accum > FRAME_MS * 2) accum = 0;
      const wake = window.__neoNextFrame;
      window.__neoNextFrame = null;
      wake(packedInput);
    }

    if (now - fpsStamp >= 500) {
      const fps = Math.round((fpsCount * 1000) / (now - fpsStamp));
      fpsCounter.textContent = `${fps} FPS`;
      fpsCount = 0;
      fpsStamp = now;
    }
  }

  // ---- Touch Controls ----

  function setupTouch() {
    let activeId = null;
    const maxR = 40;
    const dead = 10;

    const moveStick = (cx0, cy0) => {
      const r = virtualStick.getBoundingClientRect();
      let dx = cx0 - (r.left + r.width / 2);
      let dy = cy0 - (r.top + r.height / 2);
      const dist = Math.hypot(dx, dy);
      if (dist > maxR) { dx = (dx / dist) * maxR; dy = (dy / dist) * maxR; }
      stickPuck.style.transform = `translate(${dx.toFixed(1)}px, ${dy.toFixed(1)}px)`;
      let m = 0;
      if (dist > dead) {
        const a = Math.atan2(dy, dx);
        if (Math.cos(a) > 0.38)  m |= CNT.RIGHT;
        if (Math.cos(a) < -0.38) m |= CNT.LEFT;
        if (Math.sin(a) > 0.38)  m |= CNT.DOWN;
        if (Math.sin(a) < -0.38) m |= CNT.UP;
      }
      touchStick = m;
    };

    const endStick = () => {
      activeId = null;
      touchStick = 0;
      stickPuck.style.transform = 'translate(0px, 0px)';
    };

    virtualStick.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      ensureAudio();
      activeId = e.pointerId;
      virtualStick.setPointerCapture(e.pointerId);
      moveStick(e.clientX, e.clientY);
    });
    virtualStick.addEventListener('pointermove', (e) => {
      if (e.pointerId === activeId) { e.preventDefault(); moveStick(e.clientX, e.clientY); }
    });
    virtualStick.addEventListener('pointerup', (e) => { if (e.pointerId === activeId) endStick(); });
    virtualStick.addEventListener('pointercancel', (e) => { if (e.pointerId === activeId) endStick(); });

    const activeBtns = new Map();
    const btnEls = Array.from(document.querySelectorAll('[data-btn]'));
    const recompute = () => {
      let bm = 0, sm = 0;
      const names = new Set(activeBtns.values());
      for (const n of names) {
        if (n === 'START') sm |= STAT.START1;
        else if (CNT[n]) bm |= CNT[n];
      }
      touchBtns = bm;
      touchStat = sm;
      for (const el of btnEls) el.classList.toggle('pressed', names.has(el.dataset.btn));
    };

    for (const el of btnEls) {
      el.addEventListener('pointerdown', (e) => {
        e.preventDefault();
        ensureAudio();
        el.setPointerCapture(e.pointerId);
        activeBtns.set(e.pointerId, el.dataset.btn);
        recompute();
      });
      const rel = (e) => {
        if (!activeBtns.has(e.pointerId)) return;
        e.preventDefault();
        activeBtns.delete(e.pointerId);
        recompute();
      };
      el.addEventListener('pointerup', rel);
      el.addEventListener('pointercancel', rel);
      el.addEventListener('contextmenu', (e) => e.preventDefault());
    }
  }

  function mapKeyEvent(e) {
    // Télécommande LG webOS / Smart TV : OK = A, Retour (461) = B, Rouge (403) / Play-Pause = START, Vert/Jaune/Bleu = B/C/D
    if (isSmartTV && !isXbox) {
      if (e.code === 'Enter' || e.keyCode === 13) return { b: CNT.A, s: 0 };
      if (e.keyCode === 461) return { b: CNT.B, s: 0 };
      if (e.keyCode === 403 || e.keyCode === 415 || e.keyCode === 19 || e.keyCode === 179) return { b: 0, s: STAT.START1 };
      if (e.keyCode === 404) return { b: CNT.B, s: 0 };
      if (e.keyCode === 405) return { b: CNT.C, s: 0 };
      if (e.keyCode === 406) return { b: CNT.D, s: 0 };
    }
    return { b: KEY_P1[e.code] || 0, s: KEY_STAT[e.code] || 0 };
  }

  function setupKeyboard() {
    window.addEventListener('keydown', (e) => {
      if (e.code === 'Escape' && !helpModal.classList.contains('hidden')) {
        helpModal.classList.add('hidden');
        return;
      }
      const { b, s } = mapKeyEvent(e);
      if (b || s) {
        e.preventDefault();
        ensureAudio();
        if (b) keyP1 |= b;
        if (s) keyStat |= s;
      }
    });
    window.addEventListener('keyup', (e) => {
      const { b, s } = mapKeyEvent(e);
      if (b) { e.preventDefault(); keyP1 &= ~b; }
      if (s) { e.preventDefault(); keyStat &= ~s; }
    });
    window.addEventListener('blur', () => { keyP1 = 0; keyStat = 0; });
  }

  function setupUI() {
    if (isSmartTV) {
      arcadeRoot.classList.add('tv-mode');
      setTouchEnabled(false);
      if (isXbox) xboxHintBanner.classList.remove('hidden');
    } else if (isTouchDevice) {
      setTouchEnabled(true);
    } else {
      setTouchEnabled(false);
    }

    btnXboxHintClose.addEventListener('click', () => xboxHintBanner.classList.add('hidden'));
    audioUnlockBanner.addEventListener('click', () => {
      ensureAudio();
      requestFullscreenSafe();
      showHudTemporarily();
    });

    btnAudio.addEventListener('click', () => {
      ensureAudio();
      audioMuted = !audioMuted;
      if (masterGain) masterGain.gain.value = audioMuted ? 0 : 1;
      if (audioMuted) stopMusic(true);
      else if (currentMusic) playMusic(currentMusic);
      btnAudio.textContent = audioMuted ? '🔇' : '🔊';
      btnAudio.classList.toggle('active', !audioMuted);
    });

    btnCrt.addEventListener('click', () => {
      const on = screenWrapper.classList.toggle('crt-on');
      btnCrt.classList.toggle('active', on);
    });

    btnTouchToggle.addEventListener('click', () => {
      const on = !arcadeRoot.classList.contains('touch-enabled');
      setTouchEnabled(on);
      if (on) arcadeRoot.classList.remove('hud-hidden');
    });

    btnFullscreen.addEventListener('click', () => {
      ensureAudio();
      if (!document.fullscreenElement) requestFullscreenSafe();
      else document.exitFullscreen?.().catch(() => {});
    });

    btnHelp.addEventListener('click', () => helpModal.classList.remove('hidden'));
    btnHelpClose.addEventListener('click', () => helpModal.classList.add('hidden'));
    helpModal.addEventListener('click', (e) => { if (e.target === helpModal) helpModal.classList.add('hidden'); });

    window.addEventListener('mousemove', () => {
      if (arcadeRoot.classList.contains('hud-hidden')) showHudTemporarily();
    }, { passive: true });
    window.addEventListener('gamepadconnected', updateGamepadState);
    window.addEventListener('gamepaddisconnected', updateGamepadState);
  }

  async function bootstrap() {
    setupUI();
    setupKeyboard();
    setupTouch();

    try {
      if (typeof window.createNeoPetanqueModule !== 'function') {
        throw new Error('core/neopetanque.js introuvable — exécutez ./tools/build_wasm.sh');
      }

      setStatus('Chargement moteur WASM…', 'idle');
      const [mod, tilesRes, fontRes, musRes] = await Promise.all([
        window.createNeoPetanqueModule(),
        fetch('assets/tiles.bin'),
        fetch('assets/font.bin'),
        fetch('assets/musiques.json'),
      ]);
      if (!tilesRes.ok || !fontRes.ok) throw new Error('Assets graphiques introuvables');

      Module = mod;
      const [tilesBuf, fontBuf] = await Promise.all([
        tilesRes.arrayBuffer(),
        fontRes.arrayBuffer(),
      ]);
      if (musRes.ok) musiquesData = await musRes.json();

      // Précharger les 10 bruitages MP3 en arrière-plan (non bloquant pour le démarrage)
      Promise.all(
        Object.values(SFX_NAMES).map(async (name) => {
          try {
            const r = await fetch(`assets/sons/${name}.mp3`);
            if (r.ok) sfxRaw[name] = await r.arrayBuffer();
          } catch {}
        })
      ).then(() => decodeAllSfx());

      // Injecter tiles.bin et font.bin dans la mémoire WASM
      const tBytes = new Uint8Array(tilesBuf);
      const tPtr = Module._malloc(tBytes.length);
      Module.HEAPU8.set(tBytes, tPtr);
      Module._web_load_tiles(tPtr, tBytes.length);
      Module._free(tPtr);

      const fBytes = new Uint8Array(fontBuf);
      const fPtr = Module._malloc(fBytes.length);
      Module.HEAPU8.set(fBytes, fPtr);
      Module._web_load_font(fPtr, fBytes.length);
      Module._free(fPtr);

      fbPtr = Module._web_get_framebuffer();
      running = true;
      lastTick = performance.now();
      screenOverlay.classList.add('hidden');
      audioUnlockBanner.classList.remove('hidden');
      setStatus('60 FPS natif', 'running');

      requestAnimationFrame(rafLoop);
      Module._web_start_game();
    } catch (err) {
      console.error(err);
      overlayTitle.textContent = 'Erreur de démarrage';
      overlayDesc.textContent = err.message;
      setStatus(err.message, 'error');
    }
  }

  bootstrap();
})();
