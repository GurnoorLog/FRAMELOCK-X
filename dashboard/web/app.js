const $ = id => document.getElementById(id);
const icons = {
  map: "M3 5l6-2 6 2 6-2v16l-6 2-6-2-6 2zM9 3v16m6-14v16",
  wave: "M2 12h4l3-7 4 14 3-7h6", flask: "M9 3h6m-5 0v7l-6 9q-.6 2 2 2h12q2 0 2-2l-6-9V3M7 16h10",
  list: "M8 6h12M8 12h12M8 18h12M4 6h.1M4 12h.1M4 18h.1",
  inspect: "M4 3h12l4 4v14H4zM8 10h8m-8 4h8m-8 4h5",
  folder: "M3 6h7l2 2h9v12H3z", crosshair: "M12 2v6m0 8v6M2 12h6m8 0h6M12 6a6 6 0 1 0 0 12 6 6 0 1 0 0-12",
  sliders: "M5 3v18m7-18v18m7-18v18M3 8h4m3 8h4m3-7h4",
  chevron: "m6 9 6 6 6-6", back: "M5 6v12m13-12-9 6 9 6z", forward: "M19 6v12m-13-12 9 6-9 6z",
  play: "m8 5 12 7-12 7z", pause: "M8 5v14m8-14v14",
  focus: "M9 4H4v5m11-5h5v5M4 15v5h5m11-5v5h-5m-5-8h4",
};
function icon(name) {
  return '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="' + icons[name] + '"/></svg>';
}
const views = [["Spatial Workspace","map"],["Signals","wave"],["Experiments","flask"],["Event Log","list"],["Evidence","inspect"]];
const railLabels = ["Spatial","Signals","Experiments","Event Log","Evidence"];
const scenarioGroups = {
  "Motion and faults":[
    ["healthy","Healthy step"],["fault","Optical registration shift"],["stale","Stale capture"],["missing","Reference tracking loss"],
    ["encoder","Encoder discrepancy"],["reference","Reference discrepancy"],["ambiguous","Ambiguous multi-fault"],["expired","Expired proposal"],
  ],
  "Revalidation":[["begin","Begin revalidation"],["finish","Finish revalidation"],["restart","Restart safety service"]],
  "Independent witness":[
    ["shared","Shared primary offset"],["witness-bad","Witness range bias"],["witness-correlated","Witness and encoder offset"],
    ["witness-stale","Stale witness"],["witness-lost","Missing witness"],["witness-cal","Witness calibration mismatch"],
  ],
};
const actions = new Map(Object.values(scenarioGroups).flat());
const recoveryActions = {
  "recovery-begin":"Begin revalidation", "recovery-collect":"Collect qualifying sets",
  "recovery-finish":"Request finish",
};
for (const [key,label] of Object.entries(recoveryActions)) actions.set(key,label);
actions.set("reconcile","Read authoritative status");
const palette = {pose:"#63d1bb",encoder:"#7caddf",optical:"#ba9cdd",reference:"#e3b26f",planned:"#bec9d7"};
const layers = Object.keys(palette);
const layerLabels = {pose:"Committed pose", encoder:"Encoder", optical:"Optical", reference:"Reference", planned:"Proposed pose"};
const reasonText = {
  CONSUMED:"Safety committed the exact proposal before replying.",
  AGREEMENT:"The sampled observations agree within the configured limits.",
  AMBIGUOUS:"Spatial measurements disagree. A unique faulty source could not be identified.",
  RECOVERY_REQUIRED:"Motion remains held until explicit revalidation completes.",
  RECOVERY_PENDING:"The new epoch needs fresh, qualifying observations and explicit finish.",
  RECOVERED:"Safety completed revalidation for the current epoch.",
  STALE:"The current evidence or proposal exceeded its allowed age.",
  STARTUP:"The authority is waiting for eligible observations or restart recovery.",
  MISSING:"At least one required observation was absent.",
  EXPIRED:"The proposal deadline elapsed before it could be consumed.",
  WITNESS_DISAGREEMENT:"Survey ranges and primary position disagree. The source of the error is ambiguous.",
  WITNESS_MISSING:"The required independent witness did not deliver a packet.",
  WITNESS_STALE:"The witness capture is too old or outside the sample window.",
  WITNESS_METADATA:"The witness packet or calibration identity failed validation.",
  WITNESS_UNOBSERVABLE:"The landmark geometry cannot constrain the required translation.",
};
const state = {
  view:0, mode:"replay", index:0, replay:[], replayName:"Native scenario sequence", live:[],
  online:false, status:null, session:null, busy:false, token:null, liveMessage:"",
  timer:null, zoom:1, offset:[0,0], focus:false, surveyFit:"", rangeCircles:false, conditioning:false,
  hidden:new Set(), inspectorOpen:new Map(), experimentRows:[], witnessRows:[],
  witnessReplay:[], experimentVersion:"archived", family:"All families", eventFilter:"All events",
};
let nativeViewer;
let showNativeViewer = false;
const escape = value => String(value ?? "—").replace(/[&<>"']/g, c => ({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]));
const format = (value, digits=3) => Number.isFinite(value) ? value.toFixed(digits) : "—";
const isPose = pose => Array.isArray(pose) && pose.length === 3 &&
  pose.every(value => Number.isFinite(value) && Math.abs(value) <= 1000);
const eventPose = event => event ? [event.x_m,event.y_m,event.heading_rad] : null;
const label = frame => actions.get(frame?.action) || frame?.action || "—";
const frames = () => state.mode === "live" ? state.live : state.mode === "replay" ? state.replay : [];
const frame = () => frames()[state.index];
const poseKnown = result => result && !result.outcome && isPose(eventPose(result));

document.querySelectorAll("[data-icon]").forEach(element => { element.innerHTML = icon(element.dataset.icon); });
$("navigation").innerHTML = views.map(([name,symbol],i) =>
  '<button data-view="' + i + '" aria-label="'+name+'" title="'+name+'">' +
    icon(symbol) + '<span>'+railLabels[i]+'</span></button>').join("");
$("navigation").querySelectorAll("svg").forEach(svg => svg.setAttribute("data-nav-icon",""));
$("scenario-actions").innerHTML = Object.entries(scenarioGroups).map(([group,items]) =>
  '<div class="scenario-category">'+group+'</div>'+items.map(([key,name]) =>
    '<button data-action="' + key + '">' + escape(name) + '</button>').join("")).join("");

function parseRecording(text) {
  const data = text.trim().split(/\r?\n/).filter(Boolean).map(line => JSON.parse(line));
  if (data.length > 10000 || data.some(row =>
    row?.event !== "workbench_frame" || ![1,2].includes(row.schema) || typeof row.action !== "string" ||
    row.result?.env !== "qnx" || !isPose(eventPose(row.result)) ||
    !Array.isArray(row.observations) || row.observations.length > 3 ||
    row.observations.some(source => !Number.isInteger(source?.source) || source.source < 0 || source.source > 2) ||
    !Array.isArray(row.events) || !isPose(row.registration))) {
    throw Error("Expected FRAMELOCK-X QNX workbench JSONL.");
  }
  return data;
}

function notice(message) {
  $("notice").hidden = !message;
  $("notice").textContent = message;
}

async function request(path, options) {
  const response = await fetch(path, options);
  if (!response.ok) throw Object.assign(Error("Gateway returned HTTP " + response.status), {status:response.status});
  return response.json();
}

async function updateLive(action, epoch) {
  if (state.busy) return;
  state.busy = true;
  state.pendingRecovery = action === "recovery-finish";
  if (state.pendingRecovery && state.status) {
    state.finishRequest = {session:state.session,instance:state.status.instance,epoch};
  }
  if (action) notice("Running " + actions.get(action) + " on QNX…");
  renderChrome();
  if (action && state.view === 0) renderInspection();
  try {
    const data = await request(action ? "/api/action/" + action : "/api/live", action ? {
      method:"POST", headers:{"X-Workbench-Token":state.token,
        ...(epoch === undefined ? {} : {"X-Workbench-Epoch":String(epoch)})},
    } : undefined);
    state.online = data.connected;
    state.status = data.status;
    state.session = data.session;
    state.liveMessage = data.message;
    state.live = data.frames;
    state.frameSequence = data.frame_sequence ?? 0;
    if (state.mode === "live") state.index = Math.max(0, state.live.length-1);
  } catch (error) {
    if (action && error.status === 403) {
      state.token = null;
      try { state.token = (await request("/api/config")).token; } catch {}
      state.liveMessage = "The gateway session changed. Select the scenario again.";
    } else {
      state.online = false;
      state.status = null;
      state.liveMessage = error.message;
    }
  } finally {
    state.busy = false;
    state.pendingRecovery = false;
    if (state.mode === "live") notice(state.liveMessage);
    render();
  }
}

function setMode(mode) {
  stopPlayback();
  state.mode = mode;
  state.index = mode === "live" ? Math.max(0,state.live.length-1) :
    Math.max(0,state.replay.findIndex(entry => entry.action === "fault"));
  resetView();
  notice(mode === "live" ? state.liveMessage : "");
  render();
  if (mode === "live") updateLive();
}

function renderChrome() {
  const mode = state.mode;
  const current = frame();
  document.body.dataset.mode = mode;
  $("connection").classList.toggle("online", state.online);
  $("connection").innerHTML = "<i></i> QNX " + (state.online ? "connected" : "disconnected");
  $("source-label").className = "source-label " + (mode === "live" && !state.online ? "unavailable" : mode);
  $("source-label").innerHTML = "<i></i> " + ({live:state.online ? "Live QNX" : "Live · unavailable", replay:"Replay from QNX", offline:"Offline · no telemetry"}[mode]);
  $("session-name").textContent = mode === "live" ? state.session || "No active guest session" :
    mode === "replay" ? state.replayName : "Offline";
  $("session-detail").textContent = mode === "replay" ? frames().length + " recorded events" :
    mode === "live" && state.session ? "QNX 8.0 · manual ticks" : "Evidence remains available";
  $("footer-state").textContent = mode === "live" ?
    (state.online ? "Safety now: " + (state.status?.state || "—").replaceAll("_"," ") :
      current?.result?.outcome === 2 ? "Transaction outcome unknown" : "Live source unavailable") :
    mode === "replay" ? "Recorded data · " + label(current) : "No telemetry loaded";
  $("native-event").textContent = mode === "replay" && current ? `Event ${state.index+1} / ${frames().length}` : "";
  $("modes").querySelectorAll("button").forEach(button => button.setAttribute("aria-pressed", button.dataset.mode === mode));
  $("navigation").querySelectorAll("button").forEach((button,i) =>
    button.setAttribute("aria-current",i === state.view ? "page" : "false"));
  $("view-title").textContent = views[state.view][0];
  $("scenario-actions").querySelectorAll("button").forEach(button => {
    button.disabled = mode !== "live" || (!state.online && !(button.dataset.action === "restart" && state.session)) || !state.token || state.busy;
  });
  let hint = $("scenario-actions").querySelector("p");
  if (!hint) { hint = document.createElement("p"); $("scenario-actions").prepend(hint); }
  hint.hidden = mode === "live" && state.online && !state.busy;
  hint.textContent = mode === "live" ? (state.busy ? "Waiting for QNX…" :
    state.session ? "Authority unavailable. Restart safety to reconcile." : "No workbench guest session.") :
    "Switch to Live to run scenarios.";
}

function displayResult() {
  if (state.mode !== "live") return frame()?.result;
  if (!state.online) return frame()?.result?.outcome === 2 ? frame().result : null;
  return state.status;
}

function residual(entry, key) {
  const value = entry?.decision?.[key];
  return Number.isFinite(value) ? value * 1000 : null;
}

function inspectorGroup(id, title, body, hint) {
  return '<details class="inspector-group" data-inspector="'+id+'" '+((state.inspectorOpen.get(id) ?? !hint) ? "open" : "")+
    '><summary><span>'+title+'</span>'+(hint ? '<span class="inspector-hint">'+escape(hint)+'</span>' : "")+
    icon("chevron")+'</summary><div class="inspector-content">'+body+'</div></details>';
}

function renderInspection() {
  const current = state.mode === "live" && !state.online ? null : frame();
  const liveResult = displayResult();
  const result = current?.result || liveResult;
  const unknown = state.mode === "live" ? !state.online : !!result?.outcome;
  const reconciled = result?.outcome === 2 && state.mode === "live" && state.online && liveResult;
  const verdictState = (reconciled ? liveResult : result)?.state;
  const verdict = unknown || result?.outcome && !reconciled ? "Unknown" :
    ({VERIFIED:"Verified",REVALIDATING:"Revalidating",INIT:"Awaiting data"}[verdictState] ||
      (verdictState?.startsWith("HOLD") ? "Hold" : "Unknown"));
  const assessment = current?.decision?.reason;
  const reason = result?.outcome === 1 ? "Safety was unavailable before submission. No completion was acknowledged." :
    unknown ? "An authoritative pose cannot currently be confirmed." :
    reconciled ? "The authority supplied its current pose and last committed command." :
    reasonText[assessment === "AMBIGUOUS" || assessment?.startsWith("WITNESS_") ? assessment : result?.reason] ||
      "Select an event or take a Live sample.";
  const actual = state.mode === "live" ? (state.online && poseKnown(liveResult) ? eventPose(liveResult) : null) :
    poseKnown(result) ? eventPose(result) : null;
  const identifiers = liveResult || result;
  const tone = state.mode === "offline" ? "offline" : verdict === "Verified" ? "verified" :
    verdict === "Unknown" ? "unknown" : verdict === "Revalidating" ? "revalidating" :
    verdict === "Hold" ? "hold" : "idle";
  const obs = current?.observations || [];
  const pairRows = [["Encoder / optical","ab_m"],["Encoder / reference","ac_m"],["Optical / reference","bc_m"]].map(([name,key]) => {
    const value = residual(current,key);
    const derived = current?.derived_limits?.[key];
    const limit = key === "ab_m" ? residual(current,"ab_limit_m") :
      Number.isFinite(derived) ? derived*1000 : null;
    return "<tr><td>" + name + '</td><td class="reading' + (limit !== null && value > limit ? " warn" : "") + '">' +
      (value === null ? "—" : format(value,2)) + '</td><td class="reading">' + format(limit,2) + (Number.isFinite(derived) ? '<sup title="Calculated from captured uncertainties and verifier configuration">∗</sup>' : "") + "</td></tr>";
  }).join("");
  const outcome = !result ? "—" : result.outcome === 2 ? "Unknown reply" : result.outcome === 1 ?
    "Unavailable" : result.command ? (result.allow ? "Committed" : "Held") : "—";
  const activeGroup = document.activeElement?.closest("summary")?.parentElement?.dataset.inspector;
  $("inspection").innerHTML =
    '<section class="verdict"><h3 class="subhead">Decision status</h3><span class="decision-badge '+tone+'"><i></i>'+
    (tone === "offline" ? "Offline · Unknown" : verdict) +
    '</span>' + (assessment === "AMBIGUOUS" ? '<span class="decision-code">AMBIGUOUS</span>' : "") +
    '<p class="reason">' + escape(reason) + '</p></section><section class="pose-section"><h3 class="subhead">Authoritative committed pose</h3><div class="measurements">' +
    ["X · m","Y · m","Heading · rad"].map((name,i)=>'<div><span>'+name+"</span><strong>"+format(actual?.[i],5)+"</strong></div>").join("") +
    '</div></section>' + renderRecovery(state.mode === "live" && !state.online ? null : liveResult) +
    renderWitness(current?.decision?.witness, assessment) +
    inspectorGroup("inputs","Observation inputs",'<table><tbody>' +
    ["Encoder","Optical","Reference"].map((name,i) => {
      const sample = obs.find(source => source.source === i);
      const validity = !current ? "—" : !sample ? (obs.length ? "Missing" : "—") :
        !sample.valid || !isPose(sample.pose) ? "Invalid" : sample.age_ms >= 150 ? "Stale" : "Present";
      return "<tr><td>" + name + '</td><td class="' + (validity === "Present" ? "good" : validity === "—" ? "" : "warn") + '">' +
        validity + '</td><td class="reading">' + (Number.isFinite(sample?.age_ms) ? format(sample.age_ms,2)+" ms" : "—") + "</td></tr>";
    }).join("") + '</tbody></table>') +
    inspectorGroup("residuals","Spatial residuals",'<table><thead><tr><th>Pair</th><th>mm</th><th>Limit · mm</th></tr></thead><tbody>' +
      pairRows + '</tbody></table>') +
    inspectorGroup("motion","Motion authorization",
      [["Epoch",identifiers?.epoch],["Session",identifiers?.session],["Last commit",identifiers?.last_command || "—"]]
        .map(([name,value]) => '<div class="meta-row"><span>'+name+'</span><span class="reading">'+escape(value)+'</span></div>').join(""),outcome);
  if (activeGroup) $("inspection").querySelector('[data-inspector="'+activeGroup+'"] summary')?.focus({preventScroll:true});
}

function renderRecovery(authority) {
  const live = state.mode === "live";
  const data = frames().slice(0,state.index+1);
  const key = reply => reply ? reply.instance + "/" + reply.epoch : "";
  const matching = authority ? data.filter(row => key(row.result) === key(authority)) : [];
  const start = matching.findLast(row => ["begin","recovery-begin"].includes(row.action) &&
    row.result.state === "REVALIDATING");
  const finish = matching.findLast(row => ["finish","recovery-finish"].includes(row.action));
  const witness = matching.findLast(row => row.decision?.witness)?.decision.witness;
  const latest = data.at(-1);
  const held = authority?.state?.startsWith("HOLD") || authority?.state === "INIT";
  const capturedHold = key(latest?.result) === key(authority) &&
    (latest?.result.state?.startsWith("HOLD") || latest?.action === "restart");
  if (!(start || finish || (live && (held && capturedHold ||
       !state.online && data.some(row => row.action.startsWith("recovery-")))))) {
    return "";
  }
  const accepted = finish?.result.reason === "RECOVERED" && !finish.result.error &&
    !finish.result.outcome && finish.events?.some(event => event?.event === "finish" &&
      event.epoch === finish.result.epoch && event.reason === "RECOVERED");
  const count = authority?.recovery;
  const progress = index => !start || authority?.state !== "REVALIDATING" && count < 2 ? "—" :
    count >= index ? "Qualified" : "Awaiting set";
  const finishStatus = state.pendingRecovery && live ? "Requested · awaiting QNX" :
    live && !state.online ? "Authority unavailable" : accepted ?
      (count >= 2 ? "Accepted by QNX" : "Earlier finish accepted · held again") :
    finish ? "Rejected · " + finish.result.reason :
    live && state.finishRequest?.session === state.session && key(state.finishRequest) === key(authority) ?
      "Requested · acknowledgement unavailable" : "Not requested";
  let action;
  if (live && state.online && state.token) {
    if (accepted && (authority.state === "VERIFIED" || authority.reason === "STALE" && count >= 2)) {
      action = ["healthy","Request new proposal"];
    } else if (held) {
      action = ["recovery-begin",recoveryActions["recovery-begin"]];
    } else if (start?.action === "recovery-begin" && authority.state === "REVALIDATING") {
      const next = count >= 2 ? "recovery-finish" : "recovery-collect";
      action = [next,recoveryActions[next]];
    }
  }
  const authorization = !authority || !state.online && live ? "Unavailable" :
    authority.state === "VERIFIED" ? "Verified · new proposal checked by QNX" : "Held · " + authority.reason;
  return '<section class="separator" id="recovery-inspection"><h3 class="subhead">Explicit revalidation</h3>'+
    [["Authority reason",authority?.reason ?? "—"],["Registration epoch",authority?.epoch ?? "—"],
      ["Witness evidence",witness ? (live ? "Last capture · " : "Recorded · ") + witness.reason : "—"],
      ["First set",progress(1)],["Second set",progress(2)],["Finish",finishStatus],
      ["Motion authorization",authorization]].map(([label,value])=>
      '<div class="meta-row"><span>'+escape(label)+'</span><span class="reading">'+escape(value)+'</span></div>').join("")+
    (action ? '<button data-recovery-action="'+action[0]+'" data-epoch="'+authority.epoch+'" '+
      (state.busy || !Number.isSafeInteger(authority.epoch) ? "disabled" : "")+'>'+action[1]+'</button>' : "")+
    '</section>';
}

function renderWitness(witness, assessment) {
  if (!witness) return "";
  const maximum = Array.isArray(witness.expected_m) && Array.isArray(witness.measured_m) ?
    Math.max(...witness.expected_m.map((value,i)=>Math.abs(value-witness.measured_m[i]))) : null;
  const items = [
    ["Status",witness.reason==="AGREEMENT" ? "Consistent translation" : witness.reason],
    ["Calibration",witness.calibration || "—"],
    ["Acquisition age",witness.seen ? format(witness.age_ns/1e6,2)+" ms" : "—"],
    ["Range σ",Number.isFinite(witness.sigma_m) ? format(1000*witness.sigma_m,2)+" mm" : "—"],
    ["Max residual / bound",Number.isFinite(maximum) ? format(1000*maximum,2)+" / "+format(1000*witness.limit_m,2)+" mm" : "—"],
    ["Transaction input",assessment?.startsWith("WITNESS_") ? "Required check blocked" : "Required position check"],
  ];
  const residuals = Number.isFinite(maximum) ? '<details class="witness-ranges" data-inspector="landmark-ranges" '+
    (state.inspectorOpen.get("landmark-ranges") ? "open" : "")+'><summary>Landmark residuals'+icon("chevron")+'</summary>'+
    '<table><thead><tr><th>Landmark</th><th>Expected · mm</th><th>Measured · mm</th><th>Residual · mm</th></tr></thead><tbody>'+
    witness.expected_m.map((value,i)=>{
      const measured = witness.measured_m[i];
      return "<tr><td>"+(i+1)+"</td><td>"+format(1000*value,1)+"</td><td>"+
        format(1000*measured,1)+"</td><td>"+format(1000*(measured-value),1)+"</td></tr>";
    }).join("")+"</tbody></table></details>" : "";
  return '<section class="separator" id="witness-inspection"><h3 class="subhead">Independent witness</h3>'+
    items.map(([name,value])=>'<div class="meta-row"><span>'+escape(name)+'</span><span class="reading">'+escape(value)+'</span></div>').join("")+
    residuals+
    '<p class="witness-note">Survey ranges constrain position. Heading is unobservable to this witness.</p></section>';
}

function mapData() {
  const unavailable = state.mode === "live" && !state.online;
  const current = unavailable ? null : frame();
  const result = displayResult();
  const currentPose = state.mode === "live" ?
    (state.online && poseKnown(result) ? eventPose(result) : null) :
    (poseKnown(result) ? eventPose(result) : null);
  const history = unavailable ? [] :
    frames().slice(0, state.index+1).filter(row => poseKnown(row.result)).map(row => eventPose(row.result));
  const sources = (current?.observations || []).filter(source => isPose(source.world));
  return {current, currentPose, history, sources};
}

function mapTick(value) {
  return (Math.abs(value) < 1e-8 ? 0 : value).toFixed(3).replace(/0+$/,"").replace(/\.$/,"");
}

function mapAnnotation(x, y, text, color) {
  return '<g class="map-annotation" transform="translate('+x+' '+y+')" style="--mark:'+color+'">'+
    '<rect width="'+(text.length*6.1+12)+'" height="19" rx="3"/>'+
    '<text x="6" y="13">'+text+'</text></g>';
}

function conditioningCells(anchors, X, Y) {
  let tiles = "";
  for (let row=0;row<20;row++) for (let col=0;col<20;col++) {
    const x = -.095+col*.01, y = -.095+row*.01;
    const directions = anchors.map(([a,b])=>{
      const dx=x-a, dy=y-b, distance=Math.hypot(dx,dy);
      return distance>1e-12 ? [dx/distance,dy/distance] : null;
    });
    if (directions.includes(null)) continue;
    const xx = directions.reduce((sum,[u])=>sum+u*u,0);
    const xy = directions.reduce((sum,[u,v])=>sum+u*v,0);
    const spread = Math.hypot(2*xx-3,2*xy);
    const condition = Math.sqrt((3+spread)/Math.max(3-spread,1e-12));
    const weak = Math.min(1,Math.max(0,condition-1));
    tiles += '<rect x="'+X(x-.005)+'" y="'+Y(y+.005)+'" width="'+(X(.01)-X(0)+.15)+
      '" height="'+(Y(0)-Y(.01)+.15)+'" fill="rgb('+Math.round(61+141*weak)+' '+
      Math.round(149-37*weak)+' '+Math.round(177-107*weak)+')" opacity=".38"/>';
  }
  return '<g class="survey-conditioning" aria-hidden="true">'+tiles+'</g>';
}

function renderMap() {
  const svg = $("map");
  const width = Math.max(320, svg.clientWidth);
  const height = Math.max(280, svg.clientHeight);
  const rulerWidth = 41;
  svg.setAttribute("viewBox", "0 0 " + width + " " + height);
  const {current,currentPose,history,sources} = mapData();
  const survey = current?.decision?.witness;
  const anchors = Array.isArray(survey?.landmarks_m) && survey.landmarks_m.length===3 &&
    survey.landmarks_m.every(point=>Array.isArray(point) && point.length===2 &&
      point.every(value=>Number.isFinite(value) && Math.abs(value)<=1000)) ? survey.landmarks_m : [];
  const coverage = anchors.length===3 && state.conditioning;
  const eventPoints = [...(currentPose ? [currentPose] : []), ...sources.map(source => source.world),
    ...(isPose(current?.planned) ? [current.planned] : [])];
  const fitSurvey = state.surveyFit==="landmarks" && anchors.length;
  const fitPose = state.surveyFit==="pose" && currentPose;
  const fitEvent = !fitSurvey && !fitPose && state.focus && eventPoints.length > 0;
  const points = fitPose ? [currentPose] : fitSurvey ? [...anchors,...eventPoints] : fitEvent ? eventPoints :
    [[0,0,0], ...history, ...eventPoints, ...(coverage ? [[-.10,-.10],[.10,.10]] : []),
    ...(isPose(current?.registration) ? [current.registration] : [])];
  const min = [0,1].map(i=>Math.min(...points.map(point=>point[i])));
  const max = [0,1].map(i=>Math.max(...points.map(point=>point[i])));
  const padding = fitEvent ? .018 : .055;
  const span = [Math.max(fitEvent ? .022 : .12,max[0]-min[0]),Math.max(fitEvent ? .016 : .08,max[1]-min[1])];
  const unit = Math.min((width-138) / (span[0]+padding), (height-108) / (span[1]+padding)) * state.zoom;
  const center = [width*.49 + state.offset[0],height*.49 + state.offset[1]];
  const worldCenter = [0,1].map(i=>(max[i]+min[i])/2);
  const X = x=>center[0]+(x-worldCenter[0])*unit;
  const Y = y=>center[1]-(y-worldCenter[1])*unit;
  const markLabel = (x,y,text,color,dx,dy) => {
    if (x<rulerWidth || x>width || y<0 || y>height-23) return "";
    const right = width-(text.length*6.1+16);
    return mapAnnotation(Math.max(rulerWidth+4,Math.min(x+dx,right)),
      Math.max(4,Math.min(y+dy,height-45)),text,color);
  };
  const originLabel = (x,y,text,style,offset,lowOffset) =>
    x < rulerWidth+90 ?
      '<text class="map-label grid-label '+style+'" x="'+(x+10)+'" y="'+(y+lowOffset)+'">'+text+'</text>' :
      '<text class="map-label grid-label '+style+'" x="'+(x-10)+'" y="'+(y+offset)+'" text-anchor="end">'+text+'</text>';
  const step = [.001,.002,.005,.01,.02,.05,.1,.2,.5,1,2,5,10,20,50,100,200,500].find(value=>unit*value>=36) || 1000;
  const firstX = Math.floor((worldCenter[0]-center[0]/unit)/step)*step;
  const firstY = Math.floor((worldCenter[1]-(height-center[1])/unit)/step)*step;
  let grid = "";
  let ruler = '<path class="map-ruler" d="M0 0H'+rulerWidth+'V'+(height-23)+'H'+width+'V'+height+'H0Z"/>';
  for (let x=firstX; X(x)<width; x+=step/4) grid += '<path class="grid-minor" d="M'+X(x)+' 0V'+height+'"/>';
  for (let y=firstY; Y(y)>0; y+=step/4) grid += '<path class="grid-minor" d="M0 '+Y(y)+'H'+width+'"/>';
  for (let x=firstX; X(x)<width; x+=step) {
    grid += '<path class="grid-line" d="M'+X(x)+' 0V'+height+'"/>';
    if (X(x)>rulerWidth+17 && X(x)<width-54) ruler += '<path class="ruler-tick" d="M'+X(x)+' '+(height-23)+'v4"/>'+
      '<text class="grid-label" x="'+X(x)+'" y="'+(height-7)+'" text-anchor="middle">'+mapTick(x)+'</text>';
  }
  for (let y=firstY; Y(y)>0; y+=step) {
    grid += '<path class="grid-line" d="M0 '+Y(y)+'H'+width+'"/>';
    if (Y(y)>26 && Y(y)<height-31) ruler += '<path class="ruler-tick" d="M'+(rulerWidth-4)+' '+Y(y)+'h4"/>'+
      '<text class="grid-label" x="'+(rulerWidth-7)+'" y="'+(Y(y)+3)+'" text-anchor="end">'+mapTick(y)+'</text>';
  }
  let marks = '<path class="world-axis" d="M0 '+Y(0)+'H'+width+'M'+X(0)+' 0V'+height+'"/>' +
    '<rect x="'+(X(0)-4)+'" y="'+(Y(0)-4)+'" width="8" height="8" fill="var(--map)" stroke="#93a3b5"/>' +
    originLabel(X(0),Y(0),"WORLD 0","",18,39);
  ruler += '<text class="axis-label" x="6" y="15">Y [m]</text>'+
    '<text class="axis-label" x="'+(width-38)+'" y="'+(height-7)+'">X [m]</text>';
  if (isPose(current?.registration)) {
    const [tx,ty,angle] = current.registration;
    const atOrigin = tx === 0 && ty === 0;
    marks += '<g transform="translate('+X(tx)+' '+Y(ty)+') rotate('+(-angle*180/Math.PI)+')"><path d="M0 -10v20m-10 -10h20" stroke="#987db6" opacity=".8"/></g>' +
      originLabel(X(tx),Y(ty),"CAMERA ORIGIN","camera-label",atOrigin ? 35 : 22,atOrigin ? 54 : 24);
  }
  let rangeMarks = "";
  anchors.forEach(([x,y],index)=>{
    const expected=survey.expected_m?.[index], measured=survey.measured_m?.[index];
    const px=X(x), py=Y(y);
    if (state.rangeCircles && [expected,measured].every(value=>Number.isFinite(value) && value>=0 && value<=400)) {
      rangeMarks += '<g class="survey-ranges" transform="translate('+px+' '+py+')">'+
        '<circle r="'+expected*unit+'" fill="none" stroke="#7caddf" stroke-dasharray="2 5" opacity=".55"/>'+
        '<circle r="'+measured*unit+'" fill="none" stroke="#e3b26f" opacity=".55"/></g>';
    }
    if (px<6 || py<12 || px>width-6 || py>height-6) return;
    marks += '<g class="survey-anchor" transform="translate('+px+' '+py+')">'+
      '<path class="landmark-mark" d="M0 -6 6 0 0 6 -6 0Z M-3 0h6m-3-3v6"/>'+
      '<text class="map-label grid-label" x="10" y="-8">LANDMARK '+(index+1)+'</text></g>';
  });
  if (!state.hidden.has("pose") && history.length>1) {
    marks += '<polyline class="pose-path" points="'+history.map(p=>X(p[0])+","+Y(p[1])).join(" ")+'"/>';
  }
  if (!state.hidden.has("planned") && isPose(current?.planned)) {
    const [x,y] = current.planned;
    const disposition = current.result.outcome === 2 ? "unknown" :
      current.result.outcome === 1 ? "unavailable" : current.result.allow ? "proposed" : "rejected";
    const color = disposition === "rejected" ? palette.reference : palette.planned;
    marks += '<g data-proposal="'+disposition+'" transform="translate('+X(x)+' '+Y(y)+')">' +
      '<path d="M0 -15 15 0 0 15 -15 0Z" fill="none" stroke="'+color+'" stroke-dasharray="4 3"/>' +
      (disposition === "rejected" ? '<path d="m-4 -4 8 8m0-8-8 8" stroke="'+color+'"/>' : "") + "</g>" +
      (disposition !== "proposed" ? markLabel(X(x),Y(y),
        {unknown:"Outcome unknown",unavailable:"Not submitted",rejected:"Proposal held"}[disposition],color,14,-39) : "");
  }
  for (const source of sources) {
    const sourceName = ["encoder","optical","reference"][source.source];
    if (state.hidden.has(sourceName)) continue;
    const [x,y] = source.world;
    const color = palette[sourceName];
    const sigma = Number.isFinite(source.sigma_m) ? source.sigma_m : 0;
    const px = X(x), py = Y(y);
    marks += '<circle cx="'+px+'" cy="'+py+'" r="'+(sigma*unit)+'" fill="'+color+'" fill-opacity=".08" stroke="'+color+'" stroke-opacity=".46"/>' +
      '<circle cx="'+px+'" cy="'+py+'" r="3.1" fill="'+color+'"/>';
    if (sourceName === "optical" && currentPose && Math.hypot(x-currentPose[0], y-currentPose[1])*unit > 34) {
      const [rx,ry] = currentPose;
      marks += '<path d="M'+X(rx)+' '+Y(ry)+'L'+px+' '+py+'" stroke="'+color+'" stroke-dasharray="4 5" opacity=".6"/>' +
        markLabel(px,py,"Optical",color,-26,-26);
    }
  }
  if (!state.hidden.has("pose") && currentPose) {
    const [x,y,a] = currentPose;
    marks += '<g transform="translate('+X(x)+' '+Y(y)+') rotate('+(-a*180/Math.PI)+')">' +
      '<circle r="13" fill="#142824" stroke="'+palette.pose+'" stroke-width="1.4"/>' +
      '<path d="M-5 -6L9 0 -5 6 -2 0Z" fill="'+palette.pose+'"/></g>' +
      markLabel(X(x),Y(y),"Committed",palette.pose,17,12);
  }
  if (!currentPose) marks += '<text x="'+width/2+'" y="'+height/2+'" class="empty-label" text-anchor="middle">Authoritative pose unavailable</text>';
  svg.innerHTML = (coverage ? conditioningCells(anchors,X,Y) : "") + grid + rangeMarks + marks + ruler;
  $("map-scale").textContent = (fitPose ? "POSE · " : fitSurvey ? "SURVEY · " : fitEvent ? "EVENT FIT · " : "") +
    "GRID " + mapTick(step) + " m  ·  " + format(state.zoom,1) + "×";
  $("focus-event").setAttribute("aria-pressed", state.focus);
  $("focus-event").disabled = !eventPoints.length;
  $("legend").innerHTML = '<div class="layer-row"><span class="track-caption">Layers</span>'+layers.map(key =>
    '<button data-layer="'+key+'" aria-pressed="'+!state.hidden.has(key)+
    '"><i style="--key:'+palette[key]+'"></i>'+layerLabels[key]+"</button>").join("") + '</div>' +
    (anchors.length ? '<div class="layer-row survey-tools"><span class="track-caption">Survey</span>'+
      '<button data-survey="landmarks" aria-pressed="'+Boolean(fitSurvey)+'">Fit landmarks</button>'+
      '<button data-survey="pose" aria-pressed="'+Boolean(fitPose)+'" '+(currentPose ? "" : "disabled")+'>Focus pose</button>'+
      '<button data-survey="rangeCircles" aria-pressed="'+state.rangeCircles+'">Range circles</button>'+
      '<button data-survey="conditioning" aria-pressed="'+state.conditioning+'">Conditioning</button></div>' : "") +
    '<span class="legend-note">'+(coverage ? "Derived condition κ · blue 1 · amber ≥2" :
       anchors.length && state.rangeCircles ? "Dashed expected · solid measured" :
       '<span class="warn">× Rejected</span> · Rings are declared 1σ')+'</span>';
}

function timelineDuration(data) {
  return data.length > 1 && data.every(row => Number.isFinite(row.time_ns)) ?
    Math.max(0,data.at(-1).time_ns-data[0].time_ns) : 0;
}

function timelineCoordinates(data, width, duration=timelineDuration(data)) {
  return data.map((row,i) => 42 + (width-66)*(duration > 0 ? (row.time_ns-data[0].time_ns)/duration : i/Math.max(1,data.length-1)));
}

function renderTimeline() {
  const data = frames();
  const current = frame();
  const width = Math.max(210, $("timeline").clientWidth);
  $("timeline").setAttribute("viewBox", "0 0 " + width + " 145");
  const duration = timelineDuration(data);
  const x = timelineCoordinates(data,width,duration);
  const top = 33, bottom = 90;
  const keys = ["ab_m","ac_m","bc_m"];
  const colors = [palette.optical,palette.encoder,palette.reference];
  const maxValue = Math.max(50,...data.flatMap(row=>[...keys,"ab_limit_m"].map(key=>residual(row,key)||0)));
  const max = Math.ceil(maxValue/50)*50;
  const Y = value=>bottom-(bottom-top)*value/max;
  let content = '<rect class="timeline-ruler" width="'+width+'" height="23"/>'+
    '<rect class="timeline-motion" y="100" width="'+width+'" height="23"/>';
  if (current) content += '<rect class="timeline-selection" x="'+(x[state.index]-4)+'" width="8" height="145"/>';
  const ticks = Math.min(duration ? Math.max(2,Math.floor(width/125)) : Math.max(0,data.length-1),8);
  for (let i=0;i<=(data.length ? ticks : -1);i++) {
    const fraction = ticks ? i/ticks : 0;
    const index = Math.round(fraction*(data.length-1));
    const tickX = duration ? 42+(width-66)*fraction : x[index];
    const tickLabel = duration ? format(duration*fraction/1e9,duration < 1e9 ? 2 : 1)+" s" : "#"+(index+1);
    content += '<path class="timeline-grid" d="M'+tickX+' 19V145"/>'+
      '<text class="time-tick" x="'+tickX+'" y="14" text-anchor="middle">'+tickLabel+'</text>';
  }
  for (const value of [0,max/2,max]) {
    content += '<path class="timeline-grid" d="M0 '+Y(value)+'H'+width+'"/><text class="grid-label" x="8" y="'+(Y(value)+3)+'">'+value+'</text>';
  }
  content += '<path class="plot-divider" d="M0 23H'+width+'M0 100H'+width+'M0 123H'+width+'"/>';
  for (const [series,color] of [...keys,"ab_limit_m"].map((key,i)=>[key,colors[i] || "#8b97a5"])) {
    let path = "", ongoing = false;
    data.forEach((row,i) => {
      const value = residual(row,series);
      if (value === null) { ongoing = false; return; }
      path += (ongoing ? "L" : "M")+x[i]+" "+Y(value);
      ongoing = true;
      if (series !== "ab_limit_m") content += '<circle cx="'+x[i]+'" cy="'+Y(value)+'" r="2" fill="'+color+'"/>';
    });
    content += '<path d="'+path+'" fill="none" stroke="'+color+'" stroke-width="1.35" vector-effect="non-scaling-stroke" '+(series === "ab_limit_m" ? 'stroke-dasharray="4 5"' : "")+'/>';
  }
  data.forEach((row,i) => {
    const result = row.result;
    if (result.command) {
      const color = result.outcome ? "#a6b2be" : result.allow ? palette.pose : palette.reference;
      content += '<rect x="'+(x[i]-3)+'" y="107" width="6" height="9" rx="1" fill="'+color+'"><title>'+
        (result.outcome === 2 ? "Unknown" : result.outcome === 1 ? "Unavailable" : result.allow ? "Committed" : "Held")+'</title></rect>';
    }
    if (row.action !== "healthy") {
      const color = ["begin","finish"].includes(row.action) || row.action.startsWith("recovery-") ? palette.encoder : palette.reference;
      content += '<circle cx="'+x[i]+'" cy="134" r="3.5" fill="'+color+'"><title>'+escape(label(row))+'</title></circle>';
    }
  });
  if (current) {
    content += '<path class="timeline-cursor" d="M'+x[state.index]+' 0V145"/>'+
      '<path class="timeline-notch" d="M'+(x[state.index]-5)+' 0h10v5l-5 5-5-5Z"/>';
  } else {
    content += '<text x="'+width/2+'" y="66" text-anchor="middle" class="empty-label">No events on this timeline</text>';
  }
  $("timeline").innerHTML = content;
  $("seek").max = Math.max(0,data.length-1);
  $("seek").value = state.index;
  $("event-number").textContent = data.length ? (state.index+1) + " / " + data.length : "—";
  $("ruler-label").textContent = duration ? "Time" : "Event";
  $("timeline-event").textContent = current ? label(current) : "";
  $("time").textContent = Number.isFinite(current?.time_ns) && Number.isFinite(data[0]?.time_ns) ?
    "+"+format((current.time_ns-data[0].time_ns)/1e9,2)+" s" : "—";
  const replaying = state.mode === "replay";
  $("seek").disabled = !replaying || data.length < 2;
  $("play").disabled = !replaying || data.length < 2;
  $("previous").disabled = !replaying || state.index <= 0;
  $("next").disabled = !replaying || state.index >= data.length-1;
  $("speed").disabled = !replaying;
  const playName = state.timer ? "Pause recording" : "Play recording";
  $("play").setAttribute("aria-label",playName);
  $("play").title = playName;
  $("play").innerHTML = icon(state.timer ? "pause" : "play");
}

function table(head, body) {
  return "<table><thead><tr>"+head.map(name=>"<th>"+escape(name)+"</th>").join("")+"</tr></thead><tbody>"+body+"</tbody></table>";
}

function numericRow(cells) {
  return "<tr>"+cells.map((value,i)=>'<td'+(i ? ' class="numeric"' : '')+'>'+escape(value)+"</td>").join("")+"</tr>";
}

function renderSecondary() {
  const panel = $("secondary");
  const current = frame();
  if (state.view === 1) {
    panel.innerHTML = '<h2>Observation signals</h2><p>Coordinates in WORLD. Deviations are the values declared by the synthetic sensor.</p>' +
      table(["Source","X · m","Y · m","Heading · rad","Position σ · m","Heading σ · rad","Age · ms"],
        (current?.observations || []).map(source=>numericRow([
          ["Encoder","Optical","Reference"][source.source],...(source.world || [null,null,null]).map(v=>format(v,5)),
          format(source.sigma_m,5),format(source.sigma_rad,5),format(source.age_ms,2)])).join("")) +
      (!current?.observations.length ? "<p>No captured measurements at this cursor.</p>" : "");
  } else if (state.view === 2) {
    const witnessVersion = state.experimentVersion==="witness";
    const data = witnessVersion ? state.witnessRows : state.experimentRows;
    const families = ["All families",...new Set(data.map(row=>row.family))];
    const arms = [...new Set(data.map(row=>row.arm))];
    const sum = (rows,key) => rows.reduce((total,row)=>total+row[key],0);
    const ratio = (n,d) => d ? n+"/"+d+" · "+format(100*n/d,1)+"%" : "—";
    panel.innerHTML = '<h2>'+(witnessVersion ? "Prompt 4.1 v1 · survey witness holdout" : "Prompt 3 v1 · archived holdout")+
      '</h2><p>'+(witnessVersion ? "Identical primary data. Geometry B and enhanced FRAMELOCK-X receive identical witness ranges. Recovery policies differ." :
      "Original Prompt 3 Windows replay, before the 3.1 attribution correction and 3.3 native transaction change. All methods saw the same scenarios and seeds. Recovery policies differ.")+'</p>'+
      (state.witnessRows.length ? '<div class="filters"><label for="experiment-version">Evaluation</label><select id="experiment-version">'+
      '<option value="archived"'+(!witnessVersion?" selected":"")+'>Prompt 3 v1 · archived</option>'+
      '<option value="witness"'+(witnessVersion?" selected":"")+'>Prompt 4.1 v1 · witness</option></select></div>' : "")+
      '<div class="filters"><label for="family">Scenario family</label><select id="family">'+
      families.map(f=>'<option'+(f===state.family?" selected":"")+">"+escape(f)+"</option>").join("")+
      "</select></div>"+
      table(["Method","Correct detections","Fault episodes detected","Invalid commits","Valid commands held","Source labels correct"],arms.map(arm=>{
        const rows = data.filter(row=>row.arm===arm && (state.family==="All families" || state.family===row.family));
        return numericRow([arm,ratio(sum(rows,"tp")+sum(rows,"tn"),sum(rows,"attempts")),
          ratio(sum(rows,"detected_episodes"),sum(rows,"fault_episodes")),ratio(sum(rows,"unsafe"),sum(rows,"invalid")),
          ratio(sum(rows,"valid_blocked"),sum(rows,"valid")),ratio(sum(rows,"correct_attribution"),sum(rows,"identifiable"))]);
      }).join(""))+(witnessVersion ? "" :
        '<p>The archived comparison shows Geometry B ahead in classification accuracy. All arms missed the shared spatial offset.</p>');
  } else if (state.view === 3) {
    const types = ["All events","Committed","Held","Recovery","Unknown","Unavailable"];
    const kind = row => row.result.outcome === 2 ? "Unknown" : row.result.outcome === 1 ? "Unavailable" :
      ["begin","finish","restart"].includes(row.action) || row.action.startsWith("recovery-") ? "Recovery" :
      row.result.allow ? "Committed" : "Held";
    panel.innerHTML = '<h2>Event log</h2><div class="filters"><label for="event-filter">Show</label><select id="event-filter">'+
      types.map(type=>'<option'+(type===state.eventFilter?" selected":"")+">"+type+"</option>").join("")+"</select></div>"+
      table(["Scenario / action","Index","State","Reason","Command"],frames().map((row,i)=>[row,i]).reverse()
        .filter(([row])=>state.eventFilter==="All events" || kind(row)===state.eventFilter).map(([row,i])=>
        '<tr class="event-list"><td><button data-event="'+i+'">'+escape(label(row))+"</button></td><td class='reading'>"+(i+1)+
          '</td><td>'+escape(kind(row))+'</td><td class="reading">'+escape(row.result.reason)+
          '</td><td class="reading">'+escape(row.result.command)+"</td></tr>").join(""));
  } else if (state.view === 4) {
    const lines = current?.events?.map(row=>JSON.stringify(row)).join("\n") || "";
    panel.innerHTML = '<h2>Transaction evidence</h2><p>Guest records for the selected event.</p><div class="filters"><button id="export"'+
      (!frames().length?" disabled":"")+' >Download recording</button></div><pre>'+escape(lines || "Select an event to inspect its native output.")+"</pre>";
  }
}

function render() {
  renderChrome();
  const native = showNativeViewer && state.view === 0;
  $("workspace").hidden = state.view !== 0;
  $("secondary").hidden = state.view === 0;
  $("timeline-panel").hidden = state.view === 2 || native;
  $("native-panel").hidden = !native;
  $("spatial-title").closest(".map-panel").hidden = native;
  $("viewer-switch").hidden = !nativeViewer || state.view!==0;
  $("viewer-switch").textContent = native ? "Legacy viewport" : "Rerun viewport";
  if (!native && nativeViewer) nativeViewer.update({mode:"offline",token:state.token});
  if (state.view === 0) {
    renderInspection();
    if (native) {
      nativeViewer.update({mode:state.mode,raw:state.mode==="replay" ? state.replayText : undefined,
        frames:frames(),index:state.index,sequence:state.frameSequence ?? 0,token:state.token,online:state.online});
    } else {
      renderMap();
    }
  } else renderSecondary();
  if (!$("timeline-panel").hidden) renderTimeline();
}

function resetView() { state.zoom = 1; state.offset = [0,0]; state.focus = false; state.surveyFit = ""; }
function seek(index) {
  state.index = Math.max(0,Math.min(frames().length-1,index));
  render();
}
function stopPlayback() {
  clearTimeout(state.timer);
  state.timer = null;
}
function play() {
  if (state.timer) {
    stopPlayback();
    renderTimeline();
    return;
  }
  const data = frames();
  if (state.index >= data.length-1) seek(0);
  const advance = () => {
    const current = data[state.index];
    const next = data[state.index+1];
    if (!next) {
      stopPlayback();
      renderTimeline();
      return;
    }
    const delta = (next.time_ns-current.time_ns)/1e6;
    const speed = parseFloat($("speed").value);
    state.timer = setTimeout(()=>{seek(state.index+1); advance();},
      Math.min(6000,Math.max(60,Number.isFinite(delta) && delta>0 ? delta/speed : 350/speed)));
    renderTimeline();
  };
  advance();
}

$("navigation").addEventListener("click",event=>{
  const button = event.target.closest("button[data-view]");
  if (!button) return;
  state.view = Number(button.dataset.view);
  render();
});
$("modes").addEventListener("click",event=>{
  const button = event.target.closest("button[data-mode]");
  if (button) setMode(button.dataset.mode);
});
$("viewer-switch").addEventListener("click",()=>{
  stopPlayback();
  showNativeViewer = !showNativeViewer;
  render();
});
$("scenario-actions").addEventListener("click",event=>{
  const button = event.target.closest("button[data-action]");
  if (!button || button.disabled) return;
  $("scenario-menu").open = false;
  updateLive(button.dataset.action);
});
$("inspection").addEventListener("click",event=>{
  const button = event.target.closest("button[data-recovery-action]");
  if (!button || button.disabled || state.mode !== "live" || !state.online) return;
  updateLive(button.dataset.recoveryAction,Number(button.dataset.epoch));
});
$("inspection").addEventListener("toggle",event=>{
  const group = event.target.dataset.inspector;
  if (group) state.inspectorOpen.set(group,event.target.open);
},true);
$("open-recording").addEventListener("click",()=>$("recording-input").click());
$("witness-recording").addEventListener("click",()=>{
  state.replay = state.witnessReplay;
  state.replayText = state.witnessReplayText;
  state.replayName = "Native survey witness";
  setMode("replay");
});
$("recording-input").addEventListener("change",async event=>{
  const input = event.target;
  const file = input.files[0];
  if (!file) return;
  try {
    if (file.size > 40_000_000) throw Error("Recording exceeds 40 MB.");
    const text = await file.text();
    state.replay = parseRecording(text);
    state.replayText = text;
    state.replayName = file.name;
    setMode("replay");
  } catch (error) { notice(error.message); }
  finally { input.value = ""; }
});
$("legend").addEventListener("click",event=>{
  const survey = event.target.closest("button[data-survey]")?.dataset.survey;
  if (survey) {
    if (survey==="rangeCircles" || survey==="conditioning") {
      state[survey] = !state[survey];
      if (survey==="conditioning" && state.conditioning) resetView();
    } else {
      const next = state.surveyFit===survey ? "" : survey;
      resetView();
      state.surveyFit = next;
    }
    renderMap();
    $("legend").querySelector('[data-survey="'+survey+'"]').focus();
    return;
  }
  const key = event.target.closest("button[data-layer]")?.dataset.layer;
  if (!key) return;
  if (state.hidden.has(key)) state.hidden.delete(key);
  else state.hidden.add(key);
  renderMap();
  $("legend").querySelector('[data-layer="'+key+'"]').focus();
});
function zoom(factor) {
  state.zoom = Math.min(12,Math.max(.5,state.zoom*factor));
  renderMap();
}
$("zoom-in").addEventListener("click",()=>zoom(1.25));
$("zoom-out").addEventListener("click",()=>zoom(.8));
$("focus-event").addEventListener("click",()=>{
  const focus = !state.focus;
  resetView();
  state.focus = focus;
  renderMap();
});
$("reset-view").addEventListener("click",()=>{resetView(); renderMap();});
$("map").addEventListener("wheel",event=>{event.preventDefault();zoom(event.deltaY<0?1.15:1/1.15);},{passive:false});
let drag;
$("map").addEventListener("pointerdown",event=>{
  if (event.button !== 0) return;
  drag = [event.clientX,event.clientY,...state.offset];
  $("map").setPointerCapture(event.pointerId);
});
$("map").addEventListener("pointermove",event=>{
  if (!drag) return;
  state.offset = [drag[2]+event.clientX-drag[0],drag[3]+event.clientY-drag[1]];
  renderMap();
});
for (const name of ["pointerup","pointercancel","lostpointercapture"]) $("map").addEventListener(name,()=>{drag=null;});
new ResizeObserver(()=>{if (state.view===0 && !showNativeViewer) renderMap();}).observe($("map"));
new ResizeObserver(()=>{if (!$("timeline-panel").hidden) renderTimeline();}).observe($("timeline"));
$("seek").addEventListener("input",event=>{stopPlayback();seek(Number(event.target.value));});
$("play").addEventListener("click",play);
$("previous").addEventListener("click",()=>{stopPlayback();seek(state.index-1);});
$("next").addEventListener("click",()=>{stopPlayback();seek(state.index+1);});
$("timeline").addEventListener("click",event=>{
  if (state.mode!=="replay" || !frames().length) return;
  const box=$("timeline").getBoundingClientRect();
  const width=Math.max(210,$("timeline").clientWidth);
  const x=(event.clientX-box.left)*width/box.width;
  const nearest=timelineCoordinates(frames(),width).map(value=>Math.abs(x-value));
  stopPlayback();
  seek(nearest.indexOf(Math.min(...nearest)));
});
$("secondary").addEventListener("change",event=>{
  if(event.target.id==="family") state.family=event.target.value;
  if(event.target.id==="experiment-version") {state.experimentVersion=event.target.value;state.family="All families";}
  if(event.target.id==="event-filter") state.eventFilter=event.target.value;
  renderSecondary();
  $(event.target.id)?.focus();
});
$("secondary").addEventListener("click",event=>{
  const button=event.target.closest("button");
  if(!button) return;
  if(button.dataset.event) {
    if (state.mode==="live") {
      state.replay=[...state.live];
      state.replayText=state.replay.map(row=>JSON.stringify(row)).join("\n");
      state.replayName="Current session capture";
      setMode("replay");
    }
    seek(Number(button.dataset.event));
    state.view=0;
    render();
  } else if(button.id==="export") {
    const blob=new Blob([frames().map(row=>JSON.stringify(row)).join("\n")+"\n"],{type:"application/x-ndjson"});
    const url=URL.createObjectURL(blob);
    const link=document.createElement("a");
    link.href=url;
    link.download="framelock-workbench.jsonl";
    link.click();
    setTimeout(()=>URL.revokeObjectURL(url),1000);
  }
});
document.addEventListener("keydown",event=>{
  if(event.key==="Escape") $("scenario-menu").open=false;
  if(showNativeViewer && state.view===0 || state.mode!=="replay" ||
     !frames().length || /INPUT|BUTTON|SELECT|SUMMARY/.test(event.target.tagName)) return;
  if(event.code==="Space") {event.preventDefault();play();}
  if(event.key==="ArrowLeft" || event.key==="ArrowRight") {stopPlayback();seek(state.index+(event.key==="ArrowLeft"?-1:1));}
});

async function initialize() {
  render();
  const jobs = [
    request("/api/config").then(async config=>{
      state.token=config.token;
      if (!config.rerun) return;
      const {mountViewer} = await import("/viewer-assets/viewer.js").catch(error=>{
        throw Error("Rerun bundle could not be loaded: "+error.message);
      });
      nativeViewer = mountViewer($("native-panel"),index=>{
        if (state.mode==="replay" && showNativeViewer && state.view===0 && state.index!==index) {
          state.index=index;
          renderChrome();
          renderInspection();
        }
      });
      showNativeViewer = true;
    }),
    request("/api/experiments").then(data=>{state.experimentRows=data;}),
    request("/api/witness-experiments").then(data=>{state.witnessRows=data;}),
    fetch("/api/witness-recording").then(response=>response.text()).then(text=>{
      if (text.trim()) {
        state.witnessReplay=parseRecording(text);
        state.witnessReplayText=text;
      }
      $("witness-recording").hidden=!state.witnessReplay.length;
    }),
    fetch("/api/recording").then(response=>{
      if(!response.ok) throw Error("QNX recording could not be loaded.");
      return response.text();
    }).then(text=>{
      state.replay=parseRecording(text);
      state.replayText=text;
      if(state.mode==="replay") state.index=Math.max(0,state.replay.findIndex(row=>row.action==="fault"));
    }),
  ];
  const results=await Promise.allSettled(jobs);
  if(results[0].status==="rejected") notice(results[0].reason.message);
  else if(results.some(result=>result.status==="rejected")) notice("Some workbench data could not be loaded.");
  render();
  updateLive();
  setInterval(()=>updateLive(),5000);
}
initialize();
