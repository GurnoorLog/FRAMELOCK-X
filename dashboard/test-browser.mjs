import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { join, resolve } from "node:path";

const output = resolve(process.env.WORKBENCH_SCREENSHOTS || "build/prompt4/screenshots");
const publicReplay = process.argv.includes("--public-replay");
const rerun = publicReplay || process.argv.includes("--rerun");
const hardware = rerun && process.argv.includes("--hardware");
const baseUrl = process.env.WORKBENCH_URL || "http://127.0.0.1:8765/";
const url = rerun ? baseUrl : new URL("/legacy/",baseUrl).href;
const chrome = process.env.CHROME_PATH || "C:/Program Files/Google/Chrome/Application/chrome.exe";
const port = process.env.WORKBENCH_CHROME_PORT || (hardware ? 9232 : rerun ? 9231 : 9229);
const profile = process.env.WORKBENCH_CHROME_PROFILE ||
  (hardware ? "build/final-rerun/chrome-hardware" : rerun ? "build/real-viewer/chrome" : "build/prompt4/chrome-test");
await mkdir(output, { recursive: true });
const browser = spawn(chrome, [
  "--headless=new", "--no-first-run", "--disable-background-networking",
  ...(!rerun ? ["--disable-gpu"] : hardware ? [] : ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]),
  "--remote-debugging-port=" + port, "--user-data-dir=" + resolve(profile), "about:blank",
], { stdio: "ignore", windowsHide: true });
const delay = ms => new Promise(done => setTimeout(done, ms));
async function until(check, description) {
  for (let i=0;i<200;i++) {
    if (await check()) return;
    await delay(150);
  }
  throw Error("Timed out waiting for " + description);
}
let socket;
try {
  let target;
  await until(async () => {
    try {
      const data = await (await fetch("http://127.0.0.1:" + port + "/json/list")).json();
      target = data.find(item => item.type === "page");
      return target;
    } catch { return false; }
  }, "browser debugger");
  socket = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((accept,reject) => {
    socket.addEventListener("open",accept,{once:true});
    socket.addEventListener("error",reject,{once:true});
  });
  let id = 0;
  const requests = new Map();
  const pageErrors = [];
  const browserLog = [];
  let protectedRecordingFetch;
  socket.onmessage = async ({data}) => {
    const message = JSON.parse(data);
    if (message.method === "Fetch.requestPaused" && protectedRecordingFetch) {
      try {
        await protectedRecordingFetch(message.params);
      } catch {
        await send("Fetch.failRequest",{requestId:message.params.requestId,errorReason:"Failed"});
      }
      return;
    }
    if (message.method === "Runtime.exceptionThrown") pageErrors.push(message.params.exceptionDetails);
    if (message.method === "Log.entryAdded" && message.params.entry.level === "error") {
      browserLog.push(`${message.params.entry.url}: ${message.params.entry.text}`);
    }
    if (!message.id || !requests.has(message.id)) return;
    const {resolve,reject,timer} = requests.get(message.id);
    requests.delete(message.id);
    clearTimeout(timer);
    if (message.error) reject(Error(message.error.message));
    else resolve(message.result);
  };
  function send(method,params={}) {
    const key = ++id;
    socket.send(JSON.stringify({id:key,method,params}));
    return new Promise((resolve,reject)=>{
      const timer = setTimeout(()=>{
        requests.delete(key);
        reject(Error("Browser command timed out: "+method));
      },15000);
      requests.set(key,{resolve,reject,timer});
    });
  }
  async function evalPage(expression) {
    const reply = await send("Runtime.evaluate",{expression,returnByValue:true,awaitPromise:true});
    if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception?.description || reply.exceptionDetails.text);
    return reply.result.value;
  }
  const click = selector => evalPage("document.querySelector(" + JSON.stringify(selector) + ").click()");
  async function canvasClick(selector,fractionX,bottomOffset) {
    const rect = await evalPage(`document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect().toJSON()`);
    const point = {x:rect.left+rect.width*fractionX,y:rect.bottom-bottomOffset};
    await send("Input.dispatchMouseEvent",{...point,type:"mouseMoved"});
    await send("Input.dispatchMouseEvent",{...point,type:"mousePressed",button:"left",buttons:1,clickCount:1});
    await delay(150);
    await send("Input.dispatchMouseEvent",{...point,type:"mouseReleased",button:"left",clickCount:1});
  }
  const text = selector => evalPage("document.querySelector(" + JSON.stringify(selector) + ")?.textContent");
  async function browserProcessMemory() {
    const {webSocketDebuggerUrl} = await (await fetch(`http://127.0.0.1:${port}/json/version`)).json();
    const connection = new WebSocket(webSocketDebuggerUrl);
    const processes = await new Promise((accept,reject)=>{
      const timer = setTimeout(()=>reject(Error("Browser process query timed out")),5000);
      connection.addEventListener("open",()=>connection.send(JSON.stringify({id:1,method:"SystemInfo.getProcessInfo"})),{once:true});
      connection.addEventListener("error",()=>reject(Error("Browser process query failed")),{once:true});
      connection.addEventListener("message",event=>{
        const reply = JSON.parse(event.data);
        if (reply.id!==1) return;
        if (reply.error) reject(Error(reply.error.message));
        else accept(reply.result.processInfo);
      });
      connection.addEventListener("close",()=>clearTimeout(timer),{once:true});
    }).finally(()=>connection.close());
    const measured = processes.filter(p=>["renderer","GPU"].includes(p.type) && Number.isInteger(p.id));
    if (!measured.length) return {};
    const probe = spawnSync("powershell.exe",["-NoProfile","-NonInteractive","-Command",
      `ConvertTo-Json -Compress -InputObject @(Get-Process -Id ${measured.map(p=>p.id).join(",")} -ErrorAction SilentlyContinue | Select-Object Id,PrivateMemorySize64,WorkingSet64)`],
      {encoding:"utf8",windowsHide:true,timeout:5000});
    if (probe.status!==0 || !probe.stdout.trim()) return {};
    const memory = JSON.parse(probe.stdout);
    return Object.fromEntries(["renderer","GPU"].map(type=>{
      const group = memory.filter(row=>measured.some(p=>p.id===row.Id && p.type===type));
      return [type,{
        count:group.length,
        privateBytes:group.reduce((total,row)=>total+row.PrivateMemorySize64,0),
        workingSetBytes:group.reduce((total,row)=>total+row.WorkingSet64,0),
      }];
    }));
  }
  async function screenshot(name,width,height,mobile=false,selector) {
    await send("Emulation.setDeviceMetricsOverride",{width,height,deviceScaleFactor:1,mobile});
    await delay(250);
    const rect = selector ? await evalPage(`document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect().toJSON()`) : null;
    const clip = rect ? {x:rect.x,y:rect.y,width:rect.width,height:rect.height,scale:1} : undefined;
    const image = await send("Page.captureScreenshot",{format:"png",clip});
    await writeFile(join(output,name+".png"),Buffer.from(image.data,"base64"));
    assert.equal(await evalPage("document.documentElement.scrollWidth <= window.innerWidth"),true,"No horizontal overflow at "+width);
  }
  await send("Runtime.enable");
  if (rerun) {
    await send("Log.enable");
    await send("Performance.enable");
  }
  await send("Page.enable");
  if (publicReplay && process.env.WORKBENCH_PREVIEW_COOKIES) {
    const origin = new URL(url);
    assert.equal(origin.protocol,"https:");
    const jar = await readFile(process.env.WORKBENCH_PREVIEW_COOKIES,"utf8");
    const rows = jar.split(/\r?\n/).map(line => line.replace(/^#HttpOnly_/,"").split("\t"));
    const matching = rows.filter(row => row.length === 7 && row[0] === origin.hostname);
    assert.ok(matching.length,"Authorized preview cookie is scoped to the test host");
    for (const [, , path, , , name, value] of matching) {
      const {success} = await send("Network.setCookie",{url:origin.origin,path,name,value,secure:true,httpOnly:true});
      assert.equal(success,true);
    }
    // Rerun's URL loader omits the Vercel cookie. Pass through the exact
    // authenticated CDN response for the two frozen RRD assets in preview QA.
    const cookie = matching.map(([, , , , , name, value]) => name + "=" + value).join("; ");
    const recordingUrls = ["demo.rrd","witness.rrd"].map(file => origin.origin + "/recordings/" + file);
    protectedRecordingFetch = async ({requestId,request}) => {
      assert.ok(recordingUrls.includes(request.url));
      const response = await fetch(request.url,{headers:{cookie},redirect:"error"});
      assert.equal(response.status,200);
      const body = Buffer.from(await response.arrayBuffer());
      await send("Fetch.fulfillRequest",{requestId,responseCode:200,
        responseHeaders:[{name:"Content-Type",value:"application/octet-stream"}],body:body.toString("base64")});
    };
    await send("Fetch.enable",{patterns:recordingUrls.map(urlPattern=>({urlPattern}))});
  }
  await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
  await send("Page.navigate",{url});
  if (publicReplay) {
    await until(async()=> (await text("h1"))?.includes("Verify where."),"public landing");
    await screenshot("landing-1920",1920,1080);
    await screenshot("landing-1440",1440,900);
    await screenshot("landing-390",390,844,true);
    await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
    await evalPage("document.querySelector('.primary').click()");
    await until(async()=> {
      const state = await text("#status");
      if (state?.includes("Replay could not start")) {
        console.error(await evalPage(`(async()=> {
          const v = document.querySelector('#viewer').replayViewer;
          const r = await fetch('/recordings/demo.rrd');
          return {http:r.status, browserLogs: (await v.getLogs()).map(log=>log.message)};
        })()`));
      }
      assert.doesNotMatch(state ?? "", /Replay could not start/);
      return state?.includes("Replay QNX");
    },"public fault replay");
    await until(async()=> (await text("#residual")) === "202.5 mm","fault cursor evidence");
    assert.equal(await text("#limit"),"35.1 mm");
    assert.equal(await text("#decision"),"Ambiguous spatial evidence");
    assert.equal(await text("#pose"),"Authoritative pose unchanged");
    assert.equal(await evalPage("Boolean(document.querySelector('#viewer canvas')) && !document.querySelector('[data-action], #controls-launcher')"),true);
    assert.equal(await evalPage(`(async()=>{
      const entries=performance.getEntriesByType("resource");
      const wasm=entries.find(r=>new URL(r.name).pathname.endsWith(".wasm"));
      return wasm && !entries.some(r=>new URL(r.name).pathname.startsWith("/api/")) &&
        (await fetch(wasm.name)).headers.get("Content-Type").startsWith("application/wasm") &&
        (await fetch("/recordings/demo.rbl")).ok;
    })()`),true);
    await screenshot("public-fault-1440",1440,900);
    assert.equal(await evalPage("document.documentElement.scrollHeight <= innerHeight"),true);
    const native = body => evalPage(`(async () => {
      const viewer = document.querySelector('#viewer').replayViewer;
      ${body}
    })()`);
    const cursor = () => native(`
      const state = await viewer.getState();
      const row = state.recordings.find(r => r.storeId === state.activeStoreId);
      return {time:Number(row.currentTime.time), mode:row.playState, store:row.storeId};
    `);
    async function checkNative(first) {
      const seek = (event, mode) => native(`await viewer.setTime({
        timeline:'QNX event', sequence:${event}, playState:'${mode}'
      });`);
      const at = event => until(async()=> (await text("#event-id")) === "Recorded event #" + event,
        "inspector matches native event " + event);
      await seek(first + 3, "paused");
      await at(first + 3);
      await seek(first, "paused");
      await at(first);
      await seek(first, "playing");
      await until(async()=> {
        const state = await cursor();
        return state.mode === "playing" && state.time > first &&
          (await text("#event-id")) !== "Recorded event #" + first;
      },"native playback and inspector advance");
      await native("await viewer.setTime({playState:'paused'});");
      await until(async()=> (await cursor()).mode === "paused","native playback paused");
      const paused = await cursor();
      await delay(400);
      assert.deepEqual(await cursor(),paused,"native paused cursor stays fixed");
      await seek(first,"paused");
      await at(first);
      return paused.store;
    }
    const faultStore = await checkNative(6);
    for (const [event, outcome, name] of [[12,/Motion committed/,"healthy"],[8,/REVALIDATING/,"recovery"],[11,/2 qualifying sets/,"finish"]]) {
      await evalPage(`{const checkpoint = document.querySelector('#checkpoint'); checkpoint.value='${event}'; checkpoint.dispatchEvent(new Event('change'));}`);
      await until(async()=> outcome.test(await text(name === "recovery" ? "#decision" : "#transaction")),name + " checkpoint");
      assert.equal(await text("#event-id"),"Recorded event #" + event);
      if (name !== "finish") await screenshot("public-" + name + "-1440",1440,900);
    }
    await screenshot("public-recovery-1920",1920,1080);
    await evalPage("const recording = document.querySelector('#recording'); recording.value='witness'; recording.dispatchEvent(new Event('change'))");
    await until(async()=> (await text("#status"))?.includes("Experimental witness"),"public witness replay");
    assert.equal(await text("#event-id"),"Recorded event #1");
    const witnessStore = await checkNative(1);
    assert.notEqual(witnessStore,faultStore,"switch activates a different native store");
    await screenshot("public-witness-390",390,844,true);
    await evalPage("{const recording=document.querySelector('#recording'); recording.value='fault'; recording.dispatchEvent(new Event('change'));}");
    await until(async()=> (await text("#residual")) === "202.5 mm","switch back restores fault measurements");
    assert.equal((await cursor()).store,faultStore);
    assert.deepEqual(browserLog,[],"Public replay browser console");
  } else if (rerun) {
    const { testRerun } = await import("./test-rerun.mjs");
    try {
      await testRerun({evalPage,click,text,until,screenshot,canvasClick,send,browserProcessMemory,output,url});
    } catch (error) {
      console.error("Rerun status:",await text("#startup"),await text("#source"),
        await text("#operation"),browserLog,pageErrors);
      throw error;
    }
  } else {
  await until(async()=> (await text("#source-label"))?.includes("Replay from QNX") &&
    (await text("#inspection"))?.includes("unique faulty source"), "native replay at optical disagreement");
  assert.equal(await text("#view-title"), "Spatial Workspace");
  assert.equal(await evalPage("Boolean(document.querySelector('#map [data-proposal=rejected]'))"),true);
  await until(async()=> (await text("#connection"))?.includes("QNX connected"), "live guest heartbeat");
  await screenshot("workspace-1440",1440,900);
  assert.equal(await evalPage("document.querySelector('footer').getBoundingClientRect().bottom <= innerHeight"),true);
  assert.equal(await evalPage("document.querySelector('#inspection').scrollHeight <= document.querySelector('#inspection').clientHeight"),true,"Inspector fits 1440×900");
  await screenshot("workspace-1920",1920,1080);
  await screenshot("workspace-390",390,844,true);
  await screenshot("workspace-320",320,720,true);
  await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
  assert.equal(await evalPage("[...document.querySelectorAll('[data-action]')].every(b=>b.disabled)"),true,"Replay cannot send scenarios");
  const original=await text("#event-number");
  const originalCursor=await evalPage("document.querySelector('.timeline-cursor').getAttribute('d')");
  assert.match(await text("#timeline-event"),/Optical registration shift/);
  await click('[data-inspector="inputs"] summary');
  await until(()=>evalPage('!document.querySelector(\'[data-inspector="inputs"]\').open'),"inspector section collapsed");
  await click("#next");
  assert.notEqual(await text("#event-number"),original);
  assert.equal(await evalPage('document.querySelector(\'[data-inspector="inputs"]\').open'),false,"Section preference survives seeking");
  await click('[data-inspector="inputs"] summary');
  await click("#previous");
  assert.equal(await text("#event-number"),original);
  assert.equal(await evalPage("document.querySelector('.timeline-cursor').getAttribute('d')"),originalCursor);
  await evalPage("document.querySelector('#seek').value=0; document.querySelector('#seek').dispatchEvent(new Event('input'))");
  assert.match(await text("#event-number"),/^1 \/ /);
  assert.equal(await evalPage(`(async()=>{
    const first=JSON.parse((await (await fetch('/api/recording')).text()).split(String.fromCharCode(10))[0]).result;
    return [...document.querySelectorAll('.measurements strong')].every((cell,i)=>
      cell.textContent===first[['x_m','y_m','heading_rad'][i]].toFixed(5));
  })()`),true,"Seeking updates the inspection to the recorded pose");
  await click("#focus-event");
  assert.match(await text("#map-scale"),/EVENT FIT/);
  await click("#reset-view");
  assert.doesNotMatch(await text("#map-scale"),/EVENT FIT/);
  await click("#play");
  await until(async()=> !(await text("#event-number")).startsWith("1 /"),"playback advancing");
  await click("#play");
  await click("#zoom-in");
  assert.match(await text("#map-scale"),/1\.3×/);
  await click("#reset-view");
  await click('[data-view="1"]');
  assert.match(await text("#view-title"),/Signals/);
  await screenshot("signals-1440",1440,900);
  await click('[data-view="2"]');
  assert.match(await text("#secondary"),/Prompt 3 v1/);
  assert.match(await text("#secondary"),/Geometry B/);
  await evalPage("document.querySelector('#family').value='common_mode'; document.querySelector('#family').dispatchEvent(new Event('change',{bubbles:true}))");
  assert.match(await text("#secondary"),/9\/9/);
  await screenshot("experiments-1440",1440,900);
  await click('[data-view="3"]');
  assert.match(await text("#secondary"),/Optical registration shift/);
  await screenshot("events-1440",1440,900);
  await click('[data-view="4"]');
  assert.match(await text("#secondary"),/workbench|capture|qnx/i);
  await click('[data-view="0"]');
  await click('[data-mode="offline"]');
  assert.match(await text("#inspection"),/Unknown/);
  assert.match(await text("#source-label"),/Offline/);
  assert.equal(await evalPage("document.querySelector('#seek').disabled"),true);
  await screenshot("offline-1440",1440,900);
  assert.match(await text("#connection"),/QNX connected/);

  if (process.argv.includes("--witness")) {
    await until(()=>evalPage("!document.querySelector('#witness-recording').hidden"),"native witness replay available");
    await click("#witness-recording");
    await until(async()=> (await text("#witness-inspection"))?.includes("Consistent translation"),"version 2 witness replay");
    assert.equal(await evalPage("document.querySelectorAll('.survey-ranges').length"),0);
    await click('[data-survey="landmarks"]');
    assert.equal(await evalPage("document.querySelectorAll('.survey-anchor').length"),3);
    await click('[data-survey="rangeCircles"]');
    assert.equal(await evalPage("document.querySelectorAll('.survey-ranges circle').length"),6);
    await screenshot("witness-survey-1440",1440,900);
    await click('[data-survey="rangeCircles"]');
    await click('[data-survey="pose"]');
    assert.match(await text("#map-scale"),/^POSE/);
    await click('[data-survey="conditioning"]');
    assert.equal(await evalPage("document.querySelectorAll('.survey-conditioning rect').length"),400);
    assert.match(await text("#legend"),/Derived condition/);
    await click("#witness-inspection summary");
    assert.equal(await evalPage("document.querySelectorAll('#witness-inspection details[open] tbody tr').length"),3);
    await screenshot("witness-conditioning-1440",1440,900);
    await click('[data-survey="conditioning"]');
    await click('[data-survey="landmarks"]');
    assert.equal(await evalPage("document.querySelectorAll('#map .survey-anchor').length"),3);
    await screenshot("witness-replay-1440",1440,900);
    await screenshot("witness-replay-1920",1920,1080);
    await screenshot("witness-replay-390",390,844,true);
    await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
    const lost = await evalPage(`(async()=>{
      const data=await (await fetch('/api/witness-recording')).text();
      return data.trim().split(String.fromCharCode(10)).map(JSON.parse).findIndex(frame=>frame.result.outcome===2);
    })()`);
    assert.ok(lost>=0,"Native recording includes an interrupted transaction");
    await evalPage("document.querySelector('#seek').value="+lost+"; document.querySelector('#seek').dispatchEvent(new Event('input'))");
    assert.match(await text("#inspection"),/Unknown/);
    await click('[data-view="2"]');
    await evalPage("document.querySelector('#experiment-version').value='witness'; document.querySelector('#experiment-version').dispatchEvent(new Event('change',{bubbles:true}))");
    assert.match(await text("#secondary"),/Geometry B \+ witness/);
    await click('[data-view="0"]');
  }

  if (process.argv.includes("--live")) {
    await click('[data-mode="live"]');
    const scenario = async (action, predicate) => {
      const selector = '[data-action="'+action+'"]';
      await until(()=>evalPage("!document.querySelector("+JSON.stringify(selector)+").disabled"),action+" enabled");
      await evalPage("document.querySelector('#scenario-menu').open=true");
      await click(selector);
      await until(async()=>predicate(await text("#inspection")),action+" decision rendered");
    };
    await scenario("healthy",value=>value.includes("committed the exact proposal"));
    await scenario("fault",value=>value.includes("unique faulty source"));
    await scenario("begin",value=>value.includes("Revalidating"));
    await scenario("finish",value=>value.includes("completed revalidation"));
    await scenario("healthy",value=>value.includes("committed the exact proposal"));
    const agreement = await evalPage(`(async()=>{
      const data=await (await fetch('/api/live')).json();
      const rendered=[...document.querySelectorAll('.measurements strong')].map(e=>e.textContent);
      return data.connected && ['x_m','y_m','heading_rad'].every((key,i)=>data.status[key].toFixed(5)===rendered[i]);
    })()`);
    assert.equal(agreement,true,"Rendered pose matches authoritative guest status");
    await screenshot("live-1440",1440,900);
    await scenario("ambiguous",value=>value.includes("unique faulty source"));
    if (process.argv.includes("--witness")) {
      await scenario("begin",value=>value.includes("Revalidating"));
      await scenario("finish",value=>value.includes("completed revalidation"));
      await scenario("shared",value=>value.includes("Survey ranges and primary position disagree"));
      assert.match(await text("#witness-inspection"),/WITNESS_DISAGREEMENT/);
      await screenshot("witness-live-1440",1440,900);
      if (process.argv.includes("--recovery")) {
        const recovery = key => '[data-recovery-action="'+key+'"]';
        const clickRecovery = key => until(()=>evalPage(`(() => {
          const button=document.querySelector(${JSON.stringify(recovery(key))});
          if (!button || button.disabled) return false;
          button.click();
          return true;
        })()`),key+" ready");
        await until(()=>evalPage("!!document.querySelector("+JSON.stringify(recovery("recovery-begin"))+")"),"guided begin");
        const heldPose = await evalPage("document.querySelector('.measurements').textContent");
        const heldEpoch = await evalPage("document.querySelector('[data-recovery-action=recovery-begin]').dataset.epoch");
        await clickRecovery("recovery-begin");
        await until(()=>evalPage("!!document.querySelector('[data-recovery-action=recovery-collect]')"),"new QNX epoch");
        const newEpoch = await evalPage("document.querySelector('[data-recovery-action=recovery-collect]').dataset.epoch");
        assert.equal(Number(newEpoch),Number(heldEpoch)+1);
        assert.match(await text("#recovery-inspection"),/Awaiting set/);
        await clickRecovery("recovery-collect");
        await until(async()=> (await text("#recovery-inspection"))?.match(/Qualified/g)?.length===2,"two qualifying sets");
        assert.match(await text("#recovery-inspection"),/Not requested/);
        assert.equal(await evalPage("document.querySelector('.measurements').textContent"),heldPose);
        await screenshot("recovery-qualified-1440",1440,900);
        const staleFinish = await evalPage(`(async()=>{
          const button=document.querySelector('[data-recovery-action="recovery-finish"]');
          const {token}=await (await fetch("/api/config")).json();
          const response=await fetch("/api/action/recovery-finish", {method:"POST",headers:{
            "X-Workbench-Token":token, "X-Workbench-Epoch":String(Number(button.dataset.epoch)-1),
          }});
          const data=await response.json();
          return data.status.state==="REVALIDATING" && data.frames.at(-1).result.reason==="EPOCH";
        })()`);
        assert.equal(staleFinish,true,"Superseded approval cannot finish a newer epoch");
        await clickRecovery("recovery-finish");
        await until(async()=> (await text("#recovery-inspection"))?.includes("Accepted by QNX"),"native finish acknowledged");
        assert.equal(await evalPage("document.querySelector('.measurements').textContent"),heldPose);
        await screenshot("recovery-finished-1440",1440,900);
        await clickRecovery("healthy");
        await until(async()=>await evalPage("document.querySelector('.measurements').textContent")!==heldPose,"separate motion committed");
        const finishIndex = await evalPage(`(async()=>{
          const body=await (await fetch("/api/live")).json();
          const input=document.querySelector("#recording-input");
          const files=new DataTransfer();
          files.items.add(new File([body.frames.map(frame=>JSON.stringify(frame)).join(String.fromCharCode(10))],
            "Native guided recovery.jsonl"));
          input.files=files.files;
          input.dispatchEvent(new Event("change"));
          return body.frames.findIndex(frame=>frame.action==="recovery-finish" && frame.result.reason==="RECOVERED");
        })()`);
        assert.ok(finishIndex>=0);
        await until(async()=> (await text("#source-label"))?.includes("Replay from QNX"),"guided recording playback");
        await evalPage("document.querySelector('#seek').value="+finishIndex+"; document.querySelector('#seek').dispatchEvent(new Event('input'))");
        assert.match(await text("#recovery-inspection"),/Accepted by QNX/);
        assert.equal(await evalPage("!!document.querySelector('[data-recovery-action]')"),false);
        await send("Emulation.setDeviceMetricsOverride",{width:390,height:844,deviceScaleFactor:1,mobile:true});
        await evalPage("document.querySelector('#recovery-inspection').scrollIntoView()");
        await screenshot("recovery-replay-390",390,844,true);
        await send("Emulation.setDeviceMetricsOverride",{width:1440,height:900,deviceScaleFactor:1,mobile:false});
        await click('[data-mode="live"]');
        await until(async()=> (await text("#source-label"))?.includes("Live QNX"),"return to live");
      }
    }
    if (process.env.WORKBENCH_TEST_SESSION) {
      const stopped=spawnSync("python",["dashboard/gateway.py","--session",process.env.WORKBENCH_TEST_SESSION,"--stop-session"],
        {encoding:"utf8",windowsHide:true});
      assert.equal(stopped.status,0,stopped.stderr);
      await until(async()=> (await text("#connection")).includes("QNX disconnected"),"guest disconnection in Live");
      assert.match(await text("#inspection"),/Authoritative pose cannot currently be confirmed|authoritative pose cannot currently be confirmed/);
      assert.equal(await evalPage("!document.querySelector('#witness-inspection')"),true);
      assert.equal(await evalPage("!document.querySelector('[data-survey]')"),true);
      assert.equal(await evalPage("!document.querySelector('[data-recovery-action]')"),true);
      if (process.argv.includes("--recovery")) assert.match(await text("#recovery-inspection"),/Authority unavailable/);
      assert.equal(await evalPage("document.querySelector('[data-action=healthy]').disabled"),true);
    }
  }
  }
  assert.deepEqual(pageErrors,[]);
  console.log("Browser interaction, pose and layout checks passed. Screenshots in " + output);
} finally {
  socket?.close();
  browser.kill();
}
