"use strict";
// Build-time only. Each block contains sorted NUL-terminated words and a
// nonzero byte (1 = protect only, 2..11 = candidate weight plus one).
const fs = require("node:fs"), assert = require("node:assert/strict");
const valid = new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n"));
const {weights,observed}=require("./weights")(valid);
const words=[...new Set([...valid,...observed])].sort();
assert.equal(words.length,427684);
const blocks=[],offsets=[];
let block="",size=0;
for(const w of words) {
    assert(/^[a-z]{1,32}$/.test(w));
    if(size+w.length+2>=2048){ blocks.push(block); block=""; size=0; }
    offsets.push(blocks.length*2048+size);
    block+="\\"+((weights.get(w)||0)+1).toString(8).padStart(3,"0")+w+"\\000";
    size+=w.length+2;
}
blocks.push(block);
const lines=[];
for(let i=0;i<offsets.length;i+=32) lines.push(offsets.slice(i,i+32).join(","));
const notice=["packs/en/wordfreq/NOTICE.md","packs/en/MIT.txt","packs/en/CC0.txt"].map(f=>fs.readFileSync(f,"utf8")).join("\n");
const out=process.argv[2];
fs.writeFileSync(out+"/dictionary.inc",'static const char blocks[][2048]={\n"'+blocks.join('",\n"')+'"\n};\nstatic const unsigned offsets[]={\n'+lines.join(",\n")+"\n};\n");
fs.writeFileSync(out+"/QuietType-DATA-NOTICES.txt","QuietType English index. Filtered, merged and quantized wordfreq data under CC BY-SA 4.0.\n"+notice);
