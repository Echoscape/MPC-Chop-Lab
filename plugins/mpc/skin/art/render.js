// Draws every picture in pages.js into ../images and writes ../layout.json. Needs Playwright with Chromium:  node skin/art/render.js
const {chromium}=require('playwright'),fs=require('fs'),path=require('path');
(async()=>{const dir=path.join(__dirname,'..','images'),b=await chromium.launch({args:['--allow-file-access-from-files']});
 fs.rmSync(dir,{recursive:true,force:true});fs.mkdirSync(dir,{recursive:true});
 const open=async()=>{const p=await b.newPage();p.on('pageerror',e=>{console.error(e.message);process.exit(1)});await p.goto('file://'+path.join(__dirname,'art.html'));return [p,await p.evaluate(()=>names())]};
 const tabs=await Promise.all([0,1,2,3].map(open)),list=tabs[0][1];
 await Promise.all(tabs.map(async([p],t)=>{for(let i=t;i<list.length;i+=tabs.length){const n=list[i].name;fs.writeFileSync(path.join(dir,n+'.png'),Buffer.from(await p.evaluate(n=>render(n),n),'base64'))}}));
 fs.writeFileSync(path.join(__dirname,'..','layout.json'),'[\n'+list.map(o=>' '+JSON.stringify(o)).join(',\n')+'\n]\n');await b.close();console.log(list.length+' pictures')})();
