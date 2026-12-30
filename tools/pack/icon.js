"use strict";
// Draws the app icons so no binary art is stored: the logo in docs/mark.svg, blue when on and grey when off.
// Its line is a little thicker at small sizes.
const fs=require("node:fs"),out=process.argv[2];
const hex=s=>[parseInt(s.slice(5,7),16),parseInt(s.slice(3,5),16),parseInt(s.slice(1,3),16)];
// The line in a 64 by 64 square: centered typo squiggle smoothing into a calm straight line.
const squiggle=[[10,32]];
for(const [b,c,d] of [[[13,17],[17,17],[20,32]],[[23,47],[27,47],[30,37]],[[31.2,33],[32.5,32],[36,32]]]){
  const p=squiggle.at(-1);
  for(let i=1;i<=24;i++){const t=i/24,u=1-t;squiggle.push([0,1].map(k=>u*u*u*p[k]+3*u*u*t*b[k]+3*u*t*t*c[k]+t*t*t*d[k]))}}
const straight=[[36,32],[54,32]];
function draw(n,on){
  const px=Buffer.alloc(n*n*4),S=4,r=n<=16?3.6:n<=24?3.35:3.15;
  const seg=(x,y,a,b,c,d)=>{const t=Math.max(0,Math.min(1,((x-a)*(c-a)+(y-b)*(d-b))/((c-a)**2+(d-b)**2)));return Math.hypot(x-a-t*(c-a),y-b-t*(d-b))};
  const top=on?hex("#0EA5E9"):[0x84,0x7a,0x74],bot=on?hex("#0369A1"):[0x64,0x5b,0x56];
  const sqCol=on?hex("#BFEDFF"):[216,216,216],sqOp=on?1:.64;
  const lnCol=on?hex("#FFFFFF"):[216,216,216];
  for(let y=0;y<n;y++)for(let x=0;x<n;x++){let bg=0,sb=0,sg=0,sr=0;
    const g=(y+.5)/n,base=[top[0]*(1-g)+bot[0]*g,top[1]*(1-g)+bot[1]*g,top[2]*(1-g)+bot[2]*g];
    for(let i=0;i<S*S;i++){const u=(x+(i%S+.5)/S)/n,v=(y+(Math.floor(i/S)+.5)/S)/n,ux=u*64,vy=v*64;
      const dx=Math.max(0,Math.abs(u-.5)-.266),dy=Math.max(0,Math.abs(v-.5)-.266);
      if(Math.hypot(dx,dy)<=.234)bg++;
      let nearSq=9;for(let k=1;k<squiggle.length;k++)nearSq=Math.min(nearSq,seg(ux,vy,...squiggle[k-1],...squiggle[k]));
      const onSt=ux>=36 && seg(ux,vy,...straight[0],...straight[1])<=r;
      let b=base[0],gr=base[1],re=base[2];
      if(nearSq<=r){b=b*(1-sqOp)+sqCol[0]*sqOp;gr=gr*(1-sqOp)+sqCol[1]*sqOp;re=re*(1-sqOp)+sqCol[2]*sqOp}
      // Match the continuous ink transition in docs/mark.svg across the join.
      if(onSt || (nearSq<=r && ux>25)){
        const t=Math.min(1,Math.max(0,(ux-25)/11));
        b+=(lnCol[0]-b)*t;gr+=(lnCol[1]-gr)*t;re+=(lnCol[2]-re)*t;
      }
      sb+=b;sg+=gr;sr+=re}
    const o=(y*n+x)*4,inv=1/(S*S);
    px[o]=Math.round(sb*inv);px[o+1]=Math.round(sg*inv);px[o+2]=Math.round(sr*inv);px[o+3]=Math.round(255*bg*inv)}
  return px}
function ico(on){const sizes=[16,20,24,32,48,64],parts=sizes.map(n=>{const p=draw(n,on),h=Buffer.alloc(40);
    h.writeUInt32LE(40,0);h.writeInt32LE(n,4);h.writeInt32LE(n*2,8);h.writeUInt16LE(1,12);h.writeUInt16LE(32,14);
    const rows=[];for(let y=n-1;y>=0;y--)rows.push(p.subarray(y*n*4,(y+1)*n*4));
    return Buffer.concat([h,...rows,Buffer.alloc(Math.ceil(n/32)*4*n)])});
  const head=Buffer.alloc(6+16*sizes.length);head.writeUInt16LE(1,2);head.writeUInt16LE(sizes.length,4);let at=head.length;
  parts.forEach((p,i)=>{const o=6+16*i;head[o]=head[o+1]=sizes[i];head.writeUInt16LE(1,o+4);head.writeUInt16LE(32,o+6);head.writeUInt32LE(p.length,o+8);head.writeUInt32LE(at,o+12);at+=p.length});
  return Buffer.concat([head,...parts])}
fs.writeFileSync(out+"/on.ico",ico(true));fs.writeFileSync(out+"/off.ico",ico(false));
const notice=["packs/en/wordfreq/NOTICE.md","packs/en/codespell/NOTICE.md","packs/en/context/NOTICE.md","packs/en/MIT.txt","packs/en/CC0.txt"].map(f=>fs.readFileSync(f,"utf8")).join("\n");
fs.writeFileSync(out+"/Notices.txt",("QuietType - Copyright 2026 QuietType contributors. GPL-3.0-only. No warranty to the extent permitted by law.\nFor corresponding source see the matching release.\n\n"+fs.readFileSync("LICENSE","utf8")+"\nQuietType English word data. Filtered, merged and quantized wordfreq data under CC BY-SA 4.0.\n"+notice).replace(/\r?\n/g,"\r\n"));
