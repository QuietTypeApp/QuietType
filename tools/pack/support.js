"use strict";
// Static inputs only. Local builds never publish the private checkout's commit ID.
const fs=require("node:fs"), path=require("node:path"), assert=require("node:assert/strict");
const base58="[1-9A-HJ-NP-Za-km-z]";
const patterns={
  BTC:new RegExp("^(?:[13]"+base58+"{25,34}|bc1[ac-hj-np-z02-9]{11,71})$"),
  ETH:/^0x[0-9a-fA-F]{40}$/,
  SOL:new RegExp("^"+base58+"{32,44}$"),
  XMR:new RegExp("^[48]"+base58+"{94}$"),
  ZEC:/^(?:zs1[ac-hj-np-z02-9]{75}|u1[ac-hj-np-z02-9]{104})$/
};
const routes=[
  ["BTC","Bitcoin"],["ETH","Ethereum",1],["ETH","Base",8453],
  ["ETH","Arbitrum One",42161],["ETH","OP Mainnet",10],
  ["BNB","BNB Smart Chain",56],["SOL","Solana"],["XMR","Monero"],["ZEC","Zcash"]
];
function entries(data){
  assert.deepEqual(Object.keys(data).sort(),["destinations","version"]);
  assert.equal(data.version,1);
  assert(Array.isArray(data.destinations));
  const seen=new Set(),active=[];
  for(const row of data.destinations){
    const {asset,network,address}=row;
    const route=routes.find(([a,n])=>asset===a && network===n);
    assert(route && !seen.has(network),"Unknown or duplicate donation network");
    seen.add(network);
    const expected={asset,network,address};
    if(route[2]) expected.chainId=route[2];
    if(asset==="ZEC") expected.shieldedOnly=true;
    assert.deepEqual(row,expected);
    if(address===null) continue;
    // Syntax guard only. Review the exact address on the receiving wallet before release.
    assert(typeof address==="string" && patterns[asset==="BNB"?"ETH":asset].test(address) &&
      !/^(?:0x0+|1+)$/.test(address),"Invalid receiving address for "+network);
    // A u1 prefix alone does not exclude transparent receivers. Pin only the
    // independently decoded ZIP 316 address (one 43-byte Orchard receiver).
    if(asset==="ZEC" && address.startsWith("u1")){
      const digest=require("node:crypto").createHash("sha256").update(address).digest("hex");
      assert.equal(digest,"06284e8bd29d6fb4fefe0abc860a2aa432ab1872c41fb503ce7fc6ccc8213d8f",
        "Unreviewed Unified Address: verify shielded receivers before changing the pin");
    }
    active.push({label:asset+"  /  "+network+(row.chainId?"  (chain "+row.chainId+")":"")+
      (row.shieldedOnly?"  (shielded only)":""),address});
  }
  return active;
}
function generate(version,revision=""){
  assert(/^\d+\.\d+\.\d+(?:-beta\.[1-9]\d*)?$/.test(version));
  assert(!revision || /^[a-f0-9]{40}$/.test(revision));
  return ['#pragma once','namespace quiet::support {',
    'inline constexpr wchar_t version[]=L"'+version+'";',
    'inline constexpr wchar_t revision[]=L"'+revision+'";',
    '}',''].join("\n");
}
if(require.main===module){
  const dir=process.argv[2];
  const version=fs.readFileSync("windows/app.rc","utf8").match(/VALUE "ProductVersion", "([^"]+)"/)[1];
  let revision="";
  if(process.argv[3]==="--release"){
    const git=(...args)=>require("node:child_process").execFileSync("git",args,{encoding:"utf8"}).trim();
    assert.equal(git("status","--porcelain"),"","Release requires a clean tree");
    assert.equal(git("describe","--tags","--exact-match","HEAD"),"v"+version);
    assert.match(git("remote","get-url","origin"),/^(https:\/\/github\.com\/|git@github\.com:)QuietTypeApp\/QuietType(\.git)?$/i);
    revision=git("rev-parse","HEAD");
  }
  const output=generate(version,revision);
  fs.mkdirSync(dir,{recursive:true});
  const file=path.join(dir,"support_generated.h");
  if(!fs.existsSync(file)||fs.readFileSync(file,"utf8")!==output)fs.writeFileSync(file,output);
}
module.exports={entries,generate};
