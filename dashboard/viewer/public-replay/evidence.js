import evidence from "virtual:demo-evidence";

export const mm = value => (value * 1000).toFixed(1) + " mm";
export default evidence;

const landing = document.querySelector("#landing-evidence");
if (landing) {
  const [fault] = evidence.fault;
  landing.innerHTML = `
    <div><span>Encoder–optical separation</span><strong>${mm(fault.separation)}</strong></div>
    <div><span>Recorded threshold</span><strong>${mm(fault.limit)}</strong></div>
    <div><span>Native decision</span><strong class="hold">${fault.reason} / HOLD</strong><small>Proposed motion was not committed.</small></div>`;
}
