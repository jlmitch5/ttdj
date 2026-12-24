// Field IDs and bounds come from the renderer. This layer explains the
// current firmware values and never sends a control or observation.
const fieldNames = ["Clock source","Clock state","Rack BPM","Shared health","Player ID","Selection arrow",
  "Tempo master","Motion candidate","Transport","Beat within bar","Deck BPM","Musical key",
  "Camelot code","Master Tempo","Pitch estimate condition","Estimated key","Residual cents","Selected key"];
const legacyNames = ["Firmware and player","USB progress","USB error","Beat or USB configuration",
  "Reported BPM or endpoint","Key or adapter MAC","Trigger counts or match counters","Key estimate or frame drops"];
const legacyHelp = [
  "I1 shows its firmware ID, knob player, diagnostic run number and heartbeat.",
  "USB speed and the current receive or adapter setup step. PASSIVE means the bench responder is idle.",
  "The last USB error and its driver code. VBUS is a callback, not a measurement.",
  "The last accepted player and beat position, or the adapter configuration before a beat arrives.",
  "The last accepted packet tempo, or the receive pipe before beats arrive. I1 keeps this BPM through silence.",
  "The separate P2 key preview expires after 1.5 seconds. MT? means the key preview gives no Master Tempo state.",
  "TR1 rises on accepted arrivals. TR2 rises on the source’s downbeat. Both counters restart on a player change.",
  "IF OFF estimates the varispeed key if Master Tempo is off. DROP counts malformed frame assembly."
];
const age = ms => ms === 0xffffffff ? "unavailable" : ms + " ms";
const meta = ["no key request","key pending","key matched","key unavailable","key timeout"];
const tri = (d, bit) => !(d.known & bit) ? "?" : d.flags & bit ? "on" : "off";
let fields = [], helpTarget, pinned = false, focusField = 0;

function configureFields() {
  fields = [];
  if (monitorMode()) {
    for (let index = 0, ptr; (ptr = board.field(index)); ++index) {
      const [id,p,x,y,w] = new Uint8Array(board.memory.buffer, ptr, 5);
      fields.push({index,id,p,x,y,w,h:8,name:fieldNames[id]});
    }
  } else {
    fields = legacyNames.map((name,index) => ({index,y:index*8,x:0,w:128,h:8,name}));
  }
  const list = $("fieldList");
  const selected = list.value;
  list.replaceChildren(...fields.map(f =>
    new Option((f.p ? "P" + f.p + " · " : "") + f.name, f.index)));
  if (selected !== "" && fields[Number(selected)]) list.value = selected;
  else { list.value = "0"; focusField = 0; hideHelp(); }
}

function clockHelp(c) {
  return [
    "Waiting for a credible beat from the selected player. Gates are silent.",
    "The first beat seeded the oscillator. Three consistent beats establish lock.",
    "The local oscillator follows the selected player. Small phase and tempo corrections preserve continuous output.",
    "Selected beats are missing. The oscillator continues at its last trusted pace and bar phase.",
    "The oscillator is converging on the selected deck’s tempo and phase. Matching BPM can still leave a beat offset.",
    "The oscillator keeps phase while a stop latch or manual mute suppresses new gate pulses."
  ][c.state];
}
function pitchName(key, cents) {
  return cString(board.key_label(key),4) + (cents ? " " + signed(cents) + "c" : "");
}
function deckHelp(f, d, value) {
  const beat = "Beat arrival age " + age(d.beatAge) + ".";
  const status = d.status ? "Synthetic status age " + age(d.statusAge) + "." :
    "Current status is unavailable. Beat broadcasts carry no value for this field.";
  const key = d.key < 24 ? "Matched metadata for track " + d.track + " from P" + d.source +
    ", slot " + d.slot + ", type " + d.type + ". Reply age " + age(d.keyAge) + ". " + status :
    "Key unknown · " + meta[d.metadata] + ". " + status;
  const mtSource = d.localMt ? "The star marks a local setting. Match it to the XZ light with the front button. " :
    "This take supplies the switch state. A front press overrides it locally. ";
  const estimate = () => {
    if (value === "--") return "Estimate unavailable without valid key and speed evidence. " + key;
    if (d.effectiveMt) return "Master Tempo is on. Pitch stays at the source key. " + mtSource + key;
    const change = (d.speed / 1048576 - 1) * 100;
    const shift = Math.round(1200 * Math.log2(d.speed / 1048576));
    return "With Master Tempo off, " +
      signed(change,2) + "% changes pitch by " + signed(shift) + " cents. The nearest key is " +
      Math.abs(d.cents) + " cents " + (d.cents < 0 ? "above" : d.cents > 0 ? "below" : "from") +
      " the sounding pitch. " + mtSource + key;
  };
  switch (f.id) {
    case 4: return "PRO DJ LINK player " + f.p + ". The two columns retain independent histories.";
    case 5: return value ? "This is the rack clock’s current or last trusted source." :
      "The knob is following the other deck. This deck still receives observations.";
    case 6: return "Tempo master is " + tri(d,1) + ". Master observation age " + age(d.masterAge) +
      ". This DJ Link role is separate from Master Tempo pitch lock." +
      (d.masterRole === 2 ? " This master has no usable beat grid." : "");
    case 7: return value ? "A short-lived candidate based on beat or position evidence. Age " + age(d.noteAge) +
      ". A jump to a saved cue alone cannot identify a physical hot-cue press." :
      "No current motion annotation. The bar and rack clock have their own phase.";
    case 8: return "Only fresh, explicit transport can change the stop latch. Silence gives no transport state. " + status;
    case 9: return d.beatFresh ? "Reported deck position within a four-beat bar. " + beat :
      "No recent beat position. The rack still maintains its own four-beat bar. " + beat;
    case 10: return d.beatFresh ? "Packet BPM uses base " + (d.base/100).toFixed(2) + " × Q20 speed " + d.beatSpeed +
      ". This is the deck tempo. " + beat : "No fresh deck BPM. The rack BPM reflects its own oscillator. " + beat;
    case 11: return "The track’s source musical key, with its recorded mode and pitch class. " + key;
    case 12: return "Camelot notation for the source key. A is minor and B is major. " + key;
    case 13: return "Master Tempo locks pitch independently of the beat master. " + mtSource +
      (d.mt === 255 ? "The deck has supplied no MT reading." : status);
    case 14: return "HELD uses the analyzed key with MT on. EST adjusts the key for playback speed with MT off. " + mtSource;
    case 15: case 16: return estimate();
    default: return "";
  }
}

function fieldInfo(f) {
  if (f.index == null) return [f.name, "Spacing separates the two decks and their fields. The rack clock is above and shared health is below."];
  if (!monitorMode()) return [f.name + " · " + readLine(f.index), legacyHelp[f.index]];
  const value = cString(board.value(f.index), 19);
  const c = rack();
  let body;
  switch (f.id) {
    case 0: body = c.auto
      ? "Auto Master uses a single fresh playing master and its beat broadcasts. The rack holds phase while status is missing or a handoff is incomplete."
      : "The knob has a manual deck selected. Center it to follow the reported tempo master."; break;
    case 1: body = clockHelp(c) + " Phase error " + signed(c.error,1) +
      " ms. Lock requires three consistent beats within 10 ms and 0.25% of the target period. " +
      "A locked clock tolerates isolated late beats. Selected beat age " + age(c.age) + "."; break;
    case 2: body = "This BPM comes from the oscillator period. It can differ from the deck BPM during a slew or packet loss."; break;
    case 3: body = "Shared health prioritizes USB, status, beat loss and key failures in that order. Check the inspector for overlapping conditions."; break;
    case 17: {
      const h = rackPitch();
      const d = deck(c.player);
      body = h.target === 255
        ? (d.key === 255 ? "The selected deck’s analyzed key is unavailable." :
           "The selected deck needs a fresh, usable speed reading for its varispeed estimate.")
        : (h.mt === 1 ? "Master Tempo is on. This is the selected deck’s analyzed key." :
           "Master Tempo is off. This is the selected deck’s speed-adjusted key estimate.") +
          (d.localMt ? " MT is set locally on Teletype." : "") +
          (h.slewing ? " The rack’s pitch reference is gliding from " +
            pitchName(h.tracked,h.trackedCents) + " toward this key." : "");
      break;
    }
    default: body = deckHelp(f, deck(f.p), value);
  }
  const display = f.id === 15 && value !== "--"
    ? value + " " + cString(board.value(f.index+1), 19).replace("-", "−") :
      value.replace(/ -(?=\d)/," −").replace(/^-/,"−").replace(/^−-/,"--");
  return [(f.p ? "P" + f.p + " · " : "") + f.name + (display ? " · " + display : " · clear"), body];
}

const helpControls = {
  knob: ["Player knob","In Deck Monitor, choose P1 to the left, Auto Master in the center or P2 to the right. I1 uses six player bins."],
  usb: ["USB host","Full-speed CDC-ECM receive simulation. The USB scenario disconnects and re-enumerates this adapter."],
  front: ["Front button","I1 shows the switch for inspection only."],
  take: ["Scenario","Synthetic takes inject explicit observations. XDJ-XZ captures replay their original beat broadcast payloads."],
  mode: ["Firmware","Deck Monitor runs a local oscillator. I1 fires from selected beat arrivals, subject to its 50-tick output guard."],
  play: ["Replay transport","Play or pause virtual time. Pausing here sends no transport event to either deck."],
  restart: ["Restart","Rebuild virtual firmware state from time zero."],
  step: ["Step","Advance to the next meaningful replay event or gate transition. In I1, step through incoming events."],
  speed: ["Playback speed","Scale the rate at which browser time advances. Pitch and firmware time stay in their original units."],
  pitch: ["P2 pitch","Replace P2’s synthetic fader setting in 0.05% increments. This rebuilds the run at the current playhead."],
  policy: ["Confirmed stop policy","Mute new pulses and retain internal phase, or keep physical gates pulsing during a confirmed stop."],
  loss: ["P2 broadcast loss","Suppress or restore future P2 beat deliveries. Synthetic status keeps its independent cadence."],
  mute: ["Manual gate mute","Suppress new gate pulses in every clock state. A high pulse completes at its scheduled falling edge."],
  override: ["Clear stop latch","Locally clear the selected deck’s stop latch. A later confirmed stop may set the latch again."],
  count1: ["TR1 count","Rises emitted by the board. TR1 is the quarter-beat clock."],
  count2: ["TR2 count","Rises emitted by the board. TR2 coincides with TR1 on local beat one."],
  run: ["TR3 Run level", "High while the selected deck is freshly PLAY or LOOPING; low for an explicit non-playing transport or unknown after expiry."],
  key: ["I1 P2 key preview","Inject a separate B minor key sample with unknown Master Tempo and a +5.10% varispeed example."],
  seek: ["Replay timeline","Input and output lanes share this time axis. Scrub to rebuild state at a time. Tall input marks indicate beat one. Green tracks show pin transitions."],
  inspect: ["Signal inspector","Clock and deck values come from firmware snapshots. A filtered or stale observation can appear here without ever starting a gate."]
};
function panelInfo(el) {
  if (el.id === "front" && monitorMode()) {
    const p = board.mt_target();
    return ["Front button · Master Tempo", (p ? "Tap to turn P" + p + " MT " +
      (deck(p).effectiveMt ? "off" : "on") + ". " : "No clear target. A press has no effect. ") +
      "P1 and P2 keep separate settings. Auto follows the reported master. Match the XZ lights manually."];
  }
  if (el.dataset.marker) return [el.dataset.marker, "Scripted event at " + time(Number(el.dataset.time)) +
    ". This marker is an input or observation cue. Watch the signal and gate lanes to see how the firmware responds."];
  if (el.id === "seek" && helpTarget?.hoverAt != null) {
    const t = helpTarget.hoverAt;
    const row = helpTarget.lane;
    const lane = ["P1 input","P2 input","TR1 output","TR2 output","TR3 Run"][row] ?? "Timeline";
    const marker = take.markers.find(([us]) => Math.abs(us-t) < end * .012);
    return [lane + " · " + time(t), marker ? marker[1] + ". " + helpControls.seek[1] : helpControls.seek[1]];
  }
  if (helpControls[el.id]) {
    const [title, text] = helpControls[el.id];
    const extra = el.id === "usb" ? (connected ? " Adapter attached." : " Adapter disconnected.") :
      el.id === "count1" || el.id === "count2" ? " Count " + el.value + "." : "";
    return [title, text + extra];
  }
  const title = el.dataset.help;
  const trigger = /^Trigger output ([1-4])/.exec(title);
  if (trigger) {
    const n = Number(trigger[1]), high = Boolean(board.pins() & (1 << (n-1)));
    const what = ["Quarter-beat output.","Downbeat output, high beside TR1 on beat one.",
      "Run level from the selected deck's explicit transport.","Idle gate."][n-1];
    return [title + " · " + (high ? "high" : "low"), what + " Lamps can linger after a pin falls."];
  }
  if (title.startsWith("CV output")) return [title + " · 0 V", "The firmware initializes all CV outputs to zero."];
  if (title.startsWith("TR")) return [title, "Shows actual rises and pulse widths observed on the board pin."];
  if (title === "Player selection") return [el.dataset.player === "0" ? "Auto Master" : "Select P" + el.dataset.player, helpControls.knob[1]];
  return [title, "Simulated panel input for inspection. Neither diagnostic routes it into the clock."];
}

function paintInspector(c) {
  const p = $("inspect");
  if (monitorMode()) {
    const source = c.auto ? (c.masterWait ? "Auto · waiting for master beats" : "Auto · P" + c.player) : "P" + c.player;
    const summary = [states[c.state] + " · " + source + " · phase " + signed(c.error,1) + " ms",
      "Last accepted source beat " + age(c.age) + " · USB " + (c.usb ? "ready" : "down"),
      "TR3 Run " + ["unknown","high","low"][c.run]];
    const h = rackPitch();
    if (h.target !== 255) {
      summary.push("Selected key " + pitchName(h.target,h.targetCents));
      if (h.slewing) summary.push("Rack pitch reference " + pitchName(h.tracked,h.trackedCents) + " → " +
        pitchName(h.target,h.targetCents));
    }
    for (const player of [1,2]) {
      const d = deck(player);
      summary.push("P" + player + " · MT " + (d.effectiveMt ? "on" : "off") + (d.localMt ? " (local)" : "") +
        " · beat " + age(d.beatAge) + " · status " + age(d.statusAge),
        d.repeats + " repeats · " + d.invalid + " invalid · " + d.stale + " stale · " + d.failed + " key failures",
        "Master " + tri(d,1) + " · sync " + tri(d,2) + " · on-air " + tri(d,4) + " · " + meta[d.metadata]);
    }
    p.textContent = summary.join("\n");
  } else {
    p.textContent = "I1 · P" + board.player() + "\nArrival-driven pulses · 50 ms guard\n" +
      "Last BPM " + (board.bpm100()/100).toFixed(2) + " · position " + (board.position() || "unknown") +
      "\nSynthetic status and request replies are ignored.";
  }
  if (!playing) $("oled").setAttribute("aria-label", monitorMode() ?
    "Teletype display, P" + c.player + " " + states[c.state] + ". Use arrows to explore its fields." :
    "I1 Teletype display. Use arrows to explore diagnostic rows.");
  renderHelp();
}

function hideHelp() {
  if (helpTarget) helpTarget.el.removeAttribute("aria-describedby");
  helpTarget = null;
  pinned = false;
  $("fieldHelp").hidden = $("fieldHighlight").hidden = true;
}
function showHelp(target, pin = false) {
  if (pinned && !pin) return;
  if (pin && pinned && target.el === helpTarget?.el && target.field?.index === helpTarget?.field?.index) {
    hideHelp();
    return;
  }
  if (helpTarget && target.el !== helpTarget.el) helpTarget.el.removeAttribute("aria-describedby");
  helpTarget = target;
  pinned = pin;
  target.el.setAttribute("aria-describedby","fieldHelp");
  renderHelp();
}
function renderHelp() {
  if (!helpTarget) return;
  const {el, field} = helpTarget;
  if (field && fields[field.index] && fields[field.index].id !== field.id) { hideHelp(); return; }
  const h = $("fieldHelp");
  const [value, text] = field ? fieldInfo(field) : panelInfo(el);
  $("helpValue").textContent = value;
  $("helpText").textContent = text;
  h.hidden = false;
  const r = (field ? $("oled") : el).getBoundingClientRect();
  const gap = 10, w = h.offsetWidth, ht = h.offsetHeight;
  let left = r.right + gap, top = field ? r.top + r.height * field.y / 64 : r.top;
  if (left + w > innerWidth - gap) {
    left = Math.max(gap, Math.min(r.left, innerWidth - w - gap));
    top = r.bottom + gap;
    if (top + ht > innerHeight - gap) top = r.top - ht - gap;
  }
  h.style.left = Math.max(gap,left) + "px";
  h.style.top = Math.max(gap,Math.min(top, innerHeight - ht - gap)) + "px";
  const outline = $("fieldHighlight");
  outline.hidden = !field;
  if (field) {
    outline.style.left = field.x / 128 * 100 + "%";
    outline.style.top = field.y / 64 * 100 + "%";
    outline.style.width = field.w / 128 * 100 + "%";
    outline.style.height = field.h / 64 * 100 + "%";
  }
}
function hitField(e) {
  const r = $("oled").getBoundingClientRect();
  const x = (e.clientX-r.left)*128/r.width, y = (e.clientY-r.top)*64/r.height;
  return fields.find(f => x >= f.x && x < f.x+f.w && y >= f.y && y < f.y+f.h) ??
    {x:x < 63 ? 0 : x < 65 ? 63 : 65, y:Math.floor(y/8)*8,
      w:x < 63 || x >= 65 ? 63 : 2, h:8, name:"OLED row " + (Math.floor(y/8)+1)};
}
function setupInspector() {
  const oled = $("oled"), list = $("fieldList");
  document.querySelectorAll("[title]").forEach(el => el.removeAttribute("title"));
  for (const id of ["count1","count2","inspect"]) $(id).tabIndex = 0;
  oled.onpointermove = e => showHelp({el:oled,field:hitField(e)});
  oled.onpointerleave = () => { if (!pinned && helpTarget?.el === oled) hideHelp(); };
  oled.onclick = e => showHelp({el:oled,field:hitField(e)}, true);
  oled.onfocus = () => showHelp({el:oled,field:fields[focusField]});
  oled.onblur = () => { if (!pinned && helpTarget?.el === oled) hideHelp(); };
  oled.onkeydown = e => {
    if (e.key === "Enter" || e.code === "Space") {
      e.preventDefault();
      showHelp({el:oled,field:fields[focusField]}, true);
    } else if (e.key.startsWith("Arrow")) {
      e.preventDefault();
      focusField = (focusField + (["ArrowRight","ArrowDown"].includes(e.key) ? 1 : -1) + fields.length) % fields.length;
      pinned = false;
      list.value = focusField;
      showHelp({el:oled,field:fields[focusField]});
    }
  };
  list.onfocus = () => showHelp({el:list,field:fields[Number(list.value)]});
  list.onchange = () => {
    focusField = Number(list.value);
    pinned = false;
    showHelp({el:list,field:fields[focusField]}, true);
  };
  list.onblur = () => { if (!pinned && helpTarget?.el === list) hideHelp(); };
  const match = target => target.closest("[data-help],"+Object.keys(helpControls).map(id => "#" + id).join(","));
  document.addEventListener("focusin", e => {
    const el = match(e.target);
    if (el) showHelp({el});
  });
  document.addEventListener("focusout", e => { if (!pinned && match(e.target) === helpTarget?.el) hideHelp(); });
  document.addEventListener("pointerover", e => {
    const el = match(e.target);
    if (el && el !== helpTarget?.el) showHelp({el});
  });
  document.addEventListener("pointerout", e => {
    const el = match(e.target);
    if (!pinned && el && el === helpTarget?.el && !el.contains(e.relatedTarget)) hideHelp();
  });
  $("seek").onpointermove = e => {
    const r = e.currentTarget.getBoundingClientRect();
    showHelp({el:e.currentTarget, hoverAt:Math.round((e.clientX-r.left)/r.width*end),
              lane:Math.floor((e.clientY-r.top)/LANE)});
  };
  $("markers").onclick = e => {
    const el = e.target.closest("[data-marker]");
    if (el) showHelp({el}, true);
  };
  document.addEventListener("keydown", e => { if (e.key === "Escape") hideHelp(); });
  window.addEventListener("resize", renderHelp);
  window.addEventListener("scroll", renderHelp, {passive:true});
}
