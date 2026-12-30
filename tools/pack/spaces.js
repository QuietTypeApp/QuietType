"use strict";
// Writes tests/data/spaces-v1.tsv, the word triples tests/spaces.js puts misplaced spaces into:
//   node tools/pack/spaces.js path/to/eng_sentences.tsv
// Only from the sentences tools/pack/context.js keeps out of the word pairs (every 20th), so the engine never saw them.
const fs=require("node:fs"),zlib=require("node:zlib");
const valid=new Set(zlib.gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const plain=t=>t.toLowerCase().replace(/[^a-z]+/g," ").trim();
const seen=new Set(),held=new Map();
for(const l of fs.readFileSync(process.argv[2],"utf8").split("\n")){
  const [id,,t]=l.split("\t");if(!t)continue;
  if(id%20===0)held.set(plain(t),t);else seen.add(plain(t));
}
const hash=s=>{let h=2166136261;for(const c of s)h=Math.imul(h^c.charCodeAt(0),16777619);return (h^(h>>>15))>>>0};
const rows=new Set();
for(const t of [...held].filter(([p])=>!seen.has(p)).map(x=>x[1]).sort((a,b)=>hash(a)-hash(b)||(a<b?-1:1))){
  if(rows.size===6000)break;
  // One triple of plain words from each sentence, from anywhere in it.
  const w=t.split(" "),at=[];
  for(let i=0;i+2<w.length;++i)if(w.slice(i,i+3).every(x=>/^[a-z]+$/.test(x)&&valid.has(x))&&w[i+1].length>1&&w[i+2].length>1)at.push(i);
  if(at.length){const i=at[hash(t+"!")%at.length];rows.add(w.slice(i,i+3).join("\t"))}
}
fs.writeFileSync("tests/data/spaces-v1.tsv",[...rows].join("\n")+"\n");
console.log(rows.size,"triples from",held.size,"sentences");
