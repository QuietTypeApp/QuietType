"use strict";
// Build-time only. Packs one language folder into one .qtpk, for English and every other language alike:
//   node tools/pack/engine.js <output folder> [language folder, packs/en when left out]
// What goes in the folder: docs/Languages.md. What comes out, all read-only and without pointers:
//   1. Front-coded dictionary (block size 16)
//   2. 16-bit bucketed prefix-split word pairs
//   3. Front-coded reviewed/slang table
//   4. Curated confusables, sound index, short forms and letters
//
// Leading dictionary byte: low 7 bits 1 = no frequency, 2..116 = 7 centibel steps.
// High bit (128) = dictionary word, which is never changed.
const fs=require("node:fs"), assert=require("node:assert/strict"), path=require("node:path");
const folder=process.argv[3]||"packs/en";
const L=require("./folder")(folder);
const listed=L.counted("words.txt"),seen=L.counted("seen.txt");
const valid=new Set(listed.keys());
if (!valid.size) L.fail("words.txt",0,"no words found");
let buckets=new Map(); // hundredths of a power of ten below "every word", so 100 is ten times rarer
if (fs.existsSync(path.join(folder,"wordfreq"))) ({buckets}=require("./weights")(valid));
else {
    const all=new Map([...listed,...seen].filter(x=>x[1]>0));
    let total=0;
    for (const n of all.values()) total+=n;
    for (const [w,n] of all) buckets.set(w,Math.max(0,Math.min(799,Math.round(-100*Math.log10(n/total)))));
}
const only=L.about.code==="en" ? ["a","i"] : []; // the word list leaves out English words of one letter
for (const w of only) valid.add(w);
// Drop unseen 2-5 letter Scrabble/archaic ghosts ("whae", "holp", "haed", "somy", "teld")
// from blocking obvious typos of everyday words. Only where the list says how common words are.
const isReal=w=>valid.has(w) && (buckets.has(w) || w.length>5 || !buckets.size);
const words=[...new Set([...[...valid].filter(isReal),...buckets.keys()])].sort();

// 1. Front-coded dictionary (16 words per block).
// Word 0 in each block: [code:1][len:1][ascii bytes]
// Word 1..15: [code:1][packed=(min(p,15)<<4)|min(s,15)][opt p if >=15][opt s if >=15][suffix bytes]
const DICT_BLOCK=16;
const dictBytes=[];
const dictBlocks=[];
let prevWord="";
for (let i=0;i<words.length;++i) {
    const w=words[i];
    const code=(buckets.has(w) ? 2+Math.floor((799-buckets.get(w))/7) : 1)|(isReal(w) ? 128 : 0);
    if (i%DICT_BLOCK===0) {
        dictBlocks.push(dictBytes.length);
        dictBytes.push(code,w.length);
        for (let j=0;j<w.length;++j) dictBytes.push(w.charCodeAt(j));
    } else {
        let p=0;
        while (p<prevWord.length && p<w.length && prevWord.charCodeAt(p)===w.charCodeAt(p)) ++p;
        const s=w.length-p;
        const p4=p>=15 ? 15 : p, s4=s>=15 ? 15 : s;
        dictBytes.push(code,(p4<<4)|s4);
        if (p>=15) dictBytes.push(p);
        if (s>=15) dictBytes.push(s);
        for (let j=p;j<w.length;++j) dictBytes.push(w.charCodeAt(j));
    }
    prevWord=w;
}
dictBlocks.push(dictBytes.length);

// 2. Hand-reviewed misspellings, longer lists of them, and chat slang (tagged kind=1).
const known=w=>valid.has(w) || w==="I" || w.includes("'") || /[A-Z\x01]/.test(w);
const typos=new Set(),all=[];
const take=(name,kind,least,strict)=>{
    for (const [typo,fixed] of L.pairs(name,least)) {
        const show=JSON.stringify([...typo].map(c=>c<"\x80" ? c : L.letters[c.charCodeAt(0)-0x80].small).join(""));
        if (typos.has(typo)) L.fail(name,0,show+" is there twice");
        if (valid.has(typo) && !kind) {
            if (strict) L.fail(name,0,show+" is a real word");
            console.log("Reviewed over the word list:",show); // human decision wins
        }
        if (!kind && !fixed.split(" ").every(known)) L.fail(name,0,"the correction of "+show+" is not in words.txt");
        typos.add(typo);
        all.push([typo,fixed,kind]);
    }
};
take("reviewed.tsv",0,2,false);
take("accents.tsv",0,2,true);
take("codespell/pairs.tsv",0,3,true);
take("slang.tsv",1,1,false);
all.sort((a,b)=>a[0]<b[0]?-1:1);

// Flat front-coded reviewed/slang table (block size 16, zero 64-bit pointers, zero PE relocs).
// Word 0 in block: [(kind<<7)|typoLen][typo bytes][fixedLen][fixed bytes]
// Word 1..15:      [(kind<<7)|prefixLen][suffixLen][suffix bytes][fixedLen][fixed bytes]
const REV_BLOCK=16;
const revBytes=[];
const revBlocks=[];
let prevTypo="";
for (let i=0;i<all.length;++i) {
    const [typo,fixed,kind]=all[i];
    if (i%REV_BLOCK===0) {
        revBlocks.push(revBytes.length);
        revBytes.push((kind<<7)|typo.length);
        for (let j=0;j<typo.length;++j) revBytes.push(typo.charCodeAt(j));
    } else {
        let p=0;
        while (p<prevTypo.length && p<typo.length && prevTypo.charCodeAt(p)===typo.charCodeAt(p)) ++p;
        const s=typo.length-p;
        revBytes.push((kind<<7)|p,s);
        for (let j=p;j<typo.length;++j) revBytes.push(typo.charCodeAt(j));
    }
    revBytes.push(fixed.length);
    for (let j=0;j<fixed.length;++j) revBytes.push(fixed.charCodeAt(j));
    prevTypo=typo;
}
revBlocks.push(revBytes.length);

// 3. 16-bit bucketed prefix-split word pairs (491k bigrams -> 1.74 MB, L1-cache lookup).
const key=t=>{let h=0x811c9dc5;for(let i=0;i<t.length;++i)h=Math.imul(h^t.charCodeAt(i),0x01000193)>>>0;h^=h>>>15;h=Math.imul(h,0x85ebca6b)>>>0;return (h^(h>>>13))>>>0};
const follow=new Map();
const code=r=>Math.max(1,Math.min(255,Math.round(128+8*Math.log2(r)))); // how many times likelier after this word
const add=(k,v)=>follow.set(k,Math.max(follow.get(k)||0,v));
// Already counted into ratios by tools/pack/context.js.
for (const row of L.text("context/pairs.txt").split("\n").filter(Boolean)) {
    const [first,rest,...next]=row.split(" ");
    add(key(first+" "),+rest);
    for (let i=0;i<next.length;i+=2) add(key(first+" "+next[i]),+next[i+1]);
}
// Groups of three share the table: how many times likelier than the pair alone says. Counted by tools/pack/triples.js.
for (const row of L.text("context/triples.txt").split("\n").filter(Boolean)) {
    const [first,second,...next]=row.split(" ");
    for (let i=0;i<next.length;i+=2) add(key(first+" "+second+" "+next[i]),+next[i+1]);
}
// "first<tab>second<tab>count": how often two words stood next to each other.
{
    const after=new Map();
    let total=0;
    for (const n of listed.values()) total+=n;
    for (const {cells:[a,b,n],line} of L.rows("pairs.txt",3)) {
        const first=L.word(a),second=L.word(b);
        if (!first || !second || !/^\d+$/.test(n)) L.fail("pairs.txt",line,"needs two words and a count");
        if (!after.has(first)) after.set(first,[]);
        after.get(first).push([second,+n]);
    }
    for (const [first,next] of after) {
        const n=next.reduce((sum,x)=>sum+x[1],0),trust=.95*n/(n+20);
        if (n<5) continue;
        add(key(first+" "),code(1-trust));
        for (const [second,c] of next) if (c>1 && listed.get(second)) add(key(first+" "+second),code(trust*(c/n)/(listed.get(second)/total)+1-trust));
    }
}
const keys=[...follow.keys()].sort((a,b)=>a-b);
const followHead=new Array(keys.length ? 65537 : 0).fill(0);
const followLow=new Array(keys.length);
const followRatios=new Array(keys.length);
for (let i=0;i<keys.length;++i) {
    const k=keys[i];
    followHead[(k>>>16)+1]++;
    followLow[i]=k&0xffff;
    followRatios[i]=follow.get(k);
}
if (keys.length) {
    for (let i=1;i<=65536;++i) followHead[i]+=followHead[i-1];
    assert.equal(followHead[65536],keys.length);
}
console.log("Word pairs",keys.length);

// 4. Real-word confusion pairs (only swapped when surrounding context overwhelmingly agrees).
const confusables=L.pairs("confusables.tsv");
const contractionFreq={"they're":270,"you're":250,"it's":210,"let's":350}; // approximate Zipf*100 buckets
const confRows=[];
for (const [typed,alt] of confusables) {
    if (!valid.has(typed) || !(valid.has(alt) || contractionFreq[alt])) L.fail("confusables.tsv",0,`both words of "${typed}" and "${alt}" must be in words.txt`);
    const b=buckets.has(alt) ? buckets.get(alt) : contractionFreq[alt];
    const code=b!==undefined ? 2+Math.floor((799-b)/7) : 1;
    confRows.push([typed,alt,Math.max(2,Math.min(127,code))]);
}
// "typed, meant, after or before, words": certain only beside one of those words. 0 = after, 1 = before.
for (const {cells:[a,b,side,beside],line} of L.rows("neighbours.tsv",4)) {
    const typed=L.word(a),fixed=L.phrase(b);
    if (!typed || !fixed || !["after","before"].includes(side)) L.fail("neighbours.tsv",line,"needs typed, meant, after or before, and the words");
    for (const w of beside.split(" ").filter(Boolean)) {
        const other=L.phrase(w);
        if (!other || (other+fixed).length>29) L.fail("neighbours.tsv",line,`"${w}" has characters this language does not list, or is too long`);
        confRows.push([typed,other+" "+fixed,side==="before" ? 1 : 0]);
    }
}
confRows.sort((a,b)=>a[0]<b[0]?-1:a[0]>b[0]?1:a[1]<b[1]?-1:1);

// 5. Phonetic skeleton matching core/phonetic.h identically (for common real dictionary words).
function phoneticKey(w) {
    const n=w.length;
    if (n<2) return "";
    const isVowel=c=>c==="a"||c==="e"||c==="i"||c==="o"||c==="u"||c==="y";
    const front=c=>c==="e"||c==="i"||c==="y";
    let out="";
    const emit=c=>{ if (out.length<15 && (!out.length || out[out.length-1]!==c)) out+=c; };
    let i=0;
    if (w.startsWith("kn")||w.startsWith("gn")||w.startsWith("pn")) { emit("N"); i=2; }
    else if (w.startsWith("wr")||w.startsWith("rh")) { emit("R"); i=2; }
    else if (w.startsWith("ps")) { emit("S"); i=2; }
    else if (w.startsWith("pt")) { emit("T"); i=2; }
    else if (w.startsWith("wh")) { emit("W"); i=2; }
    else if (w[0]==="x") { emit("S"); i=1; }
    while (i<n && out.length<15) {
        const c=w[i], next=i+1<n ? w[i+1] : "", prev=i>0 ? w[i-1] : "";
        if (i+5<=n && c==="s" && next==="s" && w[i+2]==="i" && w[i+3]==="o" && w[i+4]==="n") { emit("X"); emit("N"); i+=5; continue; }
        if (i+4<=n && (c==="t"||c==="s"||c==="c") && next==="i" && (w[i+2]==="o"||w[i+2]==="a") && w[i+3]==="n") { emit("X"); emit("N"); i+=4; continue; }
        if (i+4<=n && c==="s" && next==="h" && w[i+2]==="u" && w[i+3]==="n") { emit("X"); emit("N"); i+=4; continue; }
        if (i+4<=n && c==="c" && next==="e" && w[i+2]==="a" && w[i+3]==="n") { emit("X"); emit("N"); i+=4; continue; }
        if (i+5<=n && (c==="t"||c==="c") && next==="i" && w[i+2]==="o" && w[i+3]==="u" && w[i+4]==="s") { emit("X"); emit("S"); i+=5; continue; }
        if (i+4<=n && c==="s" && next==="h" && w[i+2]==="u" && w[i+3]==="s") { emit("X"); emit("S"); i+=4; continue; }
        if (i+4<=n && (c==="o"||c==="a") && next==="u" && w[i+2]==="g" && w[i+3]==="h") {
            if (prev==="n"||prev==="t"||prev==="r"||prev==="c"||prev==="l") emit("F");
            i+=4; continue;
        }
        if (i+3<=n && c==="t" && next==="c" && w[i+2]==="h") { emit("X"); i+=3; continue; }
        if (i+3<=n && c==="s" && next==="c" && front(w[i+2])) { emit("S"); i+=2; continue; }
        if (i+3<=n && c==="d" && next==="g" && front(w[i+2])) { emit("J"); i+=2; continue; }
        if (i+2<=n && c==="p" && next==="h") { emit("F"); i+=2; continue; }
        if (i+2<=n && c==="s" && next==="h") { emit("X"); i+=2; continue; }
        if (i+2<=n && c==="t" && next==="h") { emit("0"); i+=2; continue; }
        if (i+2<=n && c==="c" && next==="h") { emit("X"); i+=2; continue; }
        if (i+2<=n && c==="c" && next==="k") { emit("K"); i+=2; continue; }
        if (i+2<=n && c==="q" && next==="u") { emit("K"); emit("W"); i+=2; continue; }
        if (i+2<=n && c==="g" && next==="h") { if (i===0) emit("G"); i+=2; continue; }
        if (i+2<=n && c==="m" && next==="b" && i+2===n) { emit("M"); i+=2; continue; }
        if (isVowel(c)) { if (i===0) emit(c==="y" ? "Y" : "A"); ++i; continue; }
        switch (c) {
            case "b": emit("B"); break;
            case "c": emit(front(next) ? "S" : "K"); break;
            case "d": emit("D"); break;
            case "f": emit("F"); break;
            case "g": emit(front(next) ? "J" : "G"); break;
            case "h": if (i===0 || (isVowel(next) && !isVowel(prev))) emit("H"); break;
            case "j": emit("J"); break;
            case "k": emit("K"); break;
            case "l": emit("L"); break;
            case "m": emit("M"); break;
            case "n": emit("N"); break;
            case "p": emit("P"); break;
            case "q": emit("K"); break;
            case "r": emit("R"); break;
            case "s": emit("S"); break;
            case "t": emit("T"); break;
            case "v": emit("V"); break;
            case "w": if (isVowel(next)) emit("W"); break;
            case "x": emit("K"); emit("S"); break;
            case "z": emit("S"); break;
        }
        ++i;
    }
    return out;
}
const phoneticRows=[];
for (let idx=0;L.rules&4 && idx<words.length;++idx) {
    const w=words[idx];
    if (!valid.has(w) || w.length<4 || !buckets.has(w) || buckets.get(w)>560) continue;
    const pk=phoneticKey(w);
    if (pk.length<3) continue;
    phoneticRows.push([key(pk),idx]);
}
phoneticRows.sort((a,b)=>a[0]-b[0]||a[1]-b[1]);

// Assemble binary .qtpk file (v1, little-endian, 4-byte section alignment, FNV-1a 64-bit payload hash).
const align4=n=>(n+3)&~3;
const chunks=[];
let cursor=128; // sizeof(QtpkHeader)
function pushSection(buf,align=4) {
    if (!buf.length) return 0;
    const pad=align>1 ? ((align-(cursor%align))%align) : 0;
    if (pad) { chunks.push(Buffer.alloc(pad)); cursor+=pad; }
    const off=cursor;
    chunks.push(buf);
    cursor+=buf.length;
    return off;
}
const u32Buf=arr=>{ const b=Buffer.allocUnsafe(arr.length*4); for (let i=0;i<arr.length;++i) b.writeUInt32LE(arr[i]>>>0,i*4); return b; };
const u16Buf=arr=>{ const b=Buffer.allocUnsafe(arr.length*2); for (let i=0;i<arr.length;++i) b.writeUInt16LE(arr[i]&0xffff,i*2); return b; };

const dictDataBuf=Buffer.from(dictBytes);
const dictBlocksBuf=u32Buf(dictBlocks);
const revDataBuf=Buffer.from(revBytes);
const revBlocksBuf=u32Buf(revBlocks);
const followHeadBuf=u32Buf(followHead);
const followLowBuf=u16Buf(followLow);
const followRatioBuf=Buffer.from(followRatios);
const confBuf=Buffer.alloc(confRows.length*64);
for (let i=0;i<confRows.length;++i) {
    const [typed,alt,freq]=confRows[i];
    assert(typed.length<32 && alt.length<31);
    confBuf.write(typed,i*64,"latin1");
    confBuf.write(alt,i*64+32,"latin1");
    confBuf[i*64+63]=freq;
}
const phonBuf=Buffer.allocUnsafe(phoneticRows.length*8);
for (let i=0;i<phoneticRows.length;++i) {
    phonBuf.writeUInt32LE(phoneticRows[i][0]>>>0,i*8);
    phonBuf.writeUInt32LE(phoneticRows[i][1]>>>0,i*8+4);
}

const dictDataOff=pushSection(dictDataBuf,1);
const dictBlocksOff=pushSection(dictBlocksBuf,4);
const revDataOff=pushSection(revDataBuf,1);
const revBlocksOff=pushSection(revBlocksBuf,4);
const followHeadOff=pushSection(followHeadBuf,4);
const followLowOff=pushSection(followLowBuf,2);
const followRatioOff=pushSection(followRatioBuf,1);
const confOff=pushSection(confBuf,4);
const phoneticOff=pushSection(phonBuf,4);
// Short forms whose full stop does not end a sentence.
const shortForms=L.rows("short-forms.txt",1).map(({cells:[w],line})=>{
    const k=L.word(w,2);
    if (!k || k.length>7) L.fail("short-forms.txt",line,`"${w}" must be 2 to 7 letters, without the full stop`);
    return k;
});
const shortFormsOff=shortForms.length ? pushSection(Buffer.from(shortForms.join("\0")+"\0\0","latin1"),1) : 0;
// Letters besides a-z: small, capital, the plain letter it resembles.
const letterBuf=Buffer.alloc(L.letters.length*8);
L.letters.forEach((l,i)=>{
    letterBuf.writeUInt16LE(l.small.charCodeAt(0),i*8);
    letterBuf.writeUInt16LE(l.big ? l.big.charCodeAt(0) : 0,i*8+2);
    letterBuf[i*8+4]=l.like ? l.like.charCodeAt(0) : 0;
});
const letterOff=pushSection(letterBuf,4);
const totalSize=cursor;

const payload=Buffer.concat(chunks);
assert.equal(payload.length,totalSize-128);
let hash=0xcbf29ce484222325n;
const prime=0x100000001b3n, mask64=0xffffffffffffffffn;
for (let i=0;i<payload.length;++i) hash=((hash^BigInt(payload[i]))*prime)&mask64;

const hdr=Buffer.alloc(128);
hdr.write("QTPK",0,"ascii");
hdr.writeUInt32LE(3,4); // version
hdr.write(L.about.code,8,"ascii");
hdr.writeUInt32LE(L.rules,16);
hdr.writeUInt32LE(totalSize,20);
hdr.writeUInt32LE(words.length,24);
hdr.writeUInt32LE(DICT_BLOCK,28);
hdr.writeUInt32LE(dictBlocks.length-1,32);
hdr.writeUInt32LE(dictDataOff,36);
hdr.writeUInt32LE(dictDataBuf.length,40);
hdr.writeUInt32LE(dictBlocksOff,44);
hdr.writeUInt32LE(REV_BLOCK,48);
hdr.writeUInt32LE(all.length ? revBlocks.length-1 : 0,52);
hdr.writeUInt32LE(revDataOff,56);
hdr.writeUInt32LE(revDataBuf.length,60);
hdr.writeUInt32LE(revBlocksOff,64);
hdr.writeUInt32LE(keys.length,68);
hdr.writeUInt32LE(followHeadOff,72);
hdr.writeUInt32LE(followLowOff,76);
hdr.writeUInt32LE(followRatioOff,80);
hdr.writeUInt32LE(confRows.length,84);
hdr.writeUInt32LE(confOff,88);
hdr.writeUInt32LE(phoneticRows.length,92);
hdr.writeUInt32LE(phoneticOff,96);
hdr.writeUInt32LE(shortFormsOff,100);
hdr.writeBigUInt64LE(hash,104);
hdr.writeUInt32LE(L.letters.length,112);
hdr.writeUInt32LE(letterOff,116);

const outDir=process.argv[2]||"build";
fs.mkdirSync(outDir,{recursive:true});
const qtpkPath=outDir+"/"+L.about.code+".qtpk";
fs.writeFileSync(qtpkPath,Buffer.concat([hdr,payload]));
console.log("Wrote",qtpkPath,"("+(totalSize/1024/1024).toFixed(2),"MB) words",words.length,"dictKB",(dictBytes.length/1024).toFixed(0),"revKB",(revBytes.length/1024).toFixed(0),"confusables",confRows.length,"phonetic",phoneticRows.length);
if (L.skipped.length) console.log("Left out",L.skipped.length,"entries with other characters, such as",L.skipped.slice(0,5).join(", "));
