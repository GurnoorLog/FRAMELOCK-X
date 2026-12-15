import { WebViewer } from "@rerun-io/web-viewer";
import evidence, { mm } from "./evidence.js";
import "./style.css";

const viewer = new WebViewer();
const selector = document.querySelector("#recording");
const status = document.querySelector("#status");
const retry = document.querySelector("#retry");
const finding = document.querySelector("#finding");
const checkpoints = [...document.querySelectorAll("[data-event]")];
const narrow = matchMedia("(max-width: 700px)");
const recordings = {
  fault: ["/recordings/demo.rrd", "QNX elapsed"],
  witness: ["/recordings/witness.rrd", "QNX event"],
};
let activeRecording;
const params = new URLSearchParams(location.search);
selector.value = params.get("recording") === "witness" ? "witness" : "fault";

function fitPanels() {
  if (!viewer.ready) return;
  for (const panel of ["blueprint", "selection"]) {
    viewer.overridePanelState(panel, narrow.matches ? "collapsed" : null);
  }
}

async function seek(name) {
  const event = evidence[name];
  await viewer.setTime({
    recording: activeRecording, timeline: recordings[selector.value][1],
    durationNanos: event.time, playState: "paused",
  });
  const result = event.applied === 1 ? "Motion committed."
    : event.applied === 0 ? "Proposed motion was not committed."
    : event.action === "finish" ? `Explicit finish accepted · ${event.sets} qualifying sets.`
    : "Revalidation started.";
  const measurement = Number.isFinite(event.separation) && Number.isFinite(event.limit)
    ? ` · ${mm(event.separation)} separation / ${mm(event.limit)} limit.` : "";
  finding.textContent = `${event.state}${event.reason ? " / " + event.reason : ""}. ${result}${measurement}`;
  finding.classList.toggle("hold", name === "fault");
  for (const button of checkpoints) {
    button.setAttribute("aria-current", String(button.dataset.event === name));
  }
  history.replaceState(null, "", "?event=" + name);
}

function reportError(error) {
  status.textContent = "Replay could not start. " + error.message;
  retry.hidden = false;
}

async function show() {
  selector.disabled = true;
  retry.hidden = true;
  for (const button of checkpoints) button.disabled = true;
  status.textContent = "Loading recorded QNX evidence…";
  finding.textContent = "";
  finding.classList.remove("hold");
  try {
    if (!viewer.ready) {
      await viewer.start(null, document.querySelector("#viewer"), {
        width:"100%", height:"100%", hideWelcomeScreen:true, checkForUpdatesOnStartup:false,
        analytics:"off", theme:"dark", renderBackend:"webgl",
      });
    }
    const [path, timeline] = recordings[selector.value];
    const {storeIds} = await viewer.open(new URL(path, location.origin).href);
    if (!storeIds.length) throw Error("Rerun did not load the recording.");
    activeRecording = storeIds[0];
    const witness = selector.value === "witness";
    document.querySelector("#checkpoints").hidden = witness;
    document.querySelector("#guide-title").textContent = witness ? "Experimental witness" : "Recorded checkpoints";
    document.querySelector(".caption").hidden = witness;
    if (witness) {
      await viewer.setTime({recording:activeRecording, timeline, sequence:1, playState:"paused"});
      finding.textContent = "Recorded range evidence from the optional witness. Coverage depends on landmark geometry.";
      history.replaceState(null, "", "?recording=witness");
    } else {
      const requested = new URLSearchParams(location.search).get("event");
      await seek(Object.hasOwn(evidence, requested) ? requested : "fault");
      for (const button of checkpoints) button.disabled = false;
    }
    fitPanels();
    status.textContent = "Replay QNX · " + selector.selectedOptions[0].textContent;
  } catch (error) {
    reportError(error);
  } finally {
    selector.disabled = false;
  }
}

for (const button of checkpoints) {
  button.addEventListener("click", () => void seek(button.dataset.event).catch(reportError));
}
selector.addEventListener("change", show);
retry.addEventListener("click", show);
narrow.addEventListener("change",fitPanels);
void show();
