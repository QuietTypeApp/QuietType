"use strict";
// Makes words.txt, seen.txt and accents.tsv for a language without a dictionary, from its source/large_<code>.msgpack.gz.
// Usage: node tools/pack/wordfreq.js <language folder>
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const folder=process.argv[2];
const L=require("./folder")(folder);
const data=require("node:zlib").gunzipSync(fs.readFileSync(path.join(folder,"source",`large_${L.about.code}.msgpack.gz`)));
const header=Buffer.from("82a6666f726d6174a26342a776657273696f6e01","hex"); // {format: "cB", version: 1}
assert(data.subarray(3,23).equals(header),"unknown word count file");
let pos=23;
const length=(base,limit,wide)=>{
    const tag=data[pos++];
    if (tag>=base && tag<limit) return tag-base;
    if (tag===wide) { pos+=2; return data.readUInt16BE(pos-2); }
    if (tag===0xd9 && base===0xa0) return data[pos++];
    throw Error("Unexpected word count encoding");
};
const rarity=new Map(); // hundredths of a power of ten, so 100 is ten times rarer
for (let b=0;b<800 && pos<data.length;++b) for (let n=length(0x90,0xa0,0xdc);n--;) {
    const size=length(0xa0,0xc0,0xda),w=data.toString("utf8",pos,pos+=size);
    if (L.word(w) && (w.length>1 || !/[^aeouy]/.test(w))) rarity.set(w,b);
}
// Written often enough counts as spelled right. "tambien" is left out: it is over ten times rarer than "también",
// so it goes to accents.tsv, to be always fixed. "mas", "esta" and "solo" are words too and stay.
const common=600,gap=105;
const like=new Map(L.letters.map(l=>[l.small,l.like||l.small])),bare=w=>[...w].map(c=>like.get(c)||c).join("");
const accented=new Map();
for (const [w,b] of rarity) if (bare(w)!==w && b<=common) {
    const old=accented.get(bare(w));
    if (!old || b<rarity.get(old)) accented.set(bare(w),w);
}
const slip=(w,b)=>w.length>2 && accented.has(w) && (b??999)-rarity.get(accented.get(w))>=gap;
const typos=new Set(L.rows("reviewed.tsv",2).map(r=>r.cells[0]));
const words=[],seen=[];
for (const [w,b] of rarity) if (!slip(w,b)) (b<=common && !typos.has(w) ? words : seen).push(w+"\t"+Math.round(10**(10-b/100)));
fs.writeFileSync(path.join(folder,"words.txt"),words.join("\n")+"\n");
const accents=[...accented].filter(([w])=>!typos.has(w) && slip(w,rarity.get(w)));
fs.writeFileSync(path.join(folder,"accents.tsv"),accents.map(x=>x.join("\t")).join("\n")+"\n");
fs.writeFileSync(path.join(folder,"seen.txt"),seen.join("\n")+"\n");
console.log("Words",words.length,"seen",seen.length,"lost accents",accents.length);
