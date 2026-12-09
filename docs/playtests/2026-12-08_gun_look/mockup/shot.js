const { chromium } = require('playwright');
(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1920,height:1080},deviceScaleFactor:1});
const shots=[['mk_idle','k=mk'],['mk_lock_drift','k=mk&lock=1&dx=14&dy=-6&fx=600&fy=300'],['mk_boot','k=mk&boot=0.16'],['lr_1','k=lr&lvl=1&fx=760&fy=320'],['lr_2_lock','k=lr&lvl=2&lock=1&fx=640&fy=330'],['lr_iris','k=lr&lvl=2&iris=0.07&fx=640&fy=330']];
for(const [n,q] of shots){await p.goto('file:///home/claude/mock/mock.html?'+q);await p.waitForFunction(()=>document.title=='done');await p.screenshot({path:`/home/claude/mock/${n}.png`});}
await b.close();})();
