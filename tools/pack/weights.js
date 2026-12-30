"use strict";
const fs = require("node:fs");
const assert = require("node:assert/strict");
const path = "packs/en/wordfreq/";
const bytes = fs.readFileSync(path+"large_en.msgpack.gz");
assert(fs.readFileSync(path+"NOTICE.md","utf8").includes("SUBTLEX"));
assert.equal(require("node:crypto").createHash("sha256").update(bytes).digest("hex"),
    "dffae8066b78dce0a6667cf5f58e567054f902674667090a7ac8a8a44628b05c");

// Reader restricted to the pinned cB v1 MessagePack array of frequency buckets.
module.exports = function weights(valid) {
    const data = require("node:zlib").gunzipSync(bytes);
    const header = Buffer.from("dc032182a6666f726d6174a26342a776657273696f6e01","hex");
    assert(data.subarray(0,header.length).equals(header));
    let pos=header.length;
    function length(base,limit,wide) {
        const tag=data[pos++];
        if (tag>=base && tag<limit) return tag-base;
        if (tag===wide) { pos+=2; return data.readUInt16BE(pos-2); }
        if (tag===0xd9 && base===0xa0) return data[pos++];
        throw Error("Unexpected frequency encoding");
    }
    const result = new Map(), observed = new Set(), buckets = new Map();
    for (let bucket=0;bucket<800;++bucket) {
        const n=length(0x90,0xa0,0xdc);
        for (let i=0;i<n;++i) {
            const size=length(0xa0,0xc0,0xda);
            const word=data.toString("utf8",pos,pos+size);
            pos+=size;
            // One point per doubling. Reference scale 10^12 matches the
            // order of magnitude of the earlier research corpus.
            const score=Math.floor((1200-bucket)*Math.LOG2E*Math.LN10/100)-17;
            if (/^[a-z]{1,32}$/.test(word)) buckets.set(word,bucket);
            if (/^[a-z]{5,32}$/.test(word)) observed.add(word);
            if (result.size<40000 && word.length>=4 && valid.has(word))
                result.set(word,Math.max(1,Math.min(10,score)));
        }
    }
    assert.equal(result.size,40000);
    return {weights:result,observed,buckets};
};
