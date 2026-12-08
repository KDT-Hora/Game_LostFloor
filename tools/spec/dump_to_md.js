const fs=require('fs');
const src=fs.readFileSync(process.argv[2],'utf8').split('\n');
const serial=n=>{const d=new Date(Date.UTC(1899,11,30)+n*864e5);return d.toISOString().slice(0,10);};
let out=['# LOST FLOOR ゲーム仕様書 ver.3（テキスト版）','','> このファイルは `docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx` から自動生成したテキスト版です。正本はxlsxです。','> 検索・差分確認・AIエージェントの参照用。xlsxを更新したら再生成してください。',''];
let header=null;
for(let line of src){
  if(!line.trim()){ if(header){out.push('');header=null;} continue; }
  const m=line.match(/^===== (.+) =====$/); if(m){ if(header){out.push('');header=null;} out.push('', '## '+m[1], ''); continue; }
  line=line.replace(/更新日 \| (\d{5})/, (_,n)=>'更新日 | '+serial(+n));
  const cells=line.split(' | ');
  const isHeader=/^(ID|No\.)$/.test(cells[0]) && cells.length>=3;
  if(isHeader){ if(header) out.push(''); header=cells.length; out.push('| '+cells.join(' | ')+' |', '|'+cells.map(()=>'---').join('|')+'|'); continue; }
  if(header && cells.length>=2){ while(cells.length<header) cells.push(''); out.push('| '+cells.join(' | ')+' |'); continue; }
  if(header){ out.push(''); header=null; }
  out.push(cells.length>1 ? cells.join(' / ') : line, '');
}
fs.writeFileSync(process.argv[3], out.join('\n').replace(/\n{3,}/g,'\n\n'));
