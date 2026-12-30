"use strict";
// Refreshes packs/en/codespell/pairs.tsv from a downloaded codespell dictionary.txt:
//   node tools/pack/codespell.js path/to/dictionary.txt
// Run after verify.ps1: it asks build/engine_probe.exe, built WITHOUT these pairs, what is fixed already.
const fs=require("node:fs"),cp=require("node:child_process");
const valid=new Set(require("node:zlib").gunzipSync(fs.readFileSync("packs/en/words.txt.gz")).toString().split("\n").filter(Boolean));
const {buckets}=require("./weights")(valid),f=w=>buckets.has(w)?10**(-buckets.get(w)/100):0;
const reviewed=new Set(fs.readFileSync("packs/en/reviewed.tsv","utf8").trim().split("\n").map(l=>l.split("\t")[0]));
// Seen often in real text, so each of these was picked by hand. Everything else seen that often is left out.
const picked=new Set(`eachother afterall inthe tbe hsa hsi dosent havnt seperated onthe tothe ontop everythings andthe yhe followin tge othe chek pitty likey groth
tham brite absolut aske evey opps halp dimond secord smal afe complet coul raed litte burried withthe mouvement excell hve indispensible lke outloud confortable
lieing assing chater everythin increas larg promis choos desig facist flem bilt emmit dosnt collum greif probleme thn becuz afte reallllly realllly coud secur bothe
fuschia soliders doman lightyears nwe northen callendar rady tje chosing forsee fromthe teached unforgiveable bacup familes vally confort expres appart comitted migh
appar commisioner saphire agre andriod faught tunnell accesories descriptio slight airbourne cheeta whn delet governer poin ammendment beauti chanels constand underated
beginnin measureable misson perfer receiv hiden nothern perfor attatched coment pannel togheter accordin arguements avacado committ destry tution dumbell rasberry
synopsys everage replys sheild baloon govenor handfull syndrom avaible besic hda iland isse preety preven usag valide wizzard brocken diety captian chec beginn theives
becoz canot airborn incidently thid unforgetable wiat aiport annointed possibile conjuction deductable dessicated marshmellow troubador coments gess nedd propably
rechargable achor athists avalible complaing tabacco anway cresent requir discusting influencial absorbtion annonce assasins condem exercices nonesense orderd useage
bargin canbe auxillary chuch churchs devic doesent optio represen nightime publick savy fuction soley arre wiil shoppin`.split(/\s+/));
["followin","everythin","beginnin","accordin","shoppin","slight","descriptio","optio","brite","absolut","synopsys","hda","chanels","aske","fuction"].forEach(w=>picked.delete(w));
const short=new Set("kwno knwo laod lveo mkea amny mnay nkow nkwo inot kown saem sitl thne tpyo twon uesr vrey whle wilh wrod wya yrea hepl hge miht nned ened onw onws opne poit esle erly alog buid buit bult etst exat fatc filw flie frop goup hevy doed dran cahr btye wyas uest usal wiew viwe ypes".split(" "));
// Read by hand and rejected: guesses, product terms, or two likely meanings.
const rejected=new Set("thne whle uplad passs adrea dabue optin fixel eejus lewow marix poing ganes bitap comor globa datee meddo drowt hanel macor exata prool emasc emcas spepc smove ungly vertx arral sigen foppy broge doese stirr thinn thn annyo parstree testof homestate recordproducer wellplate wellplates misue envrion aotomatical".split(" "));
const slang=new Set(fs.readFileSync("packs/en/slang.tsv","utf8").trim().split("\n").map(l=>l.split("\t")[0]));
const abc="abcdefghijklmnopqrstuvwxyz",pos={};
["qwertyuiop","asdfghjkl","zxcvbnm"].forEach((r,y)=>[...r].forEach((c,x)=>pos[c]=[x+y*.5,y]));
const near=(a,b)=>a!==b&&Math.hypot(pos[a][0]-pos[b][0],pos[a][1]-pos[b][1])<1.3;
// True when another word explains the typo about as well as the listed one.
function ambiguous(a,b){
  const s=new Map(),t=(x,k)=>{if(valid.has(x)&&f(x)*k>(s.get(x)||0))s.set(x,f(x)*k)};
  for(let i=0;i<=a.length;i++){
    if(i+1<a.length)t(a.slice(0,i)+a[i+1]+a[i]+a.slice(i+2),1);
    if(i<a.length)t(a.slice(0,i)+a.slice(i+1),a[i]===a[i-1]||a[i]===a[i+1]?1:.15);
    for(const c of abc){t(a.slice(0,i)+c+a.slice(i),c===a[i]||c===a[i-1]?1:.5);if(i<a.length&&near(c,a[i]))t(a.slice(0,i)+c+a.slice(i+1),.4)}}
  const mine=Math.max(s.get(b)||0,f(b)*.05);
  return [...s].some(([w,v])=>w!==b&&v>mine*.35);
}
(async()=>{
  const c=[];
  for(const l of fs.readFileSync(process.argv[2],"utf8").split(/\r?\n/)){
    const [a,b]=l.split("->");
    if(!b||b.includes(",")||b.length>32||!/^[a-z]{3,30}$/.test(a)||valid.has(a)||reviewed.has(a)||rejected.has(a)||slang.has(a))continue;
    if(!b.split(" ").every(w=>w==="a"||valid.has(w)||/^[a-z]+'(s|t|re|ve|ll|d)$/.test(w)))continue;
    if(f(a)>=3e-8?!picked.has(a):a.length<=4&&!short.has(a))continue;
    if(!b.includes(" ")&&!b.includes("'")&&!picked.has(a)&&!short.has(a)&&ambiguous(a,b))continue;
    c.push([a,b]);
  }
  const N=6,k=Math.ceil(c.length/N);
  const out=(await Promise.all(Array.from({length:N},(_,i)=>new Promise((ok,no)=>{
    const p=cp.spawn(process.env.QT_PROBE||"build/engine_probe.exe",{stdio:["pipe","pipe","ignore"]});let o="";
    p.stdout.on("data",d=>o+=d);p.on("close",s=>s?no(Error("probe "+s)):ok(o.trim().split(/\r?\n/).map(l=>l.split("\t")[0])));
    p.stdin.end(c.slice(i*k,i*k+k).map(x=>x[0]).join("\n")+"\n")})))).flat();
  // Where the engine confidently picks another word, the pair is not clear enough.
  const keep=c.filter((x,i)=>out[i]===x[0]).sort((x,y)=>x[0]<y[0]?-1:1);
  fs.writeFileSync("packs/en/codespell/pairs.tsv",keep.map(x=>x.join("\t")).join("\n")+"\n");
  console.log("Candidates",c.length,"kept",keep.length);
})();
