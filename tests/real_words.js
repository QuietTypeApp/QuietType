"use strict";
// A slip that makes another real word ("some od the") or leaves two or three letters ("wait fo me"), typed through Session like in the live program.
// The pieces come from sentences the word pairs never saw (tools/pack/spaces.js), and the slips are made up:
// the gates protect against regressions and are not claims about real typing.
const fs=require("node:fs"),cp=require("node:child_process"),assert=require("node:assert/strict");
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const rows=fs.readFileSync("tests/data/spaces-v1.tsv","utf8").trim().split(/\r?\n/).map(l=>l.split("\t"));
const near={q:"wa",w:"qes",e:"wrd",r:"etf",t:"ryg",y:"tuh",u:"yij",i:"uok",o:"ipl",p:"o",a:"qsz",s:"adwx",d:"sfec",f:"dgrv",g:"fhtb",h:"gjyn",j:"hkum",k:"jli",l:"ko",z:"ax",x:"zcs",c:"xvd",v:"cbf",b:"vng",n:"bmh",m:"nj"};
const slips=w=>{const o=new Set();for(let i=0;i<w.length;i++){
  if(i+1<w.length)o.add(w.slice(0,i)+w[i+1]+w[i]+w.slice(i+2));
  o.add(w.slice(0,i)+w.slice(i+1));
  for(const c of near[w[i]]||"")o.add(w.slice(0,i)+c+w.slice(i+1))}
  return [...o].filter(x=>x!==w&&x.length>1).sort()};
const kinds={"real words":x=>valid.has(x),"short words":x=>x.length<4&&!valid.has(x)},cases=[];
for(const [kind,take] of Object.entries(kinds))rows.forEach(([p,a,b],i)=>{const s=slips(a).filter(take);if(s.length)cases.push([[p,s[i*7919%s.length],b].join(" "),[p,a,b].join(" "),kind])});
const right=rows.map(r=>r.join(" "));
const run=cp.spawnSync(process.env.QT_SPACES||"build/spaces_probe.exe",{input:[...cases.map(c=>c[0]),...right].join("\n")+"\n",encoding:"utf8",maxBuffer:1<<28});
assert.equal(run.status,0);
const out=run.stdout.trim().split(/\r?\n/).map(l=>l.split("\t"));
assert.equal(out.length,cases.length+right.length);
const least={"real words":[33,40,47],"short words":[76,77,78]},most={"real words":[.7,.8,.9],"short words":[1.7,1.8,2]};
["strict","balanced","eager"].forEach((name,k)=>{
  for(const kind of Object.keys(kinds)){
    const share=f=>100*cases.filter((c,i)=>c[2]===kind&&f(out[i][k],c)).length/cases.filter(c=>c[2]===kind).length;
    const fixed=share((x,c)=>x===c[1]),wrong=share((x,c)=>x!==c[1]&&x!==c[0]);
    console.log(`${name.padEnd(9)} slips into ${kind.padEnd(11)} ${fixed.toFixed(1)}% fixed, ${wrong.toFixed(1)}% wrong`);
    assert(fixed>=least[kind][k],"Fewer slips fixed: "+kind);
    assert(wrong<=most[kind][k],"More wrong fixes: "+kind)}
  const harmed=right.filter((r,i)=>out[cases.length+i][k]!==r);
  console.log(`${name.padEnd(9)} ${harmed.length} of ${right.length} correct pieces changed`);
  if(process.argv.includes("-v"))for(const h of harmed)console.log("  changed:",h);
  assert(harmed.length<=2,"Correct words were changed")});
console.log("Real-word gates passed");
