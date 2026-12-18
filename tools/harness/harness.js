"use strict";
const firmware = new WebAssembly.Module(Uint8Array.from(atob("__BOARD__"), c => c.charCodeAt(0)));
const takes = __TAKES__;
const names = {
  dual: "Two decks", loop4_retry: "4-beat loop", loop8: "8-beat loop",
  transport: "Pause & resume", sweep: "Tempo sweep", steady: "5 min at 127 BPM", test: "Two bars at 120 BPM"
};
const $ = id => document.getElementById(id);
const pad = (n, size = 2) => String(n).padStart(size, "0");
const time = us => pad(Math.floor(us / 60000000)) + ":" + pad(Math.floor(us / 1000000) % 60)
                 + "." + pad(Math.floor(us / 1000) % 1000, 3);
const center = player => Math.round((player - 0.5) * 4096 / 6);
let board, payload, pixels, events, players, end, cursor, index, result;
let adc = center(2), playing = false, lastFrame, lastPlayer;
const lights = Array(4).fill(-Infinity);
const ctx = $("oled").getContext("2d");
const image = ctx.createImageData(128, 64);
const decoder = new TextDecoder();

function coldStart() {
  board = new WebAssembly.Instance(firmware).exports;
  board.boot(adc);
  pixels = new Uint8Array(board.memory.buffer, board.screen(), 128 * 64);
  payload = new Uint8Array(board.memory.buffer, board.payload(), 96);
  index = cursor = 0;
  lights.fill(-Infinity);
  result = "Waiting for input";
}

// Preserve microsecond arrival order even when several packets share a tick.
// The board's interrupt clock advances independently of browser frame rate.
function runTo(target) {
  const previousIndex = index;
  while (index < events.length && events[index].us <= target) {
    const event = events[index++];
    board.advance(Math.floor(event.us / 1000));
    payload.set(event.data);
    const mask = board.beat();
    if (mask && playing) {
      const now = performance.now();
      lights.forEach((_, i) => { if (mask & (1 << i)) lights[i] = now; });
    }
    result = mask === 3 ? "TR1 + TR2" : mask ? "TR1" :
      event.player !== board.player() ? "Other player" : "Suppressed · 50 ms guard";
  }
  cursor = target;
  board.advance(Math.floor(target / 1000));
  if (previousIndex === index && lastPlayer !== board.player()) result = "Following P" + board.player();
}

function seek(target) {
  coldStart();
  runTo(target);
  board.sample();
  if (target === end) pause();
  lastFrame = performance.now();
  paint();
}

function loadTake(initial = false) {
  playing = false;
  const name = $("take").value;
  events = takes[name].map(([us, hex]) => {
    const data = Uint8Array.from(hex.match(/../g), pair => parseInt(pair, 16));
    return {us, data, player:data[0x21], position:data[0x5c]};
  });
  players = [...new Set(events.map(e => e.player))].sort();
  $("labels").replaceChildren(...players.map(p => playerButton(p)));
  $("source").textContent = name === "test" ? "Synthetic input" : "XDJ-XZ capture";
  end = events.at(-1).us + 600000; // let the final pulse fall and OLED settle
  $("seek").max = end;
  $("duration").textContent = " / " + time(end);
  adc = center(players.includes(2) ? 2 : players[0]);
  const cue = initial && name === "dual" && events.find(e => e.player === 2 && e.position === 1);
  lastPlayer = null;
  seek(cue ? cue.us : 0);
}

function readLine(i) {
  const raw = new Uint8Array(board.memory.buffer, board.line(i), 22);
  return decoder.decode(raw.subarray(0, raw.indexOf(0)));
}

function paint() {
  const player = board.player();
  if (lastPlayer !== player) {
    lastPlayer = player;
    document.querySelectorAll("[data-player]").forEach(b =>
      b.setAttribute("aria-pressed", Number(b.dataset.player) === player));
    drawTracks();
  }
  for (let i = 0; i < pixels.length; ++i) {
    const v = pixels[i] * 17;
    image.data[i*4] = v;
    image.data[i*4+1] = v * .968;
    image.data[i*4+2] = v * .52;
    image.data[i*4+3] = v ? 255 : 0;
  }
  ctx.putImageData(image, 0, 0);
  $("oled").setAttribute("aria-label", Array.from({length:8}, (_, i) => readLine(i)).join("\n"));
  $("player").textContent = "P" + player + " · ID " + pad(board.run_id());
  $("knob").style.setProperty("--turn", (adc / 4095 * 300 - 150) + "deg");
  $("knob").setAttribute("aria-valuenow", adc);
  $("knob").setAttribute("aria-valuetext", $("player").textContent);
  $("count1").textContent = pad(board.tr1(), 3);
  $("count2").textContent = pad(board.tr2(), 3);
  lights.forEach((t, i) => $("lamp" + (i+1)).classList.toggle("lit",
    !!(board.pins() & (1 << i)) || (playing && performance.now() - t < 95)));
  if (inspected) showSignal();
  $("time").textContent = time(cursor);
  $("seek").value = cursor;
  $("seek").setAttribute("aria-valuetext", time(cursor));
  $("head").style.left = (cursor / end * 100) + "%";
  $("packet").textContent = "Packet " + index + " / " + events.length;
  const e = events[index - 1];
  $("detail").textContent = e ? "P" + e.player + " · Beat " + e.position + " · " + time(e.us) : "";
  $("result").textContent = result;
  $("step").disabled = cursor >= end;
  $("key").disabled = player !== 2 || cursor >= end;
  if ($("play").dataset.state !== String(playing)) {
    $("play").dataset.state = playing;
    $("play").innerHTML = playing ?
      '<svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14" style="stroke-width:4"/></svg>Pause' :
      '<svg viewBox="0 0 24 24"><path fill="currentColor" d="M6 4v16l13-8z"/></svg>Play';
  }
}

function drawTracks() {
  const canvas = $("beats"), width = canvas.clientWidth, height = 46 * players.length;
  const scale = devicePixelRatio;
  canvas.style.height = height + "px";
  canvas.width = width * scale;
  canvas.height = height * scale;
  const c = canvas.getContext("2d");
  c.scale(scale, scale);
  players.forEach((p, i) => {
    const y = i * 46, selected = board.player() === p;
    c.fillStyle = selected ? "#f6efd0" : "#eeeee9";
    c.fillRect(0, y, width, 46);
    c.fillStyle = selected ? "#e1d6a9" : "#d5d5cd";
    for (let j = 1; j < 10; ++j) c.fillRect(Math.round(j * width / 10), y, 1, 46);
    for (const e of events) {
      if (e.player !== p) continue;
      const down = e.position === 1, h = down ? 30 : 16;
      c.fillStyle = selected ? (down ? "#75551b" : "#c09735") : (down ? "#525752" : "#93978f");
      const w = Math.min(3, width / events.length * .54);
      c.fillRect(Math.round(e.us / end * width), y + (46 - h) / 2, w, h);
    }
  });
}

function pause() {
  playing = false;
  cancelAnimationFrame(frame);
  board.sample();
  paint();
}
let frame;
function tick(now) {
  const dt = Math.max(0, now - lastFrame);
  lastFrame = now;
  runTo(Math.min(end, cursor + dt * 1000 * Number($("speed").value)));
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

function turn(value) {
  adc = Math.min(4095, Math.max(0, Math.round(value)));
  board.turn(adc);
  if (!playing) board.sample();
  if (board.player() !== lastPlayer) result = "Following P" + board.player();
  paint();
}

function playerButton(p) {
  const b = document.createElement("button");
  b.textContent = "P" + p;
  b.dataset.player = p;
  b.title = "Select player " + p;
  b.onclick = () => turn(center(p));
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

function momentary(button, name, set) {
  const press = down => {
    set(down);
    button.setAttribute("aria-pressed", down);
    inspected = () => name + (down ? " · held" : " · released") + " · unused by I1";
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
    b.title = name;
    b.innerHTML = "<span>" + label + "</span>";
    if (lamp) b.appendChild(document.createElement("em")).id = lamp;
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
      + ["", " · beat", " · downbeat", " · unused by I1", " · unused by I1"][i]);
    inspect(cv, () => "CV" + i + " · 0 V · unused by I1");
  }
  for (let i = 1; i <= 6; ++i) $("dial").append(playerButton(i));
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

for (const [value, text] of Object.entries(names)) {
  if (takes[value]) $("take").add(new Option(text, value));
}
$("take").onchange = () => { cancelAnimationFrame(frame); loadTake(); };
$("restart").onclick = () => seek(0);
$("seek").oninput = e => seek(Number(e.target.value));
$("play").onclick = toggle;
$("step").onclick = () => {
  pause();
  runTo(events[index]?.us ?? end);
  board.sample();
  paint();
};
$("key").onclick = () => {
  board.key();
  if (!playing) board.sample();
  result = "P2 key injected";
  paint();
};
$("help").onclick = () => { pause(); $("guide").showModal(); };
$("close").onclick = () => $("guide").close();
document.addEventListener("keydown", e => {
  if (e.altKey || e.ctrlKey || e.metaKey || $("guide").open || e.target.matches("input,select")) return;
  if (/^[1-6]$/.test(e.key)) turn(center(Number(e.key)));
  if (e.key === "ArrowRight") $("step").click();
  if (e.code === "Space" && !e.target.matches("button")) { e.preventDefault(); toggle(); }
});
document.addEventListener("visibilitychange", () => { if (document.hidden) pause(); });
makePanel();
loadTake(true);
new ResizeObserver(drawTracks).observe($("beats").parentElement);
