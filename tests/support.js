"use strict";
const assert=require("node:assert/strict");
const {entries,generate}=require("../tools/pack/support");
const data=require("../support/destinations.json");
entries(data);
const list=(...destinations)=>({version:1,destinations});
const zec=data.destinations.find(r=>r.asset==="ZEC");
assert.throws(()=>entries(list({...zec,address:"u1"+"q".repeat(104)})),/Unreviewed/);
assert.throws(()=>entries(list({...zec,shieldedOnly:false})));
const eth={asset:"ETH",network:"Ethereum",chainId:1,address:"0x"+"ac".repeat(20)};
const bnb={asset:"BNB",network:"BNB Smart Chain",chainId:56,address:eth.address};
assert.equal(entries(list(eth,bnb)).length,2);
assert.throws(()=>entries(list({...bnb,chainId:1})));
assert.throws(()=>entries(list({...bnb,address:"invalid"})));
const sol={asset:"SOL",network:"Solana",address:"A".repeat(44)};
const {render,build}=require("../tools/pack/funding");
build(true);
const pending=list({...eth,address:null},{asset:"ETH",network:"Base",chainId:8453,address:null},
  {asset:"ZEC",network:"Zcash",shieldedOnly:true,address:null});
const table=render(pending,true);
const l2s=[pending.destinations[1],{asset:"ETH",network:"Arbitrum One",chainId:42161},{asset:"ETH",network:"OP Mainnet",chainId:10}].map(r=>({...r,address:eth.address}));
assert(render(list(eth,...l2s,bnb),true).includes("Ethereum & EVM-compatible L2s<br>**BNB**"));
assert(render(list(eth,...l2s,bnb),true).includes("including Base, Arbitrum and Optimism."));
assert(!render(list(eth,...l2s.slice(1)),true).includes("including Base"));
assert(table.includes("**ETH** · Ethereum, Base\n\nPending\n"));
assert(!table.includes("```")); // nothing to copy
assert(!table.includes("Asset") && table.includes("stablecoins"));
const shared=render(list(eth,bnb),true);
assert(shared.includes("**ETH** · Ethereum<br>**BNB** · BNB Smart Chain\n\n```\n"+eth.address+"\n```\n"));
assert.equal(shared.split(eth.address).length,2);
const separate=render(list(eth,{...bnb,address:"0x"+"ab".repeat(20)}),true);
assert(separate.includes("**ETH** · Ethereum\n\n```\n"+eth.address+"\n```\n") && separate.includes("**BNB** · BNB Smart Chain\n\n```\n0x"+"ab".repeat(20)+"\n```\n"));
assert(table.includes("Zcash (shielded only)"));
assert(!table.includes("null") && !table.includes("0x"));
assert(!render(pending,false).includes("Pending"));
assert(!render(list(eth,pending.destinations[1]),true).includes("Base"));
for(const md of [true,false]){
  const shown=render(list(eth,sol),md);
  assert(shown.includes(eth.address) && shown.includes(sol.address));
  assert(!render(list({...eth,address:null}),md).includes(eth.address));
  assert.throws(()=>render(list({...eth,address:"<script>"}),md));
}
assert(generate("1.0.0-beta.1").includes("1.0.0-beta.1"));
assert.throws(()=>generate("1.0.0-beta.0"));
const empty=generate("1.0.0");
assert(!empty.includes(eth.address));
assert(empty.includes('revision[]=L""'));
const two=generate("1.2.3","a".repeat(40));
assert(!two.includes(eth.address) && !two.includes(sol.address) && two.includes("1.2.3"));
assert.throws(()=>entries(list(eth,eth)));
for(const patch of [{asset:"BTC"},{chainId:2},{network:"Unknown"},{url:"bad"},{address:""},{address:"0x"+"0".repeat(40)},{address:eth.address+"\n"},{address:"https://example.org"}]){
  assert.throws(()=>entries(list({...eth,...patch})));
}
assert.throws(()=>generate("1.0.0","private-path"));
assert.throws(()=>entries(list({asset:"ZEC",network:"Zcash",shieldedOnly:true,address:"t1"+"a".repeat(33)})));
console.log("Support generation checks passed");

// Fixtures go into a separate include directory used only by the hidden-window test.
if(process.argv[2]){
  const fs=require("node:fs"),path=require("node:path");
  const dir=path.join(process.argv[2],"support-fixture");
  fs.mkdirSync(dir,{recursive:true});
  fs.writeFileSync(path.join(dir,"support_generated.h"),generate("1.2.3","f".repeat(40)));
}
