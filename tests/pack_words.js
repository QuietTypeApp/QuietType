"use strict";
// What a pack's [words] do for typos of those words, and what they cost everyone else. Synthetic data only.
const fs=require("node:fs"),cp=require("node:child_process"),assert=require("node:assert/strict");
const special=`kubectl kubernetes terraform ansible grafana prometheus elasticsearch postgres mongodb redis nginx kafka webpack typescript javascript
eslint pytest numpy pandas pytorch tensorflow jenkins gitlab bitbucket dockerfile localhost middleware namespace serverless microservice
stent statin metformin ibuprofen paracetamol amoxicillin warfarin heparin insulin lisinopril atorvastatin omeprazole sertraline prednisone
tachycardia bradycardia arrhythmia hypertension hypotension angioplasty catheter biopsy oncology cardiology nephrology hematology
thrombosis embolism ischemia sepsis dyspnea edema stenosis fibrosis cirrhosis hepatitis neuropathy sciatica laparoscopy endoscopy
tort lien escrow affidavit subpoena deposition plaintiff indemnity arbitration estoppel easement probate fiduciary novation
habeas certiorari injunction litigant tortious severability amortization accrual ebitda debenture
zigbee arduino raspberry firmware oscilloscope multimeter solenoid potentiometer capacitor transistor soldering heatsink
figma photoshop blender lightroom kerning serif vectorize rasterize typeface`.split(/\s+/);
const rows=["qwertyuiop","asdfghjkl","zxcvbnm"];
const beside=c=>{const r=rows.find(r=>r.includes(c)),i=r.indexOf(c);return r[i+1]||r[i-1]};
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n"));
const typos=[];
for (const w of special) for (let i=1;i<w.length;++i) {
    const made=[w.slice(0,i)+w.slice(i+1),w.slice(0,i)+w[i]+w.slice(i),w.slice(0,i)+beside(w[i])+w.slice(i+1)];
    if (i+1<w.length) made.push(w.slice(0,i)+w[i+1]+w[i]+w.slice(i+2));
    for (const t of made) if (t!==w && !valid.has(t) && !special.includes(t)) typos.push([["the","with","for",""][typos.length%4],t,w]);
}
const usual=fs.readFileSync("tests/data/context-v1.tsv","utf8").split(/\r?\n/).filter(l=>l && l[0]!=="#").map(l=>l.split("\t"));
const {buckets,observed}=require("../tools/pack/weights")(valid);
const names=[...observed].filter(w=>!valid.has(w)).filter((w,i)=>i%5===0).map(w=>["the",w,w]);
const run=(rows,words,level)=>{
    const env={...process.env};
    if (words) { env.QT_OVERLAY="build/pack_words.qtpack"; fs.writeFileSync(env.QT_OVERLAY,"[words]\n"+words.map(w=>w+(level ? " = "+level : "")).join("\n")+"\n"); }
    const p=cp.spawnSync(process.env.QT_PROBE||"build/engine_probe.exe",{input:rows.map(([a,t])=>(a ? a+"\t" : "")+t).join("\n")+"\n",encoding:"utf8",env,maxBuffer:1<<28});
    assert.equal(p.status,0,p.stderr);
    return {out:p.stdout.trim().split(/\r?\n/).map(l=>l.split("\t")),time:p.stderr.match(/Decision.*/)[0]};
};
const count=(rows,r)=>[0,1,2].map(j=>{let fixed=0,wrong=0;rows.forEach(([,t,w],i)=>{const x=r.out[i][j];if(x!==t)x===w?fixed++:wrong++});return {fixed,wrong}});
const show=(name,rows,r)=>{const c=count(rows,r);console.log(name.padEnd(30),String(rows.length).padStart(6),["strict","balanced","eager"].map((m,j)=>`${m} ${c[j].fixed} fixed ${c[j].wrong} wrong`).join(" | "));return c};
// Rare real words marked as very common: the worst pack someone could write.
const silly=[...buckets].filter(([w,b])=>valid.has(w) && b>=680 && b<790 && w.length>3).map(([w])=>w).filter((w,i)=>i%12===0).slice(0,2000);
const none={},results={};
for (const [name,rows] of [["typos of special words",typos],["ordinary typos",usual],["names and jargon",names]]) {
    console.log("--",name);
    none[name]=run(rows); results[name]={off:show("no pack",rows,none[name])};
    for (const [label,words,level] of !process.argv.includes("-v") ? [["pack",special,""]] : [["pack",special,""],["pack, very common",special,"very common"],["2000 silly words, very common",silly,"very common"]]) {
        const r=run(rows,words,level);
        results[name][label]=show(label,rows,r);
        if (process.argv.includes("-v")) console.log("   changed:",rows.map(([a,t,w],i)=>[a,t,w,none[name].out[i][2],r.out[i][2]]).filter(x=>x[3]!==x[4] && x[4]!==x[2]).slice(0,25).map(x=>`${x[0]} ${x[1]}: ${x[3]} -> ${x[4]}`).join(" | "),"\n  ",r.time);
    }
}
{
    const s=results["typos of special words"],o=results["ordinary typos"],n=results["names and jargon"];
    assert([0,1,2].every(j=>s.pack[j].fixed>s.off[j].fixed && o.pack[j].fixed>=o.off[j].fixed-23 && o.pack[j].wrong<=o.off[j].wrong+23 && n.pack[j].wrong<=n.off[j].wrong+10),"A pack's words no longer help, or harm other words");
}
