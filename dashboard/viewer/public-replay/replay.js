import { WebViewer } from "@rerun-io/web-viewer";
import "./style.css";

const viewer = new WebViewer();
const selector = document.querySelector("#recording");
const status = document.querySelector("#status");
const recordings = {
  fault: ["/recordings/demo.rrd", "QNX elapsed", {durationNanos:5427647011}],
  witness: ["/recordings/witness.rrd", "QNX event", {sequence:1}],
};

async function show() {
  selector.disabled = true;
  status.textContent = "Loading recorded QNX evidence…";
  try {
    if (!viewer.ready) {
      await viewer.start(null, document.querySelector("#viewer"), {
        width:"100%", height:"100%", hideWelcomeScreen:true, checkForUpdatesOnStartup:false,
        analytics:"off", theme:"dark", renderBackend:"webgl",
      });
    }
    const [path, timeline, time] = recordings[selector.value];
    const {storeIds} = await viewer.open(new URL(path, location.origin).href);
    if (!storeIds.length) throw Error("Rerun did not load the recording.");
    await viewer.setTime({recording:storeIds[0], timeline, ...time, playState:"paused"});
    status.textContent = "Replay QNX · " + selector.selectedOptions[0].textContent;
  } catch (error) {
    status.textContent = "Replay could not start. " + error.message;
  } finally {
    selector.disabled = false;
  }
}

selector.addEventListener("change",show);
void show();
