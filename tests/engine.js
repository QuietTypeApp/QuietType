"use strict";
// Accuracy of the noisy-channel engine. Synthetic and authored data only.
// Gates protect against regressions; they are not real-world accuracy claims.
const fs=require("node:fs"),cp=require("node:child_process"),assert=require("node:assert/strict");
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const {weights,observed,buckets}=require("../tools/pack/weights")(valid);
const freq=w=>10**(-buckets.get(w)/100);
const tsv=f=>fs.readFileSync(f,"utf8").split(/\r?\n/).filter(l=>l&&l[0]!=="#").map(l=>l.split("\t"));
const human=tsv("tests/data/human-v1.tsv"),en=tsv("tests/data/en-v1.tsv").filter(r=>/^[a-z]+$/i.test(r[0]));
const hash=s=>{let h=0;for(const c of s)h=(h*31+c.charCodeAt(0))>>>0;return h};
const words=[...weights.keys()].sort(),abc=[..."abcdefghijklmnopqrstuvwxyz"];
const rows=["qwertyuiop","asdfghjkl","zxcvbnm"],pos={};
rows.forEach((r,y)=>[...r].forEach((c,x)=>pos[c]=[x+y*.5,y]));
const near=(a,b)=>a!==b&&Math.hypot(pos[a][0]-pos[b][0],pos[a][1]-pos[b][1])<1.3;
let seed=20261221;const rnd=()=>(seed=(Math.imul(seed,1103515245)+12345)>>>0)/2**32;
const pool=[...buckets.keys()].filter(w=>valid.has(w)&&w.length>=4),cum=[];let sum=0;
for(const w of pool)cum.push(sum+=freq(w));
const draw=()=>{const x=rnd()*sum;let l=0,h=cum.length-1;while(l<h){const m=(l+h)>>1;if(cum[m]<x)l=m+1;else h=m}return pool[l]};
const slip=(t,k)=>{const j=Math.floor(rnd()*t.length);
  if(k===0)return j+1<t.length?t.slice(0,j)+t[j+1]+t[j]+t.slice(j+2):t;
  if(k===1)return t.slice(0,j)+t.slice(j+1);
  if(k===2)return t.slice(0,j)+t[j]+t.slice(j);
  const n=abc.filter(c=>near(c,t[j]));return t.slice(0,j)+n[Math.floor(rnd()*n.length)]+t.slice(j+1)};
// An abbreviation such as "pls" is expanded by choice, so it cannot stand for a slip of "plus".
const slang=new Set(tsv("packs/en/slang.tsv").map(r=>r[0]));
const running=[];while(running.length<20000){const t=draw(),q=slip(t,running.length%4);if(q!==t&&!slang.has(q))running.push([q,t])}
const rare=[];let o=0;for(const t of valid){if(weights.has(t)||t.length<6||++o%73)continue;const j=o%t.length,q=t.slice(0,j)+t.slice(j+1);if(!valid.has(q))rare.push([q,t])}
// Words people really write that the dictionary lacks: names, brands, jargon.
const wild=[...observed].filter(w=>!valid.has(w)&&freq(w)>=1e-7).map(w=>[w,w]);
const tech=fs.readFileSync("tests/data/technical-v1.txt","utf8").split(/\s+/).filter(w=>/^[a-z]+$/i.test(w)).map(w=>[w,w]);
const sets={
 "human tune":human.filter(r=>hash(r[1])%2),"human held out":human.filter(r=>!(hash(r[1])%2)),
 "running-text slips":running,"rare-word slips":rare,
 "earlier holdout typos":en.filter(r=>r[5]==="holdout"&&r[0]!==r[1]),
 "clean controls":en.filter(r=>r[0]===r[1]),"technical terms":tech,"names and jargon":wild};
const input=Object.values(sets).flat().map(r=>r[0]).join("\n")+"\n";
const run=cp.spawnSync(process.env.QT_PROBE||"build/engine_probe.exe",{input,encoding:"utf8",maxBuffer:1<<28});
assert.equal(run.status,0);
process.stdout.write(run.stderr);
const out=run.stdout.trim().split(/\r?\n/).map(l=>l.split("\t"));
let at=0;const result={};
for(const [name,set] of Object.entries(sets)){
  const t=[0,1,2].map(()=>({fixed:0,wrong:0})),bad=[[],[],[]],miss=[];
  for(const [q,want] of set){const a=out[at++];a.forEach((x,i)=>{if(x===q){if(!i&&q!==want)miss.push(q);return}if(x===want)t[i].fixed++;else{t[i].wrong++;bad[i].push(q+">"+x)}})}
  result[name]=t;
  console.log(name.padEnd(22),String(set.length).padStart(6),["strict","balanced","eager"].map((m,i)=>`${m} ${t[i].fixed} fixed ${t[i].wrong} wrong`).join(" | "));
  if(process.argv.includes("-v")){console.log("   wrong:",bad[0].slice(0,60).join(" "));if(set.length<300)console.log("   missed:",miss.join(" "))}
}
// Typos in real sentences the word pairs never saw, with and without the word before.
const context=tsv("tests/data/context-v1.tsv"),told=[false,true].map(use=>{
  const p=cp.spawnSync(process.env.QT_PROBE||"build/engine_probe.exe",{input:context.map(r=>(use&&r[0]?r[0]+"\t":"")+r[1]).join("\n")+"\n",encoding:"utf8",maxBuffer:1<<28});
  assert.equal(p.status,0);
  const t=[0,1,2].map(()=>({fixed:0,wrong:0}));
  p.stdout.trim().split(/\r?\n/).forEach((l,i)=>l.split("\t").forEach((x,j)=>{if(x!==context[i][1])t[j][x===context[i][2]?"fixed":"wrong"]++}));
  console.log((use?"with":"without")+" previous word",context.length,["strict","balanced","eager"].map((m,i)=>`${m} ${t[i].fixed} fixed ${t[i].wrong} wrong`).join(" | "));
  return t});
// Many more fixes, and no larger share of the changes may be wrong.
const share=t=>t.wrong/(t.fixed+t.wrong);
assert(told[1].every((t,i)=>t.fixed>=told[0][i].fixed*1.1 && share(t)<=share(told[0][i])*1.05),"Context stopped helping");
const human0=["human tune","human held out"].map(n=>result[n][0]);
assert(human0.reduce((a,t)=>a+t.fixed,0)>=135 && human0.every(t=>!t.wrong),"Human misspellings regressed");
assert(result["running-text slips"][0].fixed>=12500 && result["running-text slips"][0].wrong<=12,"Slips regressed");
assert(!result["clean controls"][0].wrong && !result["technical terms"][0].wrong,"A correct word was changed");
// The same for Balanced, which is the default, and Eager. "cmake" is the one technical term they change.
const limits={"human tune":[[115,0],[116,1]],"human held out":[[90,0],[90,1]],"running-text slips":[[13900,26],[14700,75]],"rare-word slips":[[250,145],[300,225]],
  "clean controls":[[0,0],[0,0]],"technical terms":[[0,1],[0,1]],"names and jargon":[[0,360],[0,510]]};
for(const [name,want] of Object.entries(limits))want.forEach(([fixed,wrong],i)=>{const t=result[name][i+1];
  assert(t.fixed>=fixed && t.wrong<=wrong,`${["Balanced","Eager"][i]} regressed: ${name}, ${t.fixed} fixed ${t.wrong} wrong`)});
[[14500,90],[15300,135]].forEach(([fixed,wrong],i)=>assert(told[1][i+1].fixed>=fixed && told[1][i+1].wrong<=wrong,["Balanced","Eager"][i]+" regressed with the previous word"));
console.log("Engine gates passed");
