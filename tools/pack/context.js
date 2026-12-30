"use strict";
// Learns which words follow which from Tatoeba's English sentences:
//   node tools/pack/context.js path/to/eng_sentences.tsv
// Writes packs/en/context/pairs.txt.gz and tests/data/context-v1.tsv. Every 20th sentence is
// kept out of the pairs and only used for the test rows.
const fs=require("node:fs"),zlib=require("node:zlib");
const valid=new Set(zlib.gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const pairs=new Map(),single=new Map(),after=new Map(),seen=new Set(),held=[];let total=0;
const clauses=t=>t.toLowerCase().replace(/’/g,"'").split(/[^a-z' ]+/).map(c=>c.split(" ").map(w=>/^[a-z]+('[a-z]+)?$/.test(w)?w:""));
const plain=t=>t.toLowerCase().replace(/[^a-z]+/g," ").trim();
const rl=require("node:readline").createInterface({input:fs.createReadStream(process.argv[2])});
rl.on("line",l=>{
  const [id,,t]=l.split("\t");if(!t)return;
  if(id%20===0){held.push(t);return}
  seen.add(plain(t));
  for(const c of clauses(t)){let p="";for(const w of c){if(!w){p="";continue}
    total++;single.set(w,(single.get(w)||0)+1);
    if(p){const k=p+" "+w;pairs.set(k,(pairs.get(k)||0)+1);after.set(p,(after.get(p)||0)+1)}p=w}}
});
rl.on("close",()=>{
  // Ratio: how much likelier a word is after this one than anywhere. Never zero:
  // part of the weight always stays with "context says nothing".
  const code=r=>Math.max(1,Math.min(255,Math.round(128+8*Math.log2(r))));
  const rows=new Map();
  for(const [p,n] of after)if(n>=5&&p.length<=32)rows.set(p,[]);
  const trust=n=>.95*n/(n+20);
  for(const [k,c] of pairs){if(c<2)continue;const [p,w]=k.split(" ");if(!rows.has(p)||!valid.has(w))continue;
    const n=after.get(p),t=trust(n);rows.get(p).push(w+" "+code(t*(c/n)/(single.get(w)/total)+1-t))}
  const out=[...rows].sort((a,b)=>a[0]<b[0]?-1:1).map(([p,r])=>[p,code(1-trust(after.get(p))),...r.sort()].join(" "));
  fs.writeFileSync("packs/en/context/pairs.txt.gz",zlib.gzipSync(out.join("\n")+"\n",{level:9}));
  // Test rows: previous word, what was typed, what was meant.
  const at={};["qwertyuiop","asdfghjkl","zxcvbnm"].forEach((r,y)=>[...r].forEach((c,x)=>at[c]=[x+y*.5,y]));
  const abc=[..."abcdefghijklmnopqrstuvwxyz"],near=(a,b)=>a!==b&&Math.hypot(at[a][0]-at[b][0],at[a][1]-at[b][1])<1.3;
  let seed=20261222;const rnd=n=>Math.floor((seed=(Math.imul(seed,1103515245)+12345)>>>0)/2**32*n);
  const slip=(t,k)=>{const j=rnd(t.length);
    if(k===0)return j+1<t.length?t.slice(0,j)+t[j+1]+t[j]+t.slice(j+2):t;
    if(k===1)return t.slice(0,j)+t.slice(j+1);
    if(k===2)return t.slice(0,j)+t[j]+t.slice(j);
    const n=abc.filter(c=>near(c,t[j]));return t.slice(0,j)+n[rnd(n.length)]+t.slice(j+1)};
  const typos=[],clean=new Map();
  for(let i=held.length-1;i>0;i--){const j=rnd(i+1);[held[i],held[j]]=[held[j],held[i]]}
  for(const t of held){if(seen.has(plain(t)))continue;
    const all=[];for(const c of clauses(t)){let p="";for(const w of c){if(w)all.push([p,w]);p=w}}
    for(const [p,w] of all)if(/^[a-z]{3,}$/.test(w)&&!valid.has(w)&&clean.size<3000)clean.set(p+"\t"+w,[p,w,w]);
    const ok=all.filter(x=>/^[a-z]{3,}$/.test(x[1])&&valid.has(x[1]));if(!ok.length||typos.length>=20000)continue;
    const [p,w]=ok[rnd(ok.length)],q=slip(w,typos.length%4);if(q!==w&&q.length>1&&!valid.has(q))typos.push([p,q,w]);}
  fs.writeFileSync("tests/data/context-v1.tsv",[...typos,...clean.values()].map(r=>r.join("\t")).join("\n")+"\n");
  console.log("Words",total,"rows",rows.size,"pairs",out.join(" ").split(" ").length,"typos",typos.length,"clean",clean.size);
});
