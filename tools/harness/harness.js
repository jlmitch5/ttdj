"use strict";
const moduleFrom = base64 => new WebAssembly.Module(Uint8Array.from(atob(base64), c => c.charCodeAt(0)));
const firmware = moduleFrom("__BOARD__");
const monitorFirmware = moduleFrom("__MONITOR__");
const takes = __TAKES__;
const synthetic = __SCENARIOS__;
const names = {
  dual: "Two decks", loop4_retry: "4-beat loop", loop8: "8-beat loop",
  transport: "Pause & resume", sweep: "Tempo sweep", steady: "5 min at 127 BPM", test: "Two bars at 120 BPM"
};
const $ = id => document.getElementById(id);
const THEME_KEY = "TeletypeDJ.theme";
const themeChoice = () => {
  try {
    const choice = localStorage.getItem(THEME_KEY);
    return ["system", "light", "dark"].includes(choice) ? choice : "system";
  } catch { return "system"; }
};
const saveTheme = choice => {
  try { localStorage.setItem(THEME_KEY, choice); } catch {}
};
function applyTheme(choice = themeChoice(), redraw = true) {
  const dark = choice === "dark" ||
    (choice === "system" && matchMedia("(prefers-color-scheme: dark)").matches);
  document.body.classList.toggle("dark", dark);
  $("theme").value = choice;
  if (redraw) drawTracks();
}
const pad = (n, size = 2) => String(n).padStart(size, "0");
const time = us => pad(Math.floor(us / 60000000)) + ":" + pad(Math.floor(us / 1000000) % 60)
                 + "." + pad(Math.floor(us / 1000) % 1000, 3);
const centered = (p, bins) => Math.round((p - 0.5) * 4096 / bins);
const center = p => centered(p, 6); // I1 ADC centers, also used by the edge oracle.
const monitorMode = () => $("mode").value === "monitor";
const knobCenter = p => monitorMode() ? p === 0 ? 2048 : centered(p, 2) : center(p || 1);
const states = ["WAIT", "ACQ", "LOCK", "HOLD", "SLEW", "MUTE"];
const signed = (n, d = 0) => (n < 0 ? "−" : "+") + Math.abs(n).toFixed(d);
const asSigned = n => n | 0;
const packed = hex => Uint8Array.from(hex.match(/../g), pair => parseInt(pair, 16));
let board, payload, pixels, events, beatEvents, end, cursor, index, result, take, edgeLog, stateLog;
let adc, playing = false, lastFrame, lastPlayer, frame, tickTime, lastBeat, incoming, delivered, remainder;
let manualMute, dropped, pitchOverride, remembered, connected, suppressed;
const lights = Array(4).fill(-Infinity);
const ctx = $("oled").getContext("2d");
const image = ctx.createImageData(128, 64);
const decoder = new TextDecoder();

function words(ptr, n) {
  return Array.from(new Uint32Array(board.memory.buffer, ptr, n));
}
function rack() {
  const [player,state,period,error,age,tr1,tr2,local,usb,tick,tx,rx,keep,draws,auto,masterWait,masterTarget,run] =
    words(board.clock_data(), 18);
  return {player,state,period,error:asSigned(error)/65536,age,tr1,tr2,local,usb,tick,tx,rx,keep,draws,auto,masterWait,masterTarget,run};
}
function deck(p) {
  const [beats,repeats,invalid,stale,failed,status,beatAge,statusAge,bpm,position,transport,
    known,flags,track,key,estimate,cents,mt,speed,note,metadata,source,slot,type,stopped,
    positionMs,cue,base,beatSpeed,generation,beatFresh,noteAge,keyAge,masterAge,masterRole,
    effectiveMt,localMt] = words(board.deck_data(p), 37);
  return {beats,repeats,invalid,stale,failed,status,beatAge,statusAge,bpm,position,transport,known,
    flags,track,key,estimate,cents:asSigned(cents),mt,speed,note,metadata,source,slot,type,
    stopped,positionMs,cue,base,beatSpeed,generation,beatFresh,noteAge,keyAge,masterAge,masterRole,
    effectiveMt,localMt};
}
function rackPitch() {
  const [target,targetCents,tracked,trackedCents,slewing,mt,visible] = words(board.pitch_data(), 7);
  return {target,targetCents:asSigned(targetCents),tracked,trackedCents:asSigned(trackedCents),slewing,mt,visible};
}
function player() { return monitorMode() ? rack().player : board.player(); }
function cString(ptr, size = 22) {
  const raw = new Uint8Array(board.memory.buffer, ptr, size);
  return decoder.decode(raw.subarray(0, raw.indexOf(0)));
}
function readLine(i) { return cString(board.line(i)); }

function coldStart() {
  board = new WebAssembly.Instance(monitorMode() ? monitorFirmware : firmware).exports;
  if (monitorMode()) {
    board.boot_at(adc, take.offset ?? 0);
    board.policy(Number($("policy").value));
  } else board.boot(adc);
  configureFields();
  pixels = new Uint8Array(board.memory.buffer, board.screen(), 128 * 64);
  payload = new Uint8Array(board.memory.buffer, board.payload(), 96);
  index = cursor = tickTime = incoming = delivered = 0;
  lastBeat = null;
  edgeLog = [];
  stateLog = [];
  lights.fill(-Infinity);
  remembered = new Map();
  suppressed = new Set();
  manualMute = dropped = false;
  connected = true;
  result = "Waiting for input";
}

function sampleState(timer = false) {
  if (!monitorMode()) return;
  const c = rack();
  if (stateLog.at(-1)?.[1] !== c.state) stateLog.push([timer ? board.timer_state_at() : tickTime, c.state]);
}
function drainEdges() {
  const n = board.edge_count();
  if (board.edge_overflow()) throw Error("Simulation gate-transition buffer overflow");
  const buffer = new Uint32Array(board.memory.buffer, board.edge_data(), 2 * n);
  for (let j = 0; j < n; ++j) {
    const at = buffer[2*j], mask = buffer[2*j+1];
    edgeLog.push([at, mask]);
    if (mask && playing) {
      const now = performance.now();
      lights.forEach((_, i) => { if (mask & (1 << i)) lights[i] = now; });
    }
  }
  board.edge_clear();
}
function advance(us) {
  const target = Math.floor(us / 1000);
  const ranTimer = tickTime < target;
  while (tickTime < target) {
    tickTime = board.advance(target);
    drainEdges();
  }
  sampleState(ranTimer);
}

function deliver(event) {
  const m = monitorMode(), d = event.args;
  switch (event.kind) {
    case "link":
      connected = Boolean(d[0]);
      board.link(d[0]);
      result = connected ? "USB reattached" : "USB disconnected";
      break;
    case "pressure": if (m) board.pressure(d[0]); break;
    case "select": if (m || d[0]) { board.turn(adc = knobCenter(d[0])); board.sample(); } break;
    case "front": if (m) toggleMt(); break;
    case "status": if (m) board.status(...d); break;
    case "deck": {
      if (!m) break;
      const view = new DataView(board.memory.buffer, board.deck_payload(), 28);
      const bytes = new Uint8Array(board.memory.buffer, board.deck_payload(), 28);
      bytes.set([0x54,0x54,0x44,0x4a,0x44,0x45,0x4b,0x31,d[0],d[1],d[2],d[3],d[4],d[5],d[6],0]);
      view.setUint32(16, d[7]);
      view.setUint32(20, d[8]);
      view.setUint32(24, d[9]);
      board.deck_signal();
      break;
    }
    case "master": if (m) board.master_signal(...d); break;
    case "save_request": if (m) remembered.set(d[0], words(board.request_data(), 8)); break;
    case "reply": if (m && remembered.get(d[0])?.[0]) board.reply(...remembered.get(d[0]), d[1]); break;
    case "service": {
      if (!m) break;
      const r = words(board.request_data(), 8);
      if (d.includes(r[0])) board.reply(...r, ({101:9,201:11,202:9,203:11,204:11})[r[7]] ?? 255);
      break;
    }
    case "beat": {
      ++incoming;
      lastBeat = event;
      if (!connected || (dropped && event.player === 2)) {
        suppressed.add(event);
        result = connected ? "P2 broadcast suppressed" : "USB down";
        break;
      }
      const count = m ? rack().rx : 0;
      payload.set(event.data);
      const mask = board.beat();
      if (!m || rack().rx !== count) ++delivered;
      else suppressed.add(event);
      result = m ? "P" + event.player + " beat observation" : mask === 3 ? "TR1 + TR2" : mask ? "TR1" :
        event.player !== board.player() ? "Other player" : "Suppressed · 50 ms guard";
      break;
    }
  }
  drainEdges();
  sampleState();
}

// At a shared tick the timer runs first. The ordered stream then applies
// controls, status and metadata, followed by wire-order beat deliveries.
function runTo(target) {
  target = Math.min(end, Math.max(cursor, Math.floor(target)));
  while (index < events.length && events[index].us <= target) {
    const event = events[index++];
    advance(event.us);
    deliver(event);
  }
  cursor = target;
  advance(cursor);
}

function seek(target, keepSource = false) {
  if (monitorMode() && !keepSource) adc = knobCenter(take.player);
  coldStart();
  runTo(target);
  board.sample();
  if (target === end) playing = false;
  remainder = 0;
  lastFrame = performance.now();
  paint();
}

function beatEvent(us, data) {
  return {us, kind:"beat", data, player:data[0x21], position:data[0x5c]};
}

// Only an explicit pitch override rebuilds a synthetic input grid. The
// original saved packets and the builder-expanded default events are immutable.
function replacePitch(input, pitch) {
  const speed = Math.round((10000 + pitch) * 1048576 / 10000);
  const template = input.find(e => e.kind === "beat" && e.player === 2).data;
  const adjusted = input.filter(e => e.kind !== "beat" || e.player !== 2).map(e => {
    if ((e.kind !== "status" && e.kind !== "deck") || e.args[0] !== 2) return e;
    const speedIndex = e.kind === "deck" ? 8 : 9;
    if (e.args[speedIndex] <= 0) return e;
    const args = e.args.slice();
    args[speedIndex] = speed;
    return {...e, args};
  });
  const period = 6000000000 * 1048576 / (take.base * speed);
  let phase = 0, i = 0, repeat = 0;
  for (let n = 0; ; ++n) {
    let us = Math.round(take.start + n * period + phase);
    while (i < take.p2_phase.length && take.p2_phase[i][0] <= us) {
      phase += take.p2_phase[i++][1];
      us = Math.round(take.start + n * period + phase);
    }
    if (us > end) break;
    if (take.p2_windows.some(([a,b]) => a <= us && us < b)) continue;
    const data = template.slice();
    new DataView(data.buffer).setUint32(0x54, speed);
    data[0x5c] = (take.p2_first - 1 + n) % 4 + 1;
    adjusted.push(beatEvent(us, data));
    while (repeat < take.p2_repeats.length && take.p2_repeats[repeat][0] <= us) {
      const after = take.p2_repeats[repeat++][1];
      if (us + after <= end) adjusted.push(beatEvent(us + after, data));
    }
  }
  take.p2_extra.forEach(([us, hex]) => adjusted.push(beatEvent(us, packed(hex))));
  return adjusted.sort((a,b) => a.us - b.us || Number(a.kind === "beat") - Number(b.kind === "beat"));
}
function loadEvents() {
  const input = take.events.map(([us,kind,data]) =>
    kind === "beat" ? beatEvent(us, packed(data)) : {us,kind,args:data});
  events = pitchOverride === null ? input : replacePitch(input, pitchOverride);
  beatEvents = events.filter(e => e.kind === "beat");
}

function loadTake(initial = false) {
  playing = false;
  cancelAnimationFrame(frame);
  hideHelp();
  const name = $("take").value;
  take = synthetic[name] ?? {
    name:names[name], source:name === "test" ? "Synthetic beat packets" : "XDJ-XZ capture",
    duration:takes[name].at(-1)[0] + 600000, player:2, markers:[],
    watch:name === "test" ? "Two bars of 120 BPM on P2." : "Recorded beat arrivals. A gap has no confirmed transport meaning.",
    events:takes[name].map(([us, hex]) => [us, "beat", hex])
  };
  end = take.duration;
  pitchOverride = null;
  $("pitch").value = take.pitch ?? 0;
  loadEvents();
  if (!synthetic[name]) take.player = beatEvents.some(e => e.player === 2) ? 2 : beatEvents[0].player;
  $("source").textContent = take.source;
  $("watch").textContent = take.watch;
  $("seek").max = end;
  $("duration").textContent = " / " + time(end);
  $("markers").replaceChildren(...take.markers.map(([us, label]) => {
    const button = document.createElement("button");
    button.textContent = time(us).slice(0,8) + " " + label;
    button.dataset.help = "Scenario marker";
    button.dataset.marker = label;
    button.dataset.time = us;
    return button;
  }));
  adc = knobCenter(take.player);
  lastPlayer = null;
  seek(initial ? take.cue ?? 0 : 0);
}

function paint() {
  const p = player(), m = monitorMode();
  const c = m ? rack() : {tr1:board.tr1(),tr2:board.tr2()};
  lastPlayer = p;
  document.querySelectorAll("[data-player]").forEach(b => {
    const choice = b.closest("#dial") && c.auto ? 0 : p;
    b.setAttribute("aria-pressed", Number(b.dataset.player) === choice);
  });
  for (let i = 0; i < pixels.length; ++i) {
    const v = pixels[i] * 17;
    image.data[i*4] = v;
    image.data[i*4+1] = v * .968;
    image.data[i*4+2] = v * .52;
    image.data[i*4+3] = v ? 255 : 0;
  }
  ctx.putImageData(image, 0, 0);
  $("player").textContent = m
    ? (c.auto ? c.masterWait && !c.period ? "Auto" : "Auto · P" + p : "P" + p) + " · " + states[c.state]
    : "P" + p + " · ID " + pad(board.run_id());
  $("knob").style.setProperty("--turn", (adc / 4095 * 300 - 150) + "deg");
  $("knob").setAttribute("aria-valuenow", adc);
  $("knob").setAttribute("aria-valuetext", $("player").textContent);
  $("count1").textContent = pad(c.tr1, 3);
  $("count2").textContent = pad(c.tr2, 3);
  const pinMask = board.pins();
  lights.forEach((t, i) => $("lamp" + (i+1)).classList.toggle("lit",
    !!(pinMask & (1 << i)) || (playing && performance.now() - t < 95)));
  if (inspected) showSignal();
  $("time").textContent = time(cursor);
  $("seek").value = cursor;
  $("seek").setAttribute("aria-valuetext", time(cursor));
  $("head").style.left = (cursor / end * 100) + "%";
  $("packet").textContent = "Beats " + incoming + " / " + beatEvents.length;
  $("detail").textContent = lastBeat ? "P" + lastBeat.player + " · B" + lastBeat.position + " · " + time(lastBeat.us) : "";
  $("result").textContent = result;
  $("step").disabled = cursor >= end;
  $("key").hidden = m;
  $("key").disabled = p !== 2 || cursor >= end;
  $("policyControl").hidden = $("mute").hidden = $("override").hidden = !m;
  $("pitchControl").hidden = !synthetic[$("take").value];
  $("pitchValue").textContent = signed(Number($("pitch").value) / 100, 2) + "%";
  $("loss").textContent = dropped ? "Restore P2 beats" : "Drop P2 beats";
  $("loss").setAttribute("aria-pressed", dropped);
  $("mute").setAttribute("aria-pressed", manualMute);
  $("firmwareName").textContent = m ? "Deck Monitor" : "I1";
  if ($("front").textContent !== (m ? "MT" : "")) {
    $("front").textContent = m ? "MT" : "";
    $("front").setAttribute("aria-label", m ? "Front button · Toggle local Master Tempo" : "Front button");
  }
  $("resetNote").textContent = m
    ? "Seeking resets live MT presses, knob turns, mute, signal loss and stop overrides. Pitch and stop policy apply from the start."
    : "I1 uses beat arrivals and ignores synthetic status and keys. Seeking keeps the current knob and clears live injections.";
  $("dial").querySelectorAll("button").forEach(b =>
    b.hidden = m ? Number(b.dataset.player) > 2 : Number(b.dataset.player) === 0);
  if ($("play").dataset.state !== String(playing)) {
    $("play").dataset.state = playing;
    $("play").innerHTML = playing ?
      '<svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14" style="stroke-width:4"/></svg>Pause' :
      '<svg viewBox="0 0 24 24"><path fill="currentColor" d="M6 4v16l13-8z"/></svg>Play';
  }
  drawTracks();
  paintInspector(c);
}

const LANE = 33;
function canvasPixels() {
  const canvas = $("beats"), c = canvas.getContext("2d");
  return Array.from(new Uint32Array(c.getImageData(0, 0, canvas.width, canvas.height).data.buffer));
}

function drawTracks() {
  const canvas = $("beats"), width = canvas.clientWidth, height = LANE * 4;
  const scale = devicePixelRatio;
  if (canvas.width !== Math.round(width * scale) || canvas.height !== Math.round(height * scale)) {
    canvas.width = Math.round(width * scale);
    canvas.height = Math.round(height * scale);
  }
  const c = canvas.getContext("2d");
  c.setTransform(scale, 0, 0, scale, 0, 0);
  const styles = getComputedStyle(document.body);
  const color = name => styles.getPropertyValue(name).trim();
  const selected = lastPlayer;
  for (let i = 0; i < 4; ++i) {
    const y = i * LANE;
    c.fillStyle = selected === i + 1 && i < 2 ? color("--lane-selected") : color(i < 2 ? "--lane-input" : "--lane-output");
    c.fillRect(0, y, width, LANE);
    c.fillStyle = color("--lane-grid");
    c.fillRect(0, y, width, 1);
    for (let j = 1; j < 10; ++j) c.fillRect(Math.round(j * width / 10), y, 1, LANE);
  }
  for (const e of beatEvents) {
    if (e.player > 2) continue;
    const h = e.position === 1 ? 23 : 12;
    c.fillStyle = color(suppressed.has(e) ? "--beat-suppressed" : e.player === selected ? "--beat-selected" : "--beat-input");
    const x = Math.round(e.us / end * width), y = (e.player - 1) * LANE + (LANE - h) / 2;
    c.fillRect(x, y, 1.5, suppressed.has(e) ? 4 : h);
  }
  for (let i = 0; i < edgeLog.length; ++i) {
    const [t, mask] = edgeLog[i];
    if (!mask) continue;
    const fall = edgeLog[i+1]?.[0] ?? tickTime;
    const x = t * 1000 / end * width, w = Math.max(1.5, (fall - t) * 1000 / end * width);
    c.fillStyle = color("--output-pulse");
    c.fillRect(x, LANE * 2 + 7, w, LANE - 14);
    if (mask & 2) c.fillRect(x, LANE * 3 + 7, w, LANE - 14);
  }
  for (const [us] of take.markers) {
    const x = us / end * width;
    c.fillStyle = color("--event-marker");
    c.fillRect(x, 0, 1, height);
    c.fillRect(x - 2, 0, 5, 5);
  }
}

function pause() {
  playing = false;
  cancelAnimationFrame(frame);
  board.sample();
  paint();
}
function tick(now) {
  const dt = Math.max(0, now - lastFrame);
  lastFrame = now;
  const us = remainder + dt * 1000 * Number($("speed").value);
  remainder = us % 1;
  runTo(cursor + Math.floor(us));
  if (cursor >= end) return pause();
  paint();
  frame = requestAnimationFrame(tick);
}
function toggle() {
  if (playing) return pause();
  if (cursor >= end) seek(0);
  playing = true;
  lastFrame = performance.now();
  paint();
  frame = requestAnimationFrame(tick);
}
function step() {
  pause();
  if (!monitorMode()) {
    runTo(events[index]?.us ?? end);
  } else {
    let limit = end;
    for (let i = index; i < events.length; ++i) {
      if (["beat","select","front","link","reply","pressure"].includes(events[i].kind)) {
        limit = events[i].us;
        break;
      }
    }
    for (const [us] of take.markers) if (us > cursor && us < limit) limit = us;
    const n = edgeLog.length, s = stateLog.length;
    while (cursor < limit && edgeLog.length === n && stateLog.length === s)
      runTo(Math.min(limit, (Math.floor(cursor / 1000) + 1) * 1000));
  }
  board.sample();
  paint();
}

function turn(value) {
  adc = Math.min(4095, Math.max(0, Math.round(value)));
  board.turn(adc);
  if (monitorMode() || !playing) board.sample();
  sampleState();
  if (player() !== lastPlayer) result = "Following P" + player();
  paint();
}
function playerButton(p) {
  const b = document.createElement("button");
  b.textContent = p ? "P" + p : "Auto Master";
  b.dataset.player = p;
  b.dataset.help = "Player selection";
  b.onclick = () => turn(knobCenter(p));
  return b;
}
// Separate panel inputs from the I1 diagnostic. They have no I1 handlers.
const panel = {triggers: Array(8).fill(false), button: false, cv: 0};
let inspected;
function showSignal() {
  $("player").hidden = !!inspected;
  $("cvControl").hidden = inspected !== "in";
  $("signal").hidden = !inspected || inspected === "in";
  if (!$("signal").hidden) $("signal").textContent = inspected();
}

function toggleMt() {
  const p = board.front();
  result = p ? "P" + p + " · Local MT " + (deck(p).effectiveMt ? "ON" : "OFF") : "MT unchanged · no target";
}

function momentary(button, name, set) {
  const press = down => {
    if (down === (button.getAttribute("aria-pressed") === "true")) return;
    set(down);
    button.setAttribute("aria-pressed", down);
    if (button.id === "front" && monitorMode()) {
      inspected = null;
      if (down) toggleMt();
      showSignal();
      paint();
      return;
    }
    inspected = () => name + (down ? " · held" : " · released") + " · inspection only";
    showSignal();
  };
  const release = () => { if (button.getAttribute("aria-pressed") === "true") press(false); };
  button.onpointerdown = e => {
    if (e.button !== 0) return;
    button.setPointerCapture(e.pointerId);
    press(true);
  };
  button.onpointerup = button.onpointercancel = button.onlostpointercapture = release;
  button.onkeydown = e => {
    if (e.key === " " || e.key === "Enter") { e.preventDefault(); press(true); }
  };
  button.onkeyup = e => { if (e.key === " " || e.key === "Enter") release(); };
  button.onblur = release;
  window.addEventListener("blur", release);
}

function makePanel() {
  function jack(bank, label, name, lamp) {
    const b = document.createElement("button");
    b.className = "jack";
    b.setAttribute("aria-label", name);
    b.dataset.help = name;
    b.innerHTML = "<span>" + label + "</span>";
    if (lamp) {
      const light = b.appendChild(document.createElement("em"));
      light.id = lamp;
      light.dataset.help = name + " lamp";
    }
    document.querySelector("." + bank).append(b);
    return b;
  }
  function inspect(button, read) {
    button.onclick = () => {
      inspected = inspected === read ? null : read;
      showSignal();
    };
  }
  for (let i = 1; i <= 8; ++i) {
    const input = jack(i % 2 ? "odd" : "even", i, "Trigger input " + i);
    input.setAttribute("aria-pressed", "false");
    momentary(input, "Input " + i, down => panel.triggers[i-1] = down);
  }
  inspect(jack("odd", "in", "CV input · adjust simulated ADC"), "in");
  $("cvInput").oninput = e => {
    panel.cv = Number(e.target.value);
    $("cvValue").textContent = panel.cv;
  };
  momentary($("front"), "Button", down => panel.button = down);
  for (let i = 1; i <= 4; ++i) {
    const tr = jack("tr", i, "Trigger output " + i, "lamp" + i);
    const cv = jack("cv", i, "CV output " + i, "cvLamp" + i);
    inspect(tr, () => "TR" + i + " · " + (board.pins() & (1 << (i-1)) ? "high" : "low")
      + ["", " · beat", " · downbeat", " · idle", " · idle"][i]);
    inspect(cv, () => "CV" + i + " · 0 V · unused by I1");
  }
  for (const p of [1,0,2,3,4,5,6]) $("dial").append(playerButton(p));
  document.addEventListener("pointerdown", e => {
    if (!e.target.closest(".jack,#front,#cvControl")) {
      inspected = null;
      showSignal();
    }
  });
  let start, base;
  const knob = $("knob");
  knob.onpointerdown = e => {
    knob.setPointerCapture(e.pointerId);
    start = e.clientY;
    base = adc;
  };
  knob.onpointermove = e => {
    if (knob.hasPointerCapture(e.pointerId)) turn(base + (start - e.clientY) * 16);
  };
  knob.onkeydown = e => {
    if (!e.key.startsWith("Arrow")) return;
    e.preventDefault();
    e.stopPropagation();
    turn(adc + (["ArrowUp","ArrowRight"].includes(e.key) ? 41 : -41));
  };
}

function startHarness() {
  applyTheme(undefined, false);
  matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => {
    if (themeChoice() === "system") applyTheme("system");
  });
  $("theme").onchange = e => {
    saveTheme(e.target.value);
    applyTheme(e.target.value);
  };
  const generated = document.createElement("optgroup");
  generated.label = "Synthetic Deck Monitor scenarios";
  for (const [value, scenario] of Object.entries(synthetic)) generated.append(new Option(scenario.name, value));
  const legacy = document.createElement("optgroup");
  legacy.label = "Beat packet replays";
  for (const [value, label] of Object.entries(names)) if (takes[value]) legacy.append(new Option(label, value));
  $("take").append(generated, legacy);
  $("take").onchange = () => loadTake();
  $("mode").onchange = () => {
    const p = take.events.some(e => e[1] === "select") ? take.player : lastPlayer;
    pauseForMode();
    hideHelp();
    adc = knobCenter(Math.min(monitorMode() ? 2 : 6, p));
    seek(cursor, true);
  };
  $("restart").onclick = () => seek(0);
  $("seek").oninput = e => seek(Number(e.target.value));
  $("seek").onkeydown = e => {
    if (!["ArrowLeft","ArrowRight","ArrowDown","ArrowUp"].includes(e.key)) return;
    e.preventDefault();
    const change = ["ArrowRight","ArrowUp"].includes(e.key) ? 100000 : -100000;
    seek(Math.min(end, Math.max(0, cursor + change)));
  };
  $("play").onclick = toggle;
  $("step").onclick = step;
  $("loss").onclick = () => { dropped = !dropped; paint(); };
  $("mute").onclick = () => { board.mute(manualMute = !manualMute); board.sample(); paint(); };
  $("policy").onchange = () => { board.policy(Number($("policy").value)); board.sample(); paint(); };
  $("override").onclick = () => { board.local_play(); board.sample(); paint(); };
  $("pitch").oninput = () => {
    pauseForMode();
    pitchOverride = Number($("pitch").value);
    loadEvents();
    seek(cursor);
  };
  $("key").onclick = () => {
    board.key();
    if (!playing) board.sample();
    result = "P2 key injected";
    paint();
  };
  $("help").onclick = () => $("guide").showModal();
  $("close").onclick = () => $("guide").close();
  document.addEventListener("keydown", e => {
    if (e.defaultPrevented || e.altKey || e.ctrlKey || e.metaKey || $("guide").open ||
        e.target.matches("input,select,#oled")) return;
    if (/^[1-6]$/.test(e.key) && (!monitorMode() || Number(e.key) <= 2)) turn(knobCenter(Number(e.key)));
    if (e.key === "ArrowRight") $("step").click();
    if (e.code === "Space" && !e.target.matches("button")) { e.preventDefault(); toggle(); }
  });
  document.addEventListener("visibilitychange", () => { if (document.hidden) pause(); });
  makePanel();
  for (const p of [1,2]) $("labels").append(playerButton(p));
  for (const p of [1,2]) {
    const tag = document.createElement("span");
    tag.textContent = "TR" + p;
    tag.dataset.help = "TR" + p + " timeline";
    tag.tabIndex = 0;
    $("labels").append(tag);
  }
  setupInspector();
  loadTake(true);
  new ResizeObserver(drawTracks).observe($("beats").parentElement);
}
function pauseForMode() {
  playing = false;
  cancelAnimationFrame(frame);
}
