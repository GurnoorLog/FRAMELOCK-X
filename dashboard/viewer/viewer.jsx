import { ThemeProvider, createTheme } from "@mui/material/styles";
import { WebViewer, parseStoreId } from "@rerun-io/web-viewer";
import { createRoot } from "react-dom/client";
import EmptyState from "./upstream/foxglove/EmptyState";
import Stack from "./upstream/foxglove/Stack";
import ToolbarIconButton from "./upstream/foxglove/ToolbarIconButton";

const theme = createTheme({ palette: { mode: "dark", primary: { main: "#86c9fb" } } });
const TIME = "QNX elapsed";
const EVENT = "QNX event";
export const viewer = new WebViewer();

function themed(children) {
  return <ThemeProvider theme={theme}>{children}</ThemeProvider>;
}

async function download(stream, filename) {
  const blob = await new Response(stream).blob();
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = filename;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function mountViewer(host, onCursor) {
  const toolbar = createRoot(host.querySelector(".native-toolbar"));
  const overlay = createRoot(host.querySelector(".native-overlay"));
  const canvasHost = host.querySelector(".native-mount");
  const status = host.querySelector(".native-status");
  let pending, busy = false, last;
  let mode, raw, channel, after = -1, replay = [], activeId, stamps = [];
  let cursorRead;

  function message(text) {
    host.querySelector(".native-overlay").hidden = !text;
    overlay.render(themed(text && <EmptyState>{text}</EmptyState>));
  }

  function report(error) {
    status.textContent = error.message;
    message("Rerun viewer unavailable. Switch to the legacy workspace to continue.");
  }

  function tools(ready) {
    toolbar.render(themed(
      <Stack direction="row" alignItems="center" gap={1}>
        <ToolbarIconButton title="Export Rerun recording" aria-label="Export Rerun recording"
          disabled={!ready} onClick={() => download(viewer.saveRecording(),"framelock.rrd").catch(report)}>RRD</ToolbarIconButton>
        <ToolbarIconButton title="Export Rerun blueprint" aria-label="Export Rerun blueprint"
          disabled={!ready} onClick={() => download(viewer.saveBlueprint(),"framelock.rbl").catch(report)}>RBL</ToolbarIconButton>
        <a href="/viewer-notices" target="_blank" rel="noreferrer">Notices</a>
      </Stack>,
    ));
  }

  async function viewerRecording() {
    for (let i=0;i<50;i++) {
      const snapshot = await viewer.getState();
      const current = snapshot.recordings.find(row => row.timelines.some(t => t.name===EVENT && t.timeRange));
      if (current) return current;
      await new Promise(done => setTimeout(done,100));
    }
    throw Error("The Rerun decoder did not expose the QNX event timeline.");
  }

  async function readCursor(event) {
    const id = activeId;
    if (mode!=="replay" || !replay.length || !id ||
        (event && event.recordingId!==parseStoreId(id).recordingId)) return;
    if (cursorRead?.id===id) {
      cursorRead.pending = true;
      return;
    }
    const read = {id,pending:true};
    cursorRead = read;
    try {
      while (read.pending && cursorRead===read) {
        read.pending = false;
        const snapshot = await viewer.getState();
        const cursor = snapshot.recordings.find(row => row.storeId===id)?.currentTime;
        if (!cursor || cursor.time==null || cursorRead!==read) continue;
        if (cursor.timeline===EVENT) {
          onCursor(Math.max(0,Math.min(replay.length-1,Number(cursor.time))));
        } else if (cursor.timeline===TIME) {
          const time = Number(cursor.time);
          let nearest, lastTime = -Infinity;
          for (const [index,stamp] of stamps) {
            if (stamp<=time && stamp>=lastTime) {
              nearest=index;
              lastTime=stamp;
            }
          }
          onCursor(nearest ?? stamps[0]?.[0] ?? 0);
        }
      }
    } catch {
      // The previous recording can disappear during a mode change.
    } finally {
      if (cursorRead===read) cursorRead=undefined;
    }
  }

  viewer.on("time_update",event => { void readCursor(event); });
  viewer.on("timeline_change",event => { void readCursor(event); });
  // A paused cursor can be updated on the current timeline without an event.
  setInterval(()=>{
    if (!host.hidden && !document.hidden && viewer.ready) void readCursor();
  },250);

  async function apply(input) {
    if (!input.token) return;
    const replace = mode!==input.mode || (input.mode==="replay" && raw!==input.raw);
    if (replace) {
      cursorRead=undefined;
      if (viewer.ready) viewer.stop();
      mode=input.mode;
      raw=input.raw;
      after=-1;
      activeId=undefined;
      tools(false);
      if (mode==="offline") {
        status.textContent="Offline";
        message("Choose Live or Replay to open native QNX telemetry.");
        return;
      }
      status.textContent="Starting the Rerun viewer…";
      message("Loading the Rerun visualization engine…");
      await viewer.start(null,canvasHost,{theme:"dark",memoryLimit:"512MB",hideWelcomeScreen:true,
        width:"100%",height:"100%",checkForUpdatesOnStartup:false,renderBackend:"webgl",analytics:"off"});
      channel=viewer.openChannel(mode==="live" ? "QNX live" : "QNX recording");
    }

    const headers={"X-Workbench-Token":input.token};
    if (mode==="replay" && replace) {
      replay=input.frames;
      if (!raw || !replay.length) {
        status.textContent="Replay";
        message("Open a QNX recording to start Replay.");
        return;
      }
      const response=await fetch("/api/rerun/replay.rrd",{ method:"POST",headers,body:raw });
      if (!response.ok) throw Error("QNX recording could not be converted to RRD.");
      channel.sendRrd(new Uint8Array(await response.arrayBuffer()));
      const recording=await viewerRecording();
      activeId=recording.storeId;
      const origin=replay.find(row=>Number.isSafeInteger(row.time_ns))?.time_ns;
      stamps=replay.flatMap((row,i)=>Number.isSafeInteger(row.time_ns) ? [[i,row.time_ns-origin]] : []);
      const selected=input.index;
      const clock=stamps.length===replay.length ? {timeline:TIME,durationNanos:stamps[selected][1]} :
        {timeline:EVENT,sequence:selected};
      await viewer.setTime({...clock,playState:"paused"});
      onCursor(selected);
      tools(true);
      status.textContent="Replay · recorded QNX telemetry";
      message("");
    } else if (mode==="live") {
      if (input.sequence>after) {
        const response=await fetch("/api/rerun/live.rrd?after="+after,{headers});
        if (!response.ok) throw Error("Live QNX recording could not be read.");
        const bytes=new Uint8Array(await response.arrayBuffer());
        if (bytes.length) {
          channel.sendRrd(bytes);
          if (after===-1) {
            await viewerRecording();
            await viewer.setTime({timeline:EVENT,playState:"following"});
            tools(true);
            message("");
          }
          after=Number(response.headers.get("X-Frame-Sequence"));
        }
      }
      status.textContent=input.online ? "Live · QNX connected" : "QNX disconnected · retained recording";
      if (after===-1) message(input.online ? "Run a scenario to read the first QNX event." : "No confirmed Live data is available.");
    }
  }

  async function drain() {
    busy=true;
    while (pending) {
      const input=pending;
      pending=undefined;
      try {
        await apply(input);
      } catch (error) {
        if (viewer.ready) viewer.stop();
        mode=undefined;
        report(error);
        tools(false);
      }
    }
    busy=false;
  }

  return {
    update(input) {
      if (last?.mode===input.mode && last.raw===input.raw && last.sequence===input.sequence &&
          last.online===input.online && last.token===input.token) return;
      last=input;
      pending=input;
      if (!busy) void drain();
    },
  };
}
