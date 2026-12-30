"use strict";
// Spaces that landed one key early or late, or inside a word, typed through Session like in the live program.
// Every row comes from a sentence the word pairs never saw (tools/pack/spaces.js). The slips are made up:
// the gates protect against regressions and are not claims about real typing. Three plain known words are also easier
// than whole sentences with names and punctuation, where about 10 to 20% fewer come out right.
const fs=require("node:fs"),cp=require("node:child_process"),assert=require("node:assert/strict");
const rows=fs.readFileSync("tests/data/spaces-v1.tsv","utf8").trim().split(/\r?\n/).map(l=>l.split("\t"));
const kinds={
  "space one key early":([p,a,b])=>[p,a.slice(0,-1),a.slice(-1)+b],
  "space one key late":([p,a,b])=>[p,a+b[0],b.slice(1)],
  "space inside a word":([p,a,b],i)=>{const j=1+i%(b.length-1);return [p,a,b.slice(0,j),b.slice(j)]},
  "space missing":([p,a,b])=>[p,a+b],
  "no slip":r=>r};
// The middle word becomes something that is no word, but whose spaces are right, so hardly any may move.
// A few names are glued words people write ("inthe"), and splitting those is right.
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const {observed,buckets}=require("../tools/pack/weights")(valid);
const names=[...observed].filter(w=>!valid.has(w)&&/^[a-z]{2,10}$/.test(w)&&buckets.get(w)<=700).sort();
const jargon=fs.readFileSync("tests/data/technical-v1.txt","utf8").split(/\s+/).filter(w=>/^[a-z]+$/.test(w));
const middle={
  "name or jargon":(a,i)=>i%5?names[i*7919%names.length]:jargon[i%jargon.length],
  "single letter":(a,i)=>"bcdefghjklmnopqrstuvwxyz"[i%24],
  "letter doubled":(a,i)=>{const j=i%a.length;return a.slice(0,j)+a[j]+a.slice(j)},
  "letter missing":(a,i)=>{const j=i%a.length;return a.slice(0,j)+a.slice(j+1)}};
const right=Object.entries(middle).flatMap(([k,f])=>rows.map((r,i)=>[k,[r[0],f(r[1],i),r[2]].join(" ")]));
const cases=Object.entries(kinds).flatMap(([k,f])=>rows.map((r,i)=>[k,f(r,i).join(" "),r.join(" ")]));
const run=cp.spawnSync(process.env.QT_SPACES||"build/spaces_probe.exe",{input:[...cases,...right].map(c=>c[1]).join("\n")+"\n",encoding:"utf8",maxBuffer:1<<28});
assert.equal(run.status,0);
const out=run.stdout.trim().split(/\r?\n/).map(l=>l.split("\t"));
assert.equal(out.length,cases.length+right.length);
const result={};
for(const k of Object.keys(kinds))result[k]=[0,1,2].map(()=>({fixed:0,wrong:0}));
cases.forEach(([k,typed,want],i)=>out[i].forEach((x,j)=>{if(x===want){if(typed!==want)result[k][j].fixed++}else if(x!==typed)result[k][j].wrong++}));
const share=n=>(100*n/rows.length).toFixed(1).padStart(5)+"%";
for(const [k,t] of Object.entries(result))
  console.log(k.padEnd(20),rows.length,["strict","balanced","eager"].map((m,i)=>`${m} ${share(t[i].fixed)} fixed ${share(t[i].wrong)} wrong`).join(" | "));
const glued=s=>s.replace(/ /g,"").toLowerCase(),moved={};
for(const k of Object.keys(middle))moved[k]=[0,0,0];
right.forEach(([k,typed],i)=>out[cases.length+i].forEach((x,j)=>{if(x!==typed&&glued(x)===glued(typed)){++moved[k][j];
  if(process.argv.includes("-v")&&j===1)console.log("moved:",typed,"=>",x)}}));
for(const [k,t] of Object.entries(moved))console.log(k.padEnd(20),rows.length,["strict","balanced","eager"].map((m,i)=>`${m} ${t[i]} spaces moved`).join(" | "));
if(process.argv.includes("-v"))cases.forEach(([k,typed,want],i)=>{if(k==="no slip"&&out[i].some(x=>x!==want))console.log("changed:",typed,"=>",out[i].join(" | "))});
const least={"space one key early":[87,88,88.5],"space one key late":[87.5,89,89],"space inside a word":[61,79,85],"space missing":[75,78,78]};
const most={"space one key early":[6.2,6.8,7],"space one key late":[6.7,6.9,7.4],"space inside a word":[3,2,2],"space missing":[1.6,1.4,1.5]};
for(const k of Object.keys(least))result[k].forEach((t,i)=>{
  assert(100*t.fixed>=least[k][i]*rows.length,`${k}: fewer fixed`);
  assert(100*t.wrong<=most[k][i]*rows.length,`${k}: more wrong`)});
assert(result["no slip"].every(t=>t.wrong<=2),"Correct words were changed");
const limit={"name or jargon":[15,16,17],"single letter":[4,12,20],"letter doubled":[5,6,7],"letter missing":[6,14,20]};
for(const k of Object.keys(limit))moved[k].forEach((n,i)=>assert(n<=limit[k][i],`${k}: more spaces moved`));
// A missing space next to "a". The word after decides: "froma friend" is "from a", "froma a friend" is "from".
const heads=["it came from","we have","she left with","he works in","this is","it was","made of","good for","we need such","it looks like"];
const tails=["friend","book","problem","dog","week","car","house","long time","new one","good idea"];
const lone=heads.flatMap(h=>tails.flatMap(t=>[["before a",`${h}a ${t}`,`${h} a ${t}`],["after a",`${h} a${t}`,`${h} a ${t}`],["one a too many",`${h}a a ${t}`,`${h} a ${t}`]]));
const shown=cp.spawnSync(process.env.QT_SPACES||"build/spaces_probe.exe",{input:lone.map(c=>c[1]).join("\n")+"\n",encoding:"utf8"}).stdout.trim().split(/\r?\n/).map(l=>l.split("\t"));
for(const [k,want] of Object.entries({"before a":[72,75,66],"after a":[64,65,65],"one a too many":[56,76,86]})){
  const t=[0,1,2].map(j=>lone.filter(([x,,w],i)=>x===k&&shown[i][j]===w).length);
  console.log(k.padEnd(20),100,["strict","balanced","eager"].map((m,j)=>`${m} ${t[j]} fixed`).join(" | "));
  if(process.argv.includes("-v"))lone.forEach(([x,typed,w],i)=>{if(x===k&&shown[i][1]!==w)console.log("missed:",typed,"=>",shown[i][1])});
  t.forEach((x,j)=>assert(x>=want[j],`${k}: fewer fixed`))}
console.log("Space gates passed");
