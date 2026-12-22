param(
    [string]$Database = (Join-Path $PSScriptRoot '..\Database'),
    [string]$Output = (Join-Path $PSScriptRoot '..\Report.html')
)
$ErrorActionPreference = 'Stop'
$catalog = [IO.File]::ReadAllText((Resolve-Path -LiteralPath (Join-Path $Database 'catalog.json')).Path)
$warnings = [IO.File]::ReadAllText((Resolve-Path -LiteralPath (Join-Path $Database 'warnings.tsv')).Path)
function Encode-ReportText ([string]$Value) {
    [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($Value))
}
$page = @'
<!doctype html>
<html lang="ru">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>CCD · Каталог сэмплов</title>
<style>
*{box-sizing:border-box}
:root{color-scheme:dark;--line:#393b3e;--accent:#ffab55;--dim:#b3b5b8;--green:#73dcc1}
body{margin:0;background:#131416;color:#f6f5f2;font:15px/1.5 "Segoe UI",sans-serif;font-variant-numeric:tabular-nums}
main{max-width:1440px;margin:auto;padding:20px 4vw 50px}
header,.filters,.row,.summary{display:flex;align-items:center;gap:14px}
header{border-bottom:1px solid var(--line);padding-bottom:18px}
header b{font:italic 900 34px/1 Arial;letter-spacing:-2px;color:var(--accent)}
header span,.label,small{font-size:12px;color:var(--dim);letter-spacing:.07em}
header span,.label{text-transform:uppercase}
header a{margin-left:auto;color:var(--green)}
h1{font-size:clamp(24px,3vw,34px);margin:18px 0 12px;font-weight:600}
.summary{display:grid;grid-template-columns:repeat(6,1fr);background:linear-gradient(#303236,#242529);border:1px solid #444649;border-radius:8px;gap:0;box-shadow:0 6px 12px #0003}
.summary div{padding:14px 18px;border-right:1px solid var(--line)}
.summary strong{display:block;font:600 clamp(18px,2vw,28px) Consolas,monospace;margin-top:5px}
.good{color:var(--green)} .warn{color:var(--accent)}
.filters{flex-wrap:wrap;padding:16px 0;background:#131416;gap:8px}
input,select,button{font:inherit;color:inherit;background:#26272b;border:1px solid #47494c;border-radius:5px;padding:8px 10px;max-width:100%}
input{flex:2 1 270px;background:#1a1b1e}
button,select{cursor:pointer} button:hover{border-color:var(--accent)}
:focus-visible{outline:2px solid var(--accent)}
.layout{display:grid;grid-template-columns:1fr 1fr;gap:18px}
section{min-width:0;background:#1f2023;border-radius:8px;overflow:hidden;border:1px solid var(--line)}
#list,#details{max-height:62vh;overflow:auto;scrollbar-color:#606367 #1c1d20}
.row{width:100%;text-align:left;border:none;border-bottom:1px solid var(--line);border-radius:0;padding:10px 16px}
.row span:first-child{flex:1;overflow-wrap:anywhere}
.row span:nth-child(2){width:64px;text-align:right}
.row span:nth-child(3){width:82px;text-align:right}
button.row{background:transparent}
button.row:hover{background:#333537}
.row[aria-pressed=true]{background:#43342a;box-shadow:inset 4px 0 var(--accent)}
#details{padding:20px;overflow-wrap:anywhere}
h2{font-size:22px;margin:0}h3{font-size:16px;margin:22px 0 8px}
.track{display:grid;grid-template-columns:38% 1fr 48px;align-items:center;gap:10px;margin:5px 0}
.track span:last-child{text-align:right}
i{background:#36383b;height:7px;display:block;border-radius:2px;overflow:hidden}
i b{display:block;height:100%;background:repeating-linear-gradient(90deg,var(--green) 0 5px,transparent 5px 7px)}
summary{cursor:pointer;color:var(--accent);padding:7px 0}
details{border-top:1px solid var(--line)}
ul{padding-left:22px;font:13px/1.7 Consolas,monospace}
footer{color:var(--dim);font-size:13px;margin-top:16px}
@media(max-width:980px){.summary{grid-template-columns:repeat(3,1fr)}.layout{grid-template-columns:1fr}#list{max-height:36vh}}
@media(max-width:550px){.summary{grid-template-columns:repeat(2,1fr)}header span{display:none}.row{padding:8px;gap:4px}.label{font-size:10px}}
</style>
<main>
<header><b>CCD</b><span>Codex Cora Drums</span><a id="download" download="CCD-warnings.tsv">Скачать журнал TSV</a></header>
<h1>Библиотека сэмплов</h1>
<div class="summary" id="metrics"></div>
<div class="filters">
<input id="search" type="search" placeholder="Поиск по названию, семейству или тегу" aria-label="Поиск машин">
<select id="cat" aria-label="Категория"><option value="">Все категории</option></select>
<select id="issue" aria-label="Предупреждения"><option value="">Все машины</option><option value="+">С замечаниями</option><option value="-">Без замечаний</option></select>
<select id="sort" aria-label="Сортировка"><option value="name">По названию</option><option value="size">По числу звуков</option><option value="issues">По числу замечаний</option></select>
<button id="reset">Сбросить</button>
</div>
<div class="layout">
<section><div class="row label"><span id="results" aria-live="polite"></span><span>Звуки</span><span>Замечания</span></div><div id="list"></div></section>
<section><div id="details"></div></section>
</div>
<footer>Число замечаний учитывает каждую отметку отдельно. У одного файла их может быть несколько. Пик на пределе указывает на возможное ограничение сигнала. Оценка памяти учитывает только декодированное аудио без служебных данных.</footer>
</main>
<script>
'use strict';
const decode=s=>new TextDecoder().decode(Uint8Array.from(atob(s),x=>x.charCodeAt(0)));
const data=JSON.parse(decode('@CATALOG@')),log=decode('@WARNINGS@');
const $=id=>document.getElementById(id),fmt=n=>n.toLocaleString('ru-RU'),gb=n=>(n/1e9).toLocaleString('ru-RU',{maximumFractionDigits:2})+' ГБ';
$('download').href=URL.createObjectURL(new Blob(['\ufeff',log],{type:'text/tab-separated-values;charset=utf-8'}));
function add(parent,tag,text='',cls=''){let e=document.createElement(tag);e.className=cls;e.textContent=text;parent.append(e);return e}
const ru={Kick:'Бочка',Snare:'Малый барабан',Hat:'Хай-хэт',OpenHat:'Открытый хэт',ClosedHat:'Закрытый хэт',Clap:'Хлопок',Snap:'Щелчок',Tom:'Том',LowTom:'Низкий том',HighTom:'Высокий том',Rim:'Обод',Cowbell:'Ковбелл',Clave:'Клаве',Conga:'Конга',Bongo:'Бонго',Tambourine:'Бубен',Shaker:'Шейкер',Maracas:'Маракасы',Perc:'Перкуссия',Synth:'Синтезатор',Lead:'Лид',Pad:'Пэд',Bass:'Бас',Cymbal:'Тарелка',FX:'Эффекты',Other:'Прочее',DC:'Постоянное смещение','unsupported audio':'Неподдерживаемый формат','invalid format':'Ошибка формата','read failed':'Ошибка чтения',nonfinite:'Некорректное значение сэмпла'};
const title=k=>Object.hasOwn(ru,k)?ru[k]:k;
const machines=data.machines,index=new Map(),cats=new Set(),problems=new Map();
for(const m of machines){
 m.issues=new Map();m.total=0;index.set(m.folder,m);
 m.query=[m.folder,m.manufacturer,m.alias,m.family,...(m.tags||[])].join(' ').toLowerCase();
 Object.keys(m.categories).forEach(k=>cats.add(k));
}
let count=0;
for(const line of log.split(/\r?\n/).slice(1)){
 if(!line)continue;
 const [name,path,key]=line.split('\t'),m=index.get(name);
 if(!m||!key)continue;
 if(!m.issues.has(key))m.issues.set(key,[]);
 m.issues.get(key).push(path||name);m.total++;count++;
 problems.set(key,(problems.get(key)||0)+1);
}
for(const [label,value,color] of [['Машины',fmt(machines.length)],['Звуки',fmt(data.sounds)],['На диске',gb(data.bytes)],['В ОЗУ · float32',gb(data.floatBytes)],['Замечания',fmt(count),'warn'],['Ошибки чтения',fmt(data.errors),data.errors?'warn':'good']]){
 const box=add($('metrics'),'div');add(box,'span',label,'label');add(box,'strong',value,color);
}
for(const k of [...cats].sort((a,b)=>title(a).localeCompare(title(b),'ru')))$('cat').add(new Option(title(k),k));
for(const [k,n] of problems)$('issue').add(new Option(title(k)+' · '+fmt(n),k));
let selected;
function show(m,button){
 selected=m;const panel=$('details');panel.replaceChildren();panel.scrollTop=0;
 $('list').querySelector('[aria-pressed=true]')?.setAttribute('aria-pressed','false');
 button.setAttribute('aria-pressed','true');
 add(panel,'small',[m.manufacturer,m.family].filter(Boolean).join(' / '));
 add(panel,'h2',m.alias||m.folder);
 if(m.alias)add(panel,'small',m.folder);
 add(panel,'h3','Категории · '+fmt(m.count));
 for(const [k,n] of Object.entries(m.categories).sort((a,b)=>b[1]-a[1])){
  const row=add(panel,'div','','track');add(row,'span',title(k),k===$('cat').value?'warn':'');
  add(add(row,'i'),'b').style.width=Math.max(1,100*n/m.count)+'%';add(row,'span',fmt(n));
 }
 add(panel,'h3',m.total?'Замечания · '+fmt(m.total):'Замечаний нет');
 for(const [k,paths] of m.issues){
  const block=add(panel,'details');add(block,'summary',title(k)+' · '+fmt(paths.length));
  const fill=()=>{if(!block.open||block.querySelector('ul'))return;const ul=add(block,'ul');for(const p of paths)add(ul,'li',p)};
  block.ontoggle=fill;
  if($('issue').value===k){block.open=true;fill()}
 }
}
function refresh(){
 const words=$('search').value.toLowerCase().trim().split(/\s+/),cat=$('cat').value,key=$('issue').value,order=$('sort').value;
 const subset=machines.filter(m=>words.every(w=>m.query.includes(w))&&(!cat||m.categories[cat])&&(!key||(key==='+'?m.total:key==='-'?!m.total:m.issues.has(key))));
 subset.sort((a,b)=>order==='size'?b.count-a.count:order==='issues'?b.total-a.total:a.folder.localeCompare(b.folder,'ru',{numeric:true}));
 $('results').textContent='Машины · '+fmt(subset.length);
 const list=$('list');list.replaceChildren();list.scrollTop=0;
 if(!subset.length){$('details').textContent='Совпадений нет. Измени запрос или сбрось фильтры.';return}
 const current=subset.includes(selected)?selected:subset[0];
 for(const m of subset){
  const button=add(list,'button','','row');button.setAttribute('aria-pressed','false');add(button,'span',m.alias||m.folder);add(button,'span',fmt(m.count));add(button,'span',fmt(m.total),m.total?'warn':'good');
  button.onclick=()=>show(m,button);if(m===current)show(m,button);
 }
}
for(const id of ['search','cat','issue','sort'])$(id).oninput=refresh;
$('reset').onclick=()=>{$('search').value='';for(const id of ['cat','issue','sort'])$(id).selectedIndex=0;selected=null;refresh()};
refresh();
</script>
</html>
'@
$page = $page.Replace('@CATALOG@', (Encode-ReportText $catalog)).Replace('@WARNINGS@', (Encode-ReportText $warnings))
[IO.File]::WriteAllText($Output, $page, [Text.UTF8Encoding]::new($false))
