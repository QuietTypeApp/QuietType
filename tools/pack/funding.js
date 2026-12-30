"use strict";
// Keep presentation and public donation data separate from the executable.
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {entries}=require("./support");
// Only display labels from validated destinations. Pending rows cannot be copied as addresses.
function networkTable(destinations){
  const groups=new Map();
  for(const {asset,chainId,network,shieldedOnly,address} of destinations){
    // Only combine EVM networks sharing the exact destination, including pending placeholders.
    const key=chainId?"evm:"+address:network;
    if(!groups.has(key))groups.set(key,{address,symbols:new Map()});
    const {symbols}=groups.get(key);
    if(!symbols.has(asset))symbols.set(asset,[]);
    symbols.get(asset).push(network+(shieldedOnly?" (shielded only)":""));
  }
  let sharedL2s=false;
  const rows=["| Network | Address |","| --- | --- |"];
  for(const {address,symbols} of groups.values()){
    // Break opportunities never insert spaces into copied addresses.
    const value=address?"<code>"+address.match(/.{1,12}/g).join("<wbr>")+"</code>":"Pending";
    const lines=Array.from(symbols,([asset,names])=>{
      const shared=asset==="ETH" && ["Ethereum","Base","Arbitrum One","OP Mainnet"].every(n=>names.includes(n));
      if(shared)sharedL2s=true;
      return "**"+asset+"** · "+(shared?"Ethereum & EVM-compatible L2s":names.join(", "));
    });
    rows.push("| "+lines.join("<br>")+" | "+value+" |");
  }
  rows.push("", "Native coins, stablecoins and other compatible tokens are welcome on supported networks"+
    (sharedL2s?", including Base, Arbitrum and Optimism.":"."));
  return rows.join("\n");
}
function render(data,markdown){
  const routes=entries(data);
  if(!routes.length)return markdown?
    "**Donations are closed for now.** No receiving addresses have been published.\n\n"+networkTable(data.destinations):
    '<p id="pending-funding">Donation addresses are not available yet.</p>';
  const notice="Check the network and compare the entire address in your wallet with the official listing before sending.";
  // Labels come from the allowlist and addresses contain only ASCII letters and digits.
  // The Donate link at the top points inside, so the browser unfolds the list. GitHub adds user-content- to ids.
  if(markdown)return ["<details><summary><strong>Crypto donation addresses</strong></summary>","",'<a id="donate"></a>'+notice,"",
    networkTable(data.destinations.filter(r=>r.address!==null)),"","</details>"].join("\n");
  return ["<p>"+notice+"</p>",...routes.map(r=>'<details><summary>'+r.label+'</summary><code>'+r.address+'</code><button aria-live="polite">Copy address</button></details>')].join("\n");
}
function build(check,file="README.md"){
  const data=require("../../support/destinations.json");
  const dest=path.resolve(__dirname,"../..",file);
  const original=fs.readFileSync(dest,"utf8"),eol=original.includes("\r\n")?"\r\n":"\n";
  const block=/<!-- support:start -->[\s\S]*?<!-- support:end -->/g;
  assert.equal(original.match(block)?.length,1,file);
  const next=original.replace(block,["<!-- support:start -->",render(data,file==="README.md").replaceAll("\n",eol),"<!-- support:end -->"].join(eol));
  if(check)assert.equal(original===next,true,"Run node tools/pack/funding.js to refresh "+file);
  else if(next!==original)fs.writeFileSync(dest,next);
}
if(require.main===module)build(process.argv.includes("--check"));
module.exports={render,build};
