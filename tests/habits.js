"use strict";
// Does learning help? Simulated typists each make their own mix of slips. The
// engine sees counts from 60 or 300 of their earlier self-repairs, then new typos.
const fs=require("node:fs"),cp=require("node:child_process"),assert=require("node:assert/strict");
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const {observed,buckets}=require("../tools/pack/weights")(valid);
const freq=w=>10**(-buckets.get(w)/100),abc=[..."abcdefghijklmnopqrstuvwxyz"];
const pos={};["qwertyuiop","asdfghjkl","zxcvbnm"].forEach((r,y)=>[...r].forEach((c,x)=>pos[c]=[x+y*.5,y]));
const near=(a,b)=>a!==b&&Math.hypot(pos[a][0]-pos[b][0],pos[a][1]-pos[b][1])<1.3;
let seed=777;const rnd=()=>(seed=(Math.imul(seed,1103515245)+12345)>>>0)/2**32,pick=a=>a[Math.floor(rnd()*a.length)];
const pool=[...buckets.keys()].filter(w=>valid.has(w)&&w.length>=4),cum=[];let sum=0;for(const w of pool)cum.push(sum+=freq(w));
const draw=()=>{const x=rnd()*sum;let l=0,h=cum.length-1;while(l<h){const m=(l+h)>>1;if(cum[m]<x)l=m+1;else h=m}return pool[l]};
const sounds={a:"eiou",e:"aiou",i:"aeouy",o:"aeiu",u:"aeio",y:"i",c:"sk",s:"cz",k:"c",z:"s",g:"j",j:"g",d:"t",t:"d",m:"n",n:"m"};
const at=(t,j,del,ins)=>t.slice(0,j)+ins+t.slice(j+del);
const make=[ // same order as quiet::Slip
 (t,j)=>j+1<t.length?at(t,j,2,t[j+1]+t[j]):t, (t,j)=>at(t,j,0,t[j]), (t,j)=>at(t,j,1,""),
 (t,j)=>at(t,j,1,pick(abc.filter(c=>near(c,t[j])))), (t,j)=>sounds[t[j]]?at(t,j,1,pick([...sounds[t[j]]])):t,
 (t,j)=>at(t,j,0,pick(abc.filter(c=>near(c,t[j])))), (t,j)=>at(t,j,1,pick(abc))];
const people={average:[20,18,22,18,12,8,2],"letter swapper":[65,5,10,8,6,4,2],"neighbour-key hitter":[5,5,10,60,5,13,2],"key skipper":[8,5,70,7,6,2,2],"sound speller":[4,20,15,4,55,1,1]};
const kind=mix=>{let x=rnd()*mix.reduce((a,b)=>a+b);return mix.findIndex(p=>(x-=p)<0)};
const typo=mix=>{for(;;){const k=kind(mix),t=draw(),q=make[k](t,Math.floor(rnd()*t.length));if(q!==t&&!valid.has(q))return[q,t,k]}};
const wild=[...observed].filter(w=>!valid.has(w)&&freq(w)>=1e-7);
const jobs=[];
for(const [name,mix] of Object.entries(people)){
  const test=Array.from({length:6000},()=>typo(mix));
  const count=n=>{const c=Array(7).fill(0);for(let i=0;i<n;++i)c[typo(mix)[2]]++;return c};
  for(const [label,c] of [["new user",Array(7).fill(0)],["60 repairs",count(60)],["300 repairs",count(300)]])jobs.push({name,label,c,test});
}
const run=j=>new Promise((ok,no)=>{const p=cp.spawn(process.env.QT_PROBE||"build/engine_probe.exe",j.c.map(String),{stdio:["pipe","pipe","ignore"]});let o="";
  p.stdout.on("data",d=>o+=d);p.on("close",s=>s?no(Error("probe "+s)):ok(o.trim().split(/\r?\n/).map(l=>l.split("\t")[0])));p.stdin.end(j.test.map(t=>t[0]).concat(wild).join("\n")+"\n")});
(async()=>{
  const done=[];for(let i=0;i<jobs.length;i+=4)done.push(...await Promise.all(jobs.slice(i,i+4).map(run)));
  let base,words;const bad=[];
  jobs.forEach((j,i)=>{const a=done[i];let fixed=0,wrong=0;j.test.forEach(([q,t],k)=>{if(a[k]===t)fixed++;else if(a[k]!==q)wrong++});
    const others=a.slice(j.test.length).join(" ");
    if(!j.c.some(Boolean)){base={fixed,wrong};words??=others}
    console.log(j.name.padEnd(21),j.label.padEnd(12),`fixed ${fixed} (${(100*(fixed/base.fixed-1)).toFixed(1)}%)  wrong ${wrong}`);
    assert.equal(others,words,"Learning changed how real-world words are treated");
    if(fixed<base.fixed*.99||wrong>base.wrong+4)bad.push(j.name+" "+j.label);
  });
  assert.equal(bad.length,0,"Learning made things worse: "+bad.join(", "));
  console.log("Learning gates passed. Names and jargon treated identically in every case:",wild.length);
})().catch(e=>{console.error(e.message);process.exit(1)});
