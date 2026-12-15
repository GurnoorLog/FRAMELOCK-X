import { WebViewer } from "@rerun-io/web-viewer";
import evidence, { mm } from "./evidence.js";
import "./style.css";

const viewer = new WebViewer();
const element = id => document.getElementById(id);
// Browser regressions exercise the native viewer's playback API on this replay-only host.
Object.defineProperty(element("viewer"), "replayViewer", {value: viewer});
const selector = element("recording");
const checkpoint = element("checkpoint");
const status = element("status");
const retry = element("retry");
const phase = element("phase");
const paths = {fault:"demo.rrd", witness:"witness.rrd"};
const stores = new Map();
const params = new URLSearchParams(location.search);
let busy = false;
let lastKey;

function render(event, label = "No matched QNX event") {
  const unknown = event?.outcome === 2;
  const known = event?.outcome === 0;
  const hold = known && event.state?.startsWith("HOLD");
  const decision = known
    ? hold ? (event.reason === "AMBIGUOUS" ? "Ambiguous spatial evidence" : event.state.replaceAll("_", " "))
      : [event.state, event.reason].filter(Boolean).join(" / ")
    : unknown ? "Unknown reply" : event ? "Unavailable" : "—";
  const transaction = !known ? (unknown ? "Outcome unknown" : "—")
    : event.applied === 1 ? "Motion committed"
    : event.applied === 0 ? "Proposal not committed"
    : event.action === "finish" && event.state === "VERIFIED"
      ? `Explicit finish · ${event.sets} qualifying sets` : "No motion transaction";
  element("event-id").textContent = event ? `Recorded event #${event.index}` : label;
  element("residual").textContent = Number.isFinite(event?.separation) ? mm(event.separation) : "—";
  element("limit").textContent = Number.isFinite(event?.limit) ? mm(event.limit) : "—";
  element("decision").textContent = decision;
  element("transaction").textContent = transaction;
  element("pose").textContent = event?.unchanged ? "Authoritative pose unchanged"
    : known && event.pose?.every(Number.isFinite)
    ? `${event.applied === 1 ? "Committed" : "Reported"} · ${event.pose.map(n => n.toFixed(4)).join(", ")} m (XY)`
    : unknown ? "Unreconciled" : "—";
  phase.hidden = !event;
  phase.textContent = hold ? "Hold" : unknown ? "Unknown" : decision.split(" / ")[0];
  phase.classList.toggle("hold", hold);
  phase.classList.toggle("critical", unknown || event?.outcome === 1);
  checkpoint.value = [...checkpoint.options].some(option => option.value === String(event?.index))
    ? String(event.index) : "";
}

async function updateInspector() {
  const state = await viewer.getState();
  const recording = state.recordings.find(recording => recording.storeId === state.activeStoreId);
  const source = stores.get(state.activeStoreId);
  const cursor = recording?.currentTime;
  if (!busy && retry.hidden) {
    if (source) selector.value = source;
    const sourceLabel = source
      ? "Replay QNX · " + selector.selectedOptions[0].textContent
      : "Replay · Select a FRAMELOCK-X recording";
    if (status.textContent !== sourceLabel) status.textContent = sourceLabel;
  }
  const time = cursor?.time;
  let event;
  let label = "Select a FRAMELOCK-X recording and QNX timeline";
  if (source && time != null) {
    if (cursor.timeline === "QNX event") {
      event = evidence[source].find(frame => frame.index === Number(time));
    } else if (cursor.timeline === "QNX elapsed") {
      const elapsed = Number(time);
      const candidates = evidence[source].filter(frame => frame.time !== null && frame.time <= elapsed);
      const latest = Math.max(...candidates.map(frame => frame.time));
      const matches = candidates.filter(frame => frame.time === latest);
      if (matches.length === 1) [event] = matches;
      if (matches.length > 1) label = "Shared timestamp · select the QNX event timeline";
    }
  }
  checkpoint.disabled = source !== "fault";
  checkpoint.closest("label").hidden = source !== "fault";
  const key = event ? `${source}:${event.index}` : label;
  if (key !== lastKey) {
    lastKey = key;
    render(event, label);
  }
}

async function seek(store, index) {
  await viewer.setTime({recording:store, timeline:"QNX event", sequence:index, playState:"paused"});
}

async function show() {
  busy = true;
  selector.disabled = true;
  checkpoint.disabled = true;
  checkpoint.closest("label").hidden = selector.value !== "fault";
  retry.hidden = true;
  status.textContent = "Loading recorded QNX evidence…";
  render(null, "Loading recording");
  lastKey = undefined;
  try {
    if (!viewer.ready) {
      await viewer.start(null, element("viewer"), {
        width:"100%", height:"100%", hideWelcomeScreen:true, checkForUpdatesOnStartup:false,
        analytics:"off", theme:"dark", renderBackend:"webgl",
      });
      viewer.overridePanelState("blueprint", "collapsed");
      viewer.overridePanelState("selection", "collapsed");
    }
    const source = selector.value;
    const {storeIds} = await viewer.open(new URL("/recordings/" + paths[source], location.origin).href);
    if (!storeIds.length) throw Error("Rerun did not load the recording.");
    stores.set(storeIds[0], source);
    if (source === "fault") {
      const requested = Number(new URLSearchParams(location.search).get("event"));
      const target = evidence.fault.find(frame => frame.index === requested) ?? evidence.fault[0];
      await viewer.setTime({recording:storeIds[0], timeline:"QNX elapsed", durationNanos:target.time, playState:"paused"});
    } else {
      await seek(storeIds[0], 1);
    }
    await updateInspector();
    status.textContent = "Replay QNX · " + selector.selectedOptions[0].textContent;
  } catch (error) {
    status.textContent = "Replay could not start. " + error.message;
    retry.hidden = false;
  } finally {
    busy = false;
    selector.disabled = false;
  }
}

let reading = false;
setInterval(async () => {
  if (!viewer.ready || busy || reading || document.hidden) return;
  reading = true;
  try {
    await updateInspector();
  } catch {
    lastKey = undefined;
    render(null, "Waiting for native cursor");
  } finally {
    reading = false;
  }
}, 200);

selector.value = params.get("recording") === "witness" ? "witness" : "fault";
selector.addEventListener("change", () => {
  history.replaceState(null, "", "?recording=" + selector.value);
  void show();
});
checkpoint.addEventListener("change", async () => {
  if (!checkpoint.value) return;
  const {activeStoreId} = await viewer.getState();
  if (stores.get(activeStoreId) !== "fault") return;
  await seek(activeStoreId, Number(checkpoint.value));
  history.replaceState(null, "", "?event=" + checkpoint.value);
});
element("panels").addEventListener("change", event => viewer.togglePanelOverrides(!event.target.checked));
retry.addEventListener("click", () => location.reload());
void show();
