"use strict";
// Learns which word goes with two others from Tatoeba's English sentences:
//   node --max-old-space-size=8000 tools/pack/triples.js path/to/eng_sentences.tsv
// Writes packs/en/context/triples.txt.gz: two words, then every third word with how much likelier it is after
// both than after the second one alone. Every 20th sentence stays out, as in context.js.
const fs=require("node:fs"),zlib=require("node:zlib");
const valid=new Set(zlib.gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const clauses=t=>t.toLowerCase().replace(/’/g,"'").split(/[^a-z' ]+/).map(c=>c.split(" ").map(w=>/^[a-z]+('[a-z]+)?$/.test(w)?w:""));
const plain=t=>t.toLowerCase().replace(/[^a-z]+/g," ").trim();
const most=2**17,ids=new Map(),names=[""],id=w=>{let i=ids.get(w);if(!i){ids.set(w,i=names.length);names.push(w)}return i};
const bump=(m,k)=>m.set(k,(m.get(k)||0)+1);
const pairs=new Map(),starts=new Map(),triples=new Map(),after=new Map(),seen=new Set();
for(const l of fs.readFileSync(process.argv[2],"utf8").split("\n")){
  const [n,,t]=l.split("\t");if(!t||n%20===0)continue;
  const p=plain(t);if(seen.has(p))continue;seen.add(p); // the same sentence twice says nothing new
  for(const c of clauses(t)){let a=0,b=0;for(const w of c){if(!w){a=b=0;continue}const x=id(w);
    if(b){bump(pairs,b*most+x);bump(starts,b)}
    if(a){bump(after,a*most+b);bump(triples,(a*most+b)*most+x)}a=b;b=x}}
}
if(names.length>=most)throw Error("too many words for the keys");
const least=4,rows=new Map();
for(const [k,n] of triples){
  if(n<least)continue;
  const x=k%most,two=(k-x)/most,b=two%most,a=(two-b)/most;if(!valid.has(names[x]))continue;
  const m=after.get(two),trust=.95*m/(m+20),r=trust*(n/m)/(pairs.get(b*most+x)/starts.get(b))+1-trust;
  if(r<2)continue; // hardly more than the pair says already
  const key=names[a]+" "+names[b];if(!rows.has(key))rows.set(key,[]);
  rows.get(key).push(names[x]+" "+Math.min(255,Math.round(128+8*Math.log2(r))));
}
const out=[...rows].sort((a,b)=>a[0]<b[0]?-1:1).map(([p,r])=>[p,...r.sort()].join(" "));
fs.writeFileSync("packs/en/context/triples.txt.gz",zlib.gzipSync(out.join("\n")+"\n",{level:9}));
console.log("Pairs of words",out.length,"groups of three",[...rows.values()].reduce((n,r)=>n+r.length,0));
