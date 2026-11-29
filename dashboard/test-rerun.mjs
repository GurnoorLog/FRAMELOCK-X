import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { writeFile } from "node:fs/promises";
import { basename, join, resolve } from "node:path";

export async function testRerun({evalPage,click,text,until,screenshot,canvasClick,send,browserProcessMemory,output,url}) {
  const call = body => evalPage(`(async()=>{
    const {viewer}=await import('/viewer-assets/viewer.js'); ${body}
  })()`);
  const get = key => call(`
    const state=await viewer.getState();
    const r=state.recordings.find(row=>row.storeId===state.activeStoreId);
    return ${key};
  `);
  const range = () => get(`Object.fromEntries(r?.timelines.map(t=>[t.name,
    [String(t.timeRange?.start),String(t.timeRange?.end)]]) ?? [])`);
  const entities = () => call(`return (await viewer.getRecordingSchema({pathsOnly:true})).entities.map(e=>e.entityPath);`);
  const cursor = () => get(`r?.currentTime && [r.currentTime.timeline,String(r.currentTime.time)]`);
  const clickEnabled = selector => until(()=>evalPage(`(() => {
    const button = document.querySelector(${JSON.stringify(selector)});
    if (!button || button.matches(':disabled')) return false;
    button.click();
    return true;
  })()`),`${selector} available`);
  const ready = () => evalPage(`(() => {
    const status = document.getElementById('startup');
    if (status?.textContent.includes('Rerun could not start')) throw Error(status.textContent);
    return status?.hidden;
  })()`);
  const reportBrowser = async (phase, elapsedMs) => {
    const runtime = await evalPage(`(() => {
      const gl = document.querySelector('#viewer canvas').getContext('webgl2');
      const extension = gl?.getExtension('WEBGL_debug_renderer_info');
      const wasm = performance.getEntriesByType('resource').find(r=>r.name.endsWith('.wasm'));
      return {
        renderer: extension ? gl.getParameter(extension.UNMASKED_RENDERER_WEBGL) : gl?.getParameter(gl.RENDERER),
        wasm: wasm && {transferred:wasm.transferSize, encoded:wasm.encodedBodySize, decoded:wasm.decodedBodySize},
      };
    })()`);
    const {metrics} = await send("Performance.getMetrics");
    const heap = Object.fromEntries(metrics.filter(m=>m.name.startsWith("JSHeap")).map(m=>[m.name,m.value]));
    const processMemory = await browserProcessMemory().catch(error=>({unavailable:error.message}));
    const measurement = {phase, ...(elapsedMs===null ? {} : {elapsedMs}), ...runtime, ...heap, processMemory};
    console.log(JSON.stringify(measurement));
    await writeFile(join(output,`${phase}-browser-metrics.json`),JSON.stringify(measurement,null,2));
  };
  const save = async (label, formats) => {
    for (const [method,ext] of formats) {
      const bytes = await call(`const result=await new Response(viewer.${method}()).arrayBuffer();
        return btoa(Array.from(new Uint8Array(result), byte=>String.fromCharCode(byte)).join(''));`);
      await writeFile(join(output,`${label}.${ext}`),Buffer.from(bytes,"base64"));
    }
  };
  const started = performance.now();
  await until(ready,"native startup and baseline decode");
  const startupMs = Math.round(performance.now()-started);
  const hardware = process.argv.includes("--hardware");
  await reportBrowser(hardware ? "driver-selected" : "desktop",startupMs);
  assert.equal(await get("state.viewerVersion"),"0.44.0");
  if (hardware) {
    await screenshot("browser-driver-selected",1440,900);
    return;
  }
  assert.equal(await evalPage(`(() => {
    const rect=document.querySelector('#viewer canvas').getBoundingClientRect();
    return rect.x===0 && rect.y===0 && rect.width===innerWidth && rect.height===innerHeight &&
      !document.querySelector('#navigation,#inspection,#timeline,#modes,footer,.app-header,.map-panel') &&
      !performance.getEntriesByType('resource').some(r=>r.name.includes('/legacy/'));
  })()`),true);
  const views = await get("state.views.map(v=>v.name).sort()");
  assert.deepEqual(views,["QNX decision","QNX events","Raw frame","Residuals and limits · m","World XY · metres"]);
  const paths = await entities();
  for (const path of ["/world/committed","/world/trajectory","/world/proposal","/world/rejected","/world/disagreement",
    "/events/milestones","/diagnostics/decision","/diagnostics/raw_frame"]) assert.ok(paths.includes(path),path);
  const frames = await evalPage(`(async()=> (await (await fetch('/api/recording')).text()).trim()
    .split(String.fromCharCode(10)).map(line=> {const row=JSON.parse(line); return [row.action,row.time_ns];}))()`);
  const stamps = frames.map(([,stamp])=>stamp);
  const fault = frames.findIndex(([action])=>action==="fault");
  assert.ok(fault>=0,"baseline contains a recorded registration fault");
  assert.deepEqual(await cursor(),["QNX elapsed",String(stamps[fault]-stamps[0])],"startup selects the recorded fault");
  const clocks = await range();
  assert.deepEqual(clocks["QNX event"],["0",String(stamps.length-1)]);
  assert.deepEqual(clocks["QNX elapsed"],["0",String(stamps.at(-1)-stamps[0])]);
  await screenshot("B-default-1440",1440,900);
  await save("browser-baseline",[["saveRecording","rrd"],["saveBlueprint","rbl"]]);
  await screenshot("B-default-1920",1920,1080);
  await screenshot("I-controls-closed",1440,900);
  await canvasClick("#viewer canvas",0.07,640);
  await until(()=>call(`return (await viewer.getSelection()).items.some(item=>item.type==='view');`),
    "native blueprint view selection opens the Selection panel");
  await screenshot("B-native-selection-1440",1440,900);
  await call(`await viewer.setTime({timeline:'QNX event',sequence:0,playState:'paused'});`);
  assert.deepEqual(await cursor(),["QNX event","0"]);
  await call(`await viewer.setTime({timeline:'QNX elapsed',durationNanos:0,playState:'playing'});`);
  await until(async()=> (await cursor())[0]==="QNX elapsed" && BigInt((await cursor())[1])>0n,"native playback advances");
  await call(`await viewer.setTime({timeline:'QNX event',sequence:${fault},playState:'paused'});`);
  await screenshot("G-native-replay",1440,900);

  await send("Emulation.setDeviceMetricsOverride",{width:390,height:844,deviceScaleFactor:1,mobile:true});
  const mobileStart = performance.now();
  await send("Page.navigate",{url});
  await until(async()=>await ready() && await evalPage("innerWidth===390"),"mobile ready");
  await reportBrowser("mobile-cached",Math.round(performance.now()-mobileStart));
  await screenshot("B-default-390",390,844,true);
  await click("#controls-launcher");
  await screenshot("H-controls-open-390",390,844,true);
  await click("#close-controls");
  await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
  await click("#controls-launcher");
  await screenshot("H-controls-open",1440,900);
  assert.equal(await text("#launcher-source"),"Replay QNX");
  assert.equal(await evalPage("document.querySelector('#scenarios').disabled"),true,"replay disables native operations");
  await clickEnabled('[data-source="witness"]');
  await until(async()=> (await text("#source")).includes("Witness capture"),"witness replay selected");
  await click("#close-controls");
  const unknown = await evalPage(`(async()=> (await (await fetch('/api/witness-recording')).text())
    .trim().split(String.fromCharCode(10)).findIndex(row=>JSON.parse(row).result.outcome===2))()`);
  assert.ok(unknown>=0);
  await call(`await viewer.setTime({timeline:'QNX event',sequence:${unknown},playState:'paused'});`);
  assert.deepEqual(await cursor(),["QNX event",String(unknown)]);
  await screenshot("G-witness-unknown",1440,900);
  await call(`await viewer.setTime({timeline:'QNX event',sequence:${unknown+1},playState:'paused'});`);
  assert.deepEqual(await cursor(),["QNX event",String(unknown+1)]);
  await screenshot("G-witness-next-confirmed",1440,900);
  await save("browser-witness",[["saveRecording","rrd"]]);
  await click("#controls-launcher");
  await clickEnabled('[data-source="baseline"]');
  await until(async()=> (await text("#source")).includes("Baseline capture"),"baseline can be restored");
  const demoPath = process.env.WORKBENCH_DEMO_RRD;
  if (demoPath) {
    await until(()=>evalPage("!document.querySelector('#recording').matches(':disabled')"),"recording picker available");
    await send("DOM.enable");
    const {root} = await send("DOM.getDocument");
    const {nodeId} = await send("DOM.querySelector",{nodeId:root.nodeId,selector:"#recording"});
    await send("DOM.setFileInputFiles",{nodeId,files:[resolve(demoPath)]});
    await until(async()=> (await text("#source")).includes(basename(demoPath)),"saved demonstration recording loads");
    const demoCursor = await cursor();
    assert.ok(
      JSON.stringify(demoCursor)===JSON.stringify(["QNX elapsed",String(stamps[fault]-stamps[0])]) ||
      JSON.stringify(demoCursor)===JSON.stringify(["QNX event",String(fault)]),
      `saved demo opens on the QNX fault, received ${JSON.stringify(demoCursor)}`,
    );
    await click("#close-controls");
    await screenshot("J-saved-fault-demo",1440,900);
    await click("#controls-launcher");
  }
  await click("#close-controls");

  if (!process.argv.includes("--live")) return;
  await click("#controls-launcher");
  await until(async()=> (await text("#connection"))==="QNX connected","QNX heartbeat");
  await clickEnabled('[data-source="live"]');
  await until(async()=> (await text("#source"))==="Following live QNX","select live source");
  assert.equal(await text("#launcher-source"),"Live QNX");
  assert.equal(await text("#witness-policy"),"Experimental witness required");
  const action = async (selector, reason, name) => {
    const button = selector.startsWith("#") ? selector : `[data-action="${selector}"]`;
    const before = (await range())["QNX event"]?.[1] ?? "-1";
    await clickEnabled(button);
    await until(async()=> (await text("#operation")).includes(reason),`${selector} native reply ${reason}`);
    await until(async()=> BigInt((await range())["QNX event"]?.[1] ?? "-1")>BigInt(before),`${selector} RRD append`);
    if (name) {
      await click("#close-controls");
      await screenshot(name,1440,900);
      await click("#controls-launcher");
    }
  };
  const status = () => evalPage(`(async()=> (await (await fetch('/api/live')).json()).status)()`);
  const pose = row => [row.x_m,row.y_m,row.heading_rad,row.last_command];
  await action("healthy","CONSUMED","C-live-healthy");
  const held = pose(await status());
  await action("fault","AMBIGUOUS","D-live-hold");
  assert.deepEqual(pose(await status()),held);
  await action("recovery-begin","RECOVERY_PENDING");
  await action("recovery-collect","REVALIDATING");
  assert.match(await text("#recovery-help"),/2 of 2 qualifying sets/);
  await action("recovery-finish","RECOVERED");
  await action("shared","WITNESS_DISAGREEMENT","E-witness-disagreement");
  assert.ok((await entities()).includes("/world/witness_ranges"));
  await action("recovery-begin","RECOVERY_PENDING");
  await action("recovery-collect","REVALIDATING");
  await action("recovery-finish","RECOVERED","F-guided-recovery-confirmed");
  assert.deepEqual(pose(await status()),held);
  await action("#new-proposal","CONSUMED");
  assert.notDeepEqual(pose(await status()),held);
  await save("browser-live",[["saveRecording","rrd"],["saveBlueprint","rbl"]]);
  await reportBrowser("live",null);
  const live = await evalPage(`(async()=> (await (await fetch('/api/live')).json()).frames.map(row=>JSON.stringify(row)).join(String.fromCharCode(10)))()`);
  await writeFile(join(output,"browser-live.jsonl"),live);

  if (process.env.WORKBENCH_TEST_SESSION) {
    const stopped=spawnSync("python",["dashboard/gateway.py","--session",process.env.WORKBENCH_TEST_SESSION,"--stop-session"],
      {encoding:"utf8",windowsHide:true});
    assert.equal(stopped.status,0,stopped.stderr);
    await until(async()=> (await text("#source")).includes("Live disconnected"),"disconnected live recording labeled retained");
    assert.equal(await text("#launcher-source"),"Live QNX · disconnected");
    assert.equal(await evalPage("document.querySelector('#scenarios').disabled"),true);
    await click("#close-controls");
    await screenshot("I-live-disconnected",1440,900);
  }
}
