const fs=require('fs'),path=require('path');
const dir=process.argv[2];
const rd=p=>fs.readFileSync(path.join(dir,p),'utf8');
const dec=s=>s.replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&quot;/g,'"').replace(/&apos;/g,"'").replace(/&#10;/g,'\n').replace(/&amp;/g,'&');
const ss=[];
for(const m of rd('xl/sharedStrings.xml').matchAll(/<x:si>([\s\S]*?)<\/x:si>|<si>([\s\S]*?)<\/si>/g)){
  const body=m[1]||m[2]; let t='';
  for(const t2 of body.matchAll(/<(?:x:)?t[^>]*>([\s\S]*?)<\/(?:x:)?t>/g)) t+=t2[1];
  ss.push(dec(t));
}
const wb=rd('xl/workbook.xml'), rels=rd('xl/_rels/workbook.xml.rels');
const relMap={}; for(const m of rels.matchAll(/<Relationship[^>]*?Target="([^"]+)"[^>]*?Id="([^"]+)"|<Relationship[^>]*?Id="([^"]+)"[^>]*?Target="([^"]+)"/g)){ if(m[1]) relMap[m[2]]=m[1]; else relMap[m[3]]=m[4]; }
let out='';
for(const m of wb.matchAll(/<x:sheet name="([^"]+)"[^>]*r:id="([^"]+)"/g)){
  let tgt=relMap[m[2]].replace(/^\/?xl\//,''); 
  const xml=rd('xl/'+tgt); out+=`\n===== ${m[1]} =====\n`;
  for(const row of xml.matchAll(/<x:row[^>]*>([\s\S]*?)<\/x:row>/g)){
    const cells=[];
    for(const c of row[1].matchAll(/<x:c ([^>]*?)(?:\/>|>([\s\S]*?)<\/x:c>)/g)){
      const attrs=c[1], body=c[2]||''; const t=(attrs.match(/t="([^"]+)"/)||[])[1];
      let v=(body.match(/<x:v>([\s\S]*?)<\/x:v>/)||[])[1];
      if(t==='inlineStr'){ v=''; for(const t2 of body.matchAll(/<x:t[^>]*>([\s\S]*?)<\/x:t>/g)) v+=t2[1]; v=dec(v);}
      else if(t==='s' && v!=null) v=ss[+v]; else if(v!=null) v=dec(v);
      if(v!=null && v!=='') cells.push(v.replace(/\n/g,' / '));
    }
    if(cells.length) out+=cells.join(' | ')+'\n';
  }
}
fs.writeFileSync(process.argv[3],out);
console.log(out.length);
