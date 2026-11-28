import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";

export async function testRerun({evalPage,click,text,until,screenshot,canvasClick}) {
  const status = () => text(".native-status");
  const mode = name => click(`[data-mode="${name}"]`);
  const call = body => evalPage(`(async()=>{
    const {viewer}=await import('/viewer-assets/viewer.js'); ${body}
  })()`);
  const range = () => call(`
    if (!viewer.ready) return {};
    const {recordings}=await viewer.getState();
    return Object.fromEntries(recordings[0]?.timelines.map(t=>[t.name,
      [String(t.timeRange?.start),String(t.timeRange?.end)]]) ?? []);
  `);
  const currentPose = () => evalPage("[...document.querySelectorAll('.measurements strong')].map(e=>e.textContent)");
  const started = performance.now();
  await until(async()=> (await status())?.includes("Replay ·"), "Rerun replay (check the native status for errors)");
  console.log(`Rerun replay ready in ${Math.round(performance.now()-started)} ms after navigation`);
  assert.equal(await call("return (await viewer.getState()).viewerVersion"),"0.44.0");
  assert.equal(await evalPage("document.querySelector('.native-canvas canvas').getBoundingClientRect().width > 640"),true);
  assert.equal(await evalPage("document.querySelector('.native-toolbar [class*=FoxgloveStack-root] button[aria-label*=recording]').disabled"),false);
  assert.equal(await evalPage("document.querySelector('#timeline-panel').hidden"),true);
  const entities = () => call(`return (await viewer.getRecordingSchema({pathsOnly:true})).entities.map(e=>e.entityPath);`);
  for (const path of ["/world/committed", "/world/proposal", "/events/state"]) assert.ok((await entities()).includes(path),path);
  const records = await evalPage(`(async()=> (await (await fetch('/api/recording')).text()).trim().split(String.fromCharCode(10)).map(row=>{
    const f=JSON.parse(row); return [f.time_ns,...['x_m','y_m','heading_rad'].map(k=>f.result[k])];
  }))()`);
  const times = await range();
  assert.deepEqual(times["QNX event"],["0",String(records.length-1)]);
  assert.deepEqual(times["QNX elapsed"],["0",String(records.at(-1)[0]-records[0][0])]);
  assert.deepEqual(await call(`return Promise.all([viewer.saveRecording(),viewer.saveBlueprint()].map(async stream=>{
    const bytes=await new Response(stream).arrayBuffer(); return new TextDecoder().decode(bytes.slice(0,4));
  }));`),["RRF2","RRF2"]);
  assert.equal(await evalPage(`(async()=>{
    const notice=await fetch('/viewer-notices');
    const source=await fetch('/viewer-source/Stack.tsx');
    const licenses=await fetch('/viewer-source/dependency-licenses.md');
    return (await notice.text()).includes('MPL-2.0') && (await source.text()).includes('FoxgloveStack') && licenses.ok;
  })()`),true);
  await screenshot("upstream-rerun",1440,900,false,".native-mount canvas");
  await screenshot("embedded-replay-1440",1440,900);
  await screenshot("embedded-replay-1920",1920,1080);
  await screenshot("embedded-replay-390",390,844,true);
  await screenshot("workbench-1440",1440,900);
  await canvasClick(".native-mount canvas",0.027,151);
  await until(()=>call(`return (await viewer.getState()).recordings[0].playState==='playing';`),"Rerun canvas Play button");
  await call(`await viewer.setTime({timeline:'QNX event',sequence:0,playState:'paused'});`);
  await until(async()=>JSON.stringify(await currentPose())===JSON.stringify(records[0].slice(1).map(v=>v.toFixed(5))),"native sequence seeks the authoritative pose");
  assert.match(await text("#native-event"),/^Event 1 \/ /);
  await call(`await viewer.setTime({timeline:'QNX elapsed',durationNanos:0,playState:'playing'});`);
  await until(async()=>!(await text("#native-event")).startsWith("Event 1 / "),"native playback advances the inspector");
  await click("#witness-recording");
  await until(async()=> (await status())?.includes("Replay ·") && (await entities()).includes("/world/witness"),"witness landmarks decoded by Rerun");
  await screenshot("witness-replay-1440",1440,900);
  const unknown = await evalPage(`(async()=> (await (await fetch('/api/witness-recording')).text())
    .trim().split(String.fromCharCode(10)).findIndex(row=>JSON.parse(row).result.outcome===2))()`);
  assert.ok(unknown>=0);
  await call(`await viewer.setTime({timeline:'QNX event',sequence:${unknown},playState:'paused'});`);
  const actualSeek = await call(`const snapshot=await viewer.getState();
    return snapshot.recordings.map(r=>[r.storeId,r.currentTime?.timeline,String(r.currentTime?.time),r.playState]);`);
  assert.ok(actualSeek.some(([,timeline,time])=>timeline==="QNX event" && time===String(unknown)),
    `Rerun native seek state ${JSON.stringify(actualSeek)} for event ${unknown}`);
  await until(async()=> (await text("#native-event")).startsWith(`Event ${unknown+1} /`),"native cursor on the unknown transaction");
  assert.match(await text("#inspection"),/authoritative pose cannot currently be confirmed/i);
  await screenshot("witness-unknown-1440",1440,900);
  await call(`await viewer.setTime({timeline:'QNX event',sequence:${unknown+1},playState:'paused'});`);
  await until(async()=>{
    const pose = await currentPose();
    return pose.length===3 && pose.every(value=>Number.isFinite(Number(value)));
  },"later guest record presents a confirmed pose");
  await mode("offline");
  await until(async()=> (await text(".native-overlay"))?.includes("Choose Live or Replay"),"historical Foxglove EmptyState");
  await screenshot("foxglove-source-components-1440",1440,900);

  if (!process.argv.includes("--live")) return;
  await mode("live");
  await until(async()=> (await status())?.includes("Live ·"),"authenticated QNX live mode");
  const scenario = async (action, message) => {
    const before = (await range())["QNX event"]?.[1] ?? "-1";
    const selector = `[data-action="${action}"]`;
    await until(()=>evalPage(`!document.querySelector(${JSON.stringify(selector)}).disabled`),`${action} available`);
    await click(selector);
    await until(async()=> (await text("#inspection")).includes(message),`${action} decision`);
    await until(async()=> BigInt((await range())["QNX event"]?.[1] ?? "-1") > BigInt(before),`${action} native live append`);
  };
  await scenario("healthy","committed the exact proposal");
  const expected = await evalPage(`(async()=>{
    const qnx=await (await fetch('/api/live')).json();
    if (!qnx.connected) return [];
    return ['x_m','y_m','heading_rad'].map(key=>qnx.status[key].toFixed(5));
  })()`);
  assert.deepEqual(await currentPose(),expected);
  await screenshot("live-qnx-1440",1440,900);
  await scenario("shared","Survey ranges and primary position disagree");
  const pose = await currentPose();
  await click('[data-recovery-action="recovery-begin"]');
  await until(()=>evalPage(`Boolean(document.querySelector('[data-recovery-action="recovery-collect"]'))`),"native witness recovery epoch");
  await click('[data-recovery-action="recovery-collect"]');
  await until(async()=> (await text("#recovery-inspection"))?.match(/Qualified/g)?.length===2,"native witness qualifying sets");
  assert.deepEqual(await currentPose(),pose);
  await screenshot("witness-recovery-qualified-1440",1440,900);
  await click('[data-recovery-action="recovery-finish"]');
  await until(async()=> (await text("#recovery-inspection"))?.includes("Accepted by QNX"),"native witness recovery accepted");
  assert.deepEqual(await currentPose(),pose);
  await screenshot("witness-recovery-finished-1440",1440,900);

  if (process.env.WORKBENCH_TEST_SESSION) {
    const stopped=spawnSync("python",["dashboard/gateway.py","--session",process.env.WORKBENCH_TEST_SESSION,"--stop-session"],
      {encoding:"utf8",windowsHide:true});
    assert.equal(stopped.status,0,stopped.stderr);
    await until(async()=> (await status())?.includes("QNX disconnected"),"Rerun marks disconnected data as retained");
    assert.match(await text("#inspection"),/authoritative pose cannot currently be confirmed/i);
    assert.equal(await evalPage("document.querySelector('[data-action=healthy]').disabled"),true);
    await screenshot("qnx-disconnected-1440",1440,900);
  }
}
