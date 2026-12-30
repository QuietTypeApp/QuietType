"use strict";
// Reads one language folder (docs/Languages.md) into the lists engine.js packs. Every mistake is reported with its
// file and line, because these folders are written by hand.
const fs=require("node:fs"),path=require("node:path"),zlib=require("node:zlib");

const RULES={"english-words":1,"split":2,"sound":4,"lone-i":8,"dropped-g":16,"real-words":32}; // core/qtpk.h

module.exports=function read(folder) {
    const fail=(file,line,why)=>{ console.error(`${path.join(folder,file)}${line ? ", line "+line : ""}: ${why}`); process.exit(1); };
    const text=name=>{
        const plain=path.join(folder,name);
        if (fs.existsSync(plain)) return fs.readFileSync(plain,"utf8").replace(/^\ufeff/,"").normalize("NFC");
        return fs.existsSync(plain+".gz") ? zlib.gunzipSync(fs.readFileSync(plain+".gz")).toString() : "";
    };
    // Rows of tab-separated columns. Empty lines and lines starting with # are skipped.
    const rows=(name,least)=>text(name).split(/\r?\n/).map((l,i)=>[l.trim(),i+1]).filter(([l])=>l && !l.startsWith("#")).map(([l,i])=>{
        const cells=l.split(/\t+/).map(c=>c.trim());
        if (cells.length<least) fail(name,i,`needs ${least} columns with a tab between them, has "${l}"`);
        return {cells,line:i};
    });

    const about={};
    for (const {cells:[l],line} of rows("language.txt",1)) {
        const at=l.indexOf("="),key=l.slice(0,at).trim();
        if (at<0 || !["name","code","letters","rules"].includes(key)) fail("language.txt",line,`expected name, code, letters or rules, then "=": "${l}"`);
        about[key]=l.slice(at+1).trim();
    }
    if (!/^[a-z]{2,3}(-[A-Z][a-z]{3})?$/.test(about.code||"") || about.code.length>7) fail("language.txt",0,'code must look like "en", or "uz-Latn" for one alphabet of a language');
    let rules=0;
    for (const r of (about.rules||"").split(/\s+/).filter(Boolean)) {
        if (!RULES[r]) fail("language.txt",0,`unknown rule "${r}". There are: ${Object.keys(RULES).join(", ")}`);
        rules|=RULES[r];
    }

    // "č", or with details "ł=l" (typed as l) and "ı:I" (its capital is I).
    const letters=[],code=new Map(),capital=new Map();
    for (const item of (about.letters||"").split(/[\s,]+/).filter(Boolean)) {
        const m=/^(.)(?::(.))?(?:=([a-z]))?$/u.exec(item);
        if (!m || m[1].length!==1) fail("language.txt",0,`cannot read the letter "${item}"`);
        const small=m[1],big=m[2]||(small.toUpperCase().length===1 && small.toUpperCase()!==small ? small.toUpperCase() : "");
        if (/[a-z]/.test(small) && !(small==="i" && m[2])) fail("language.txt",0,`"${small}" is already a letter. List only what a to z lacks`);
        if (small!==small.toLowerCase()) fail("language.txt",0,`write "${small}" as a small letter`);
        const base=small.normalize("NFD")[0];
        letters.push({small,big,like:m[3]||(/[a-z]/.test(base) && base!==small ? base : "")});
    }
    letters.sort((a,b)=>(a.small==="i")-(b.small==="i"));
    if (letters.length>96) fail("language.txt",0,"more than 96 letters");
    for (const c of "abcdefghijklmnopqrstuvwxyz") { code.set(c,c.charCodeAt(0)); capital.set(c.toUpperCase(),c.charCodeAt(0)); }
    letters.forEach((l,i)=>{
        if (l.small==="i") { capital.delete("I"); capital.set(l.big,105); return; }
        if (code.has(l.small)) fail("language.txt",0,`"${l.small}" is listed twice`);
        code.set(l.small,0x80+i);
    });
    letters.forEach((l,i)=>{ if (l.small!=="i" && l.big) capital.set(l.big,0x80+i); });

    // A word as the program stores it: one byte per letter. Null when it has anything else in it.
    const word=(w,least=1)=>{
        const cs=[...w];
        return cs.length>=least && cs.length<=32 && cs.every(c=>code.has(c)) ? String.fromCharCode(...cs.map(c=>code.get(c))) : null;
    };
    // A correction may also have spaces, apostrophes and capitals.
    const phrase=s=>{
        let out="";
        for (const c of s) {
            if (code.has(c)) out+=String.fromCharCode(code.get(c));
            else if (c===" " || c==="'") out+=c;
            else if (!capital.has(c)) return null;
            else if (capital.get(c)<0x80 && /[A-Z]/.test(c)) out+=c;
            else out+="\x01"+String.fromCharCode(capital.get(c));
        }
        return out && out.length<=32 ? out : null;
    };
    const skipped=[];
    // "word<tab>count". The count may be left out.
    const counted=name=>{
        const found=new Map();
        for (const {cells:[w,n],line} of rows(name,1)) {
            const k=word(w);
            if (n!==undefined && !/^\d+$/.test(n)) fail(name,line,`"${n}" is not a count`);
            if (k===null) skipped.push(w); else found.set(k,(found.get(k)||0)+(+n||0));
        }
        return found;
    };
    const pairs=(name,least=2)=>rows(name,2).map(({cells:[a,b],line})=>{
        const from=word(a,least),to=phrase(b);
        if (!from) fail(name,line,`"${a}" is not one word in this language's letters`);
        if (!to) fail(name,line,`"${b}" has characters this language does not list, or is too long`);
        return [from,to];
    });
    return {about,rules,letters,word,phrase,text,rows,counted,pairs,fail,skipped};
};
