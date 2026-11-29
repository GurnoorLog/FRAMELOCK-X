import { parseStoreId, WebViewer } from "@rerun-io/web-viewer";

export const viewer = new WebViewer();
const byId = id => document.getElementById(id);
const controls = byId("controls");
const launcher = byId("controls-launcher");
const startup = byId("startup");
const EVENT = "QNX event";
const TIME = "QNX elapsed";
const compact = () => matchMedia("(max-width: 700px)").matches;
let token, mode, snapshot, channel, liveStore, liveConnected, after = -1, busy = false;
let replayStore, replayLabel, replayKind, visibleStore, qnxReplay = false;

async function request(path, options) {
  const response = await fetch(path, options);
  if (!response.ok) throw Error(`Gateway returned HTTP ${response.status}`);
  return response;
}

function setOperation(text) {
  const node = byId("operation");
  node.textContent = text;
  node.hidden = !text;
}

function visibleSource() {
  if (mode === "live" && visibleStore === liveStore) return "live";
  if (visibleStore && visibleStore === replayStore) return "replay";
  return visibleStore ? "external" : "empty";
}

function setText(id, value) {
  const node = byId(id);
  if (node.textContent !== value) node.textContent = value;
}

function updateControls() {
  const online = snapshot?.connected;
  const status = snapshot?.status;
  const source = visibleSource();
  const live = source === "live";
  const connection = online ? "connected" : snapshot ? "disconnected" : "checking";
  const liveTitle = liveStore ? "Live disconnected · retained recording" : "Live disconnected · awaiting data";
  const sources = {
    live: [online ? "Live QNX" : "Live QNX · disconnected", online ? "Following live QNX" : liveTitle],
    replay: [qnxReplay ? "Replay QNX" : "Rerun recording", `Replay · ${replayLabel}`],
    external: ["Rerun recording", "Recording opened in Rerun"],
    empty: ["No recording", "Choose a recording or follow Live QNX."],
  };
  setText("connection", connection === "checking" ? "Checking QNX…" : `QNX ${connection}`);
  byId("connection").dataset.state = connection;
  setText("witness-policy", !online ? (snapshot ? "Unavailable while disconnected" : "Awaiting QNX status") : status?.witness_required === true ?
    "Experimental witness required" : status?.witness_required === false ? "Witness disabled" : "Policy unavailable");
  setText("launcher-source", sources[source][0]);
  setText("source", sources[source][1]);
  launcher.dataset.state = live ? connection : source;
  byId("scenarios").disabled = busy || !live || !online;
  byId("recovery").disabled = busy || !live || !online;
  const witness = controls.querySelector('[data-action="shared"]');
  witness.disabled = !status?.witness_required;
  witness.title = witness.disabled ? "Start a witness-enabled QNX session to run this scenario." : "";
  for (const button of controls.querySelectorAll("[data-source]")) {
    button.disabled = busy;
    button.setAttribute("aria-pressed", String(button.dataset.source === (live ? "live" : source === "replay" ? replayKind : undefined)));
  }
  byId("recording").disabled = busy;
  const actionHelp = !live ? "Switch to Live QNX to run simulator actions." :
    !online ? "Simulator actions require a connected QNX guest." :
    status?.witness_required === false ? "The witness scenario needs a witness-enabled QNX session." : "";
  setText("action-help", actionHelp);
  byId("action-help").hidden = !actionHelp;
  controls.querySelector('[data-action="recovery-begin"]').disabled = !(status?.state.startsWith("HOLD") || status?.state==="INIT");
  controls.querySelector('[data-action="recovery-collect"]').disabled = status?.state!=="REVALIDATING" || status.recovery>=2;
  controls.querySelector('[data-action="recovery-finish"]').disabled = status?.state!=="REVALIDATING" || status.recovery<2;
  byId("new-proposal").disabled = status?.state!=="VERIFIED";
  const recovering = live && online && status?.state === "REVALIDATING";
  setText("recovery-help", recovering ? `QNX confirmed ${status.recovery} of 2 qualifying sets in this epoch.` : "");
  byId("recovery-help").hidden = !recovering;
}

async function perform(operation, report=true) {
  if (busy) return;
  busy = true;
  updateControls();
  try {
    if (report) setOperation("");
    await operation();
  } catch (error) {
    setOperation(error.message);
  } finally {
    busy = false;
    updateControls();
  }
}

async function liveStatus(action, guarded=false) {
  if (action) {
    await refreshSource();
    if (visibleSource() !== "live") throw Error("Switch to Live QNX to run simulator actions.");
  }
  const headers = {"X-Workbench-Token":token};
  if (guarded) headers["X-Workbench-Epoch"] = snapshot.authority_epoch;
  try {
    const response = await request(action ? `/api/action/${action}` : "/api/live", action && {method:"POST",headers});
    snapshot = await response.json();
  } catch (error) {
    snapshot = {connected:false};
    throw error;
  }
  if (action) {
    const frame = snapshot.frames.at(-1);
    const verdict = [...new Set([frame?.result.state,frame?.result.reason,frame?.decision?.reason].filter(Boolean))];
    setOperation(snapshot.message || verdict.join(" · "));
  } else if (mode==="live" && snapshot.message) {
    setOperation(snapshot.message);
  }
  if (mode==="live") {
    await readLive();
    if (liveStore && liveConnected!==snapshot.connected) {
      await viewer.setTime({recording:liveStore,playState:snapshot.connected ? "following" : "paused"});
    }
    liveConnected = snapshot.connected;
  }
}

async function readLive() {
  if (after>=0 && after===snapshot.frame_sequence) return;
  const response = await request(`/api/rerun/live.rrd?after=${after}${compact() ? "&compact=1" : ""}`,
    {headers:{"X-Workbench-Token":token}});
  const bytes = new Uint8Array(await response.arrayBuffer());
  if (!bytes.length) return;
  channel.sendRrd(bytes);
  if (!liveStore) {
    const recording = await decodedRecording();
    liveStore = recording.storeId;
    visibleStore = liveStore;
    await viewer.setTime({recording:liveStore,timeline:EVENT,playState:snapshot.connected ? "following" : "paused"});
  }
  after = Number(response.headers.get("X-Frame-Sequence"));
}

async function decodedRecording() {
  for (let attempt=0; attempt<60; attempt++) {
    const state = await viewer.getState();
    const recording = state.recordings.find(row=>row.storeId===state.activeStoreId);
    if (recording?.timelines.some(t=>t.timeRange)) return recording;
    await new Promise(resolve=>setTimeout(resolve,100));
  }
  throw Error("Rerun could not decode the recording.");
}

async function openViewer() {
  channel?.close();
  channel = undefined;
  if (viewer.ready) await viewer.close("all").catch(error=>{
    if (error.code!=="NOT_FOUND") throw error;
  });
  else await viewer.start(null, byId("viewer"), {
    width:"100%", height:"100%", theme:"dark", hideWelcomeScreen:true,
    checkForUpdatesOnStartup:false, memoryLimit:"512MB", analytics:"off",
    renderBackend:"webgl",
  });
  liveStore = undefined;
  replayStore = undefined;
  visibleStore = undefined;
  liveConnected = undefined;
  after = -1;
}

async function replay(input="baseline") {
  const file = input instanceof File ? input : null;
  const label = file?.name ?? (input==="witness" ? "Witness capture" : "Baseline capture");
  const native = file && /\.rrd$/i.test(file.name);
  const raw = native ? null : file ? await file.text() :
    await (await request(input==="witness" ? "/api/witness-recording" : "/api/recording")).text();
  const params = new URLSearchParams();
  if (compact()) params.set("compact","1");
  if (!file) params.set("capture",input);
  const endpoint = `/api/rerun/replay.rrd${params.size ? `?${params}` : ""}`;
  const bytes = new Uint8Array(native ? await file.arrayBuffer() : await (await request(endpoint, {
    method:"POST", headers:{"X-Workbench-Token":token}, body:raw,
  })).arrayBuffer());
  await openViewer();
  mode = "replay";
  const replayChannel = viewer.openChannel(`Replay QNX · ${label}`);
  replayChannel.sendRrd(bytes);
  const recording = await decodedRecording();
  replayChannel.close();
  if (!file && input==="baseline") {
    const rows = raw.trim().split(/\r?\n/).map(JSON.parse);
    const index = rows.findIndex(row=>row.action==="fault");
    if (index>=0) {
      const origin = rows.find(row=>Number.isSafeInteger(row.time_ns))?.time_ns;
      const stamp = rows[index].time_ns;
      const cursor = Number.isSafeInteger(stamp) && origin!==undefined ?
        {timeline:TIME,durationNanos:stamp-origin} : {timeline:EVENT,sequence:index};
      await viewer.setTime({...cursor,recording:recording.storeId,playState:"paused"});
    }
  }
  replayStore = recording.storeId;
  visibleStore = replayStore;
  qnxReplay = !native || parseStoreId(replayStore).applicationId === "FRAMELOCK-X";
  replayLabel = label;
  replayKind = file ? undefined : input;
  updateControls();
}

async function refreshSource() {
  const requestedStore = visibleStore;
  const requestedMode = mode;
  const {activeStoreId} = await viewer.getState();
  if (requestedStore === visibleStore && requestedMode === mode) visibleStore = activeStoreId;
}

launcher.addEventListener("click",()=>controls.showModal());
controls.addEventListener("click",event=>{
  const button = event.target.closest("button");
  if (!button || button.matches(":disabled")) return;
  if (button.dataset.source==="live") void perform(async()=>{
    if (visibleSource()!=="live") {
      await openViewer();
      mode="live";
      channel=viewer.openChannel("Live QNX");
    }
    await liveStatus();
  });
  else if (button.dataset.source) void perform(()=>replay(button.dataset.source));
  else if (button.dataset.action) void perform(()=>liveStatus(button.dataset.action,
    button.dataset.action.startsWith("recovery-") || button.id==="new-proposal"));
});
byId("recording").addEventListener("change",event=>{
  const file = event.target.files[0];
  if (file) void perform(async()=>{
    const max = /\.rrd$/i.test(file.name) ? 512_000_000 : 40_000_000;
    if (file.size>max) throw Error("The recording is too large for this viewer.");
    await replay(file);
  });
  event.target.value = "";
});

async function initialize() {
  try {
    ({token} = await (await request("/api/config")).json());
    if (new URLSearchParams(location.search).get("demo")==="1") {
      await openViewer();
      await viewer.open(`${location.origin}/demo.rrd`);
      const recording = await decodedRecording();
      replayStore = visibleStore = recording.storeId;
      replayLabel = "Optical registration fault";
      qnxReplay = true;
      mode = "replay";
      updateControls();
    } else {
      await replay();
    }
    startup.hidden = true;
    launcher.hidden = false;
    void perform(()=>liveStatus(),false);
    setInterval(()=>{
      if (busy) return;
      if (mode==="live" || controls.open) void perform(async()=>{
        await refreshSource();
        await liveStatus();
      },false);
      else void refreshSource().then(updateControls).catch(()=>{});
    },2500);
  } catch (error) {
    startup.firstChild.textContent = `Rerun could not start. ${error.message} `;
  }
}

if (document.getElementById("viewer")) void initialize();
