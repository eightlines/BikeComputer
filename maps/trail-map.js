// Draws every trail map. There's one page, map.html, and each trail system is a file of its own in data/.
// The layout is here and the colours are in trail-map.css, so a change to either reaches all the maps.
function drawMap(D){
const $=i=>document.getElementById(i);
const esc=s=>String(s).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';');
$('wait')?.remove();document.title=D.title+' trail map';
// The view is kept in the address, as in map.html#tube, so it can be shared and survives a change of map
const asked=location.hash.slice(1);
document.body.insertAdjacentHTML('afterbegin',`<main><canvas id="map" aria-label="Drawing of the trails. Use the list to pick a trail."></canvas>
<div id="views"><button id="v-mesh" aria-pressed="false">Mesh</button><button id="v-tree" aria-pressed="false">Tree</button><button id="v-ride" aria-pressed="false">Ride</button><button id="v-sun" aria-pressed="false">Sunburst</button><button id="v-ridge" aria-pressed="false" hidden>Ridgeline</button><button id="v-tube" aria-pressed="false">Tube</button><button id="v-chord" aria-pressed="false">Chord</button><button id="v-map" aria-pressed="false">Map</button><label id="loops"><input id="extra" type="checkbox" checked>Loops</label><label id="order" hidden>Sort by <select id="sort"><option value="up">Most climbing</option><option value="steep">Steepest</option><option value="len">Longest</option><option value="name">Name</option></select></label><label id="even" hidden><input id="same" type="checkbox">Same width</label><label id="whole" hidden><input id="every" type="checkbox">All trails</label><button id="v-plot" hidden>SVG for plotter</button><label id="ground" hidden><input id="topo" type="checkbox" checked>Terrain</label></div>
<ul id="levels" hidden></ul>
<div id="credit">Map data © <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a><span id="land" hidden></span><br>Unofficial map. Follow posted signs and closures.</div>
<a id="by" href="https://brentmarshall.tech">Brent Marshall</a>
<div id="zoom"><button id="in" aria-label="Zoom in">+</button><button id="out" aria-label="Zoom out">−</button><button id="fit" aria-label="Show everything" style="font-size:15px">All</button></div></main>
<aside><button id="fold" aria-expanded="true">Hide</button><div id="head"><h1 id="title">${esc(D.title)}</h1><p id="sum"></p></div>
<div id="paint" role="group" aria-label="Trail colours"><button data-s="one">One colour</button><button data-s="level">Difficulty</button><button data-s="pastel">Pastel</button></div>
<div id="card" aria-live="polite"></div>
<input id="find" type="search" placeholder="Find a trail" aria-label="Find a trail" autocomplete="off">
<div id="list"></div></aside>`);
const R=111319.5,la0=D.nodes[0][0],lo0=D.nodes[0][1],k=Math.cos(la0*Math.PI/180);
const xy=([a,o])=>[(o-lo0)*R*k,(la0-a)*R],ll=(x,y)=>[la0-y/R,lo0+x/R/k];
const kind=D.roads?'road':'trail',none='Unnamed '+kind;
const E=D.edges.map(e=>({a:e[0],b:e[1],n:e[2],one:e[3],len:e[4],p:e[5].map(xy),d:e[6]??null,h:e[7]||null})),N=D.nodes.map((n,i)=>({at:xy(n),ll:n,ways:[],i}));
E.forEach((e,i)=>{N[e.a].ways.push([i,0]);N[e.b].ways.push([i,1])});
// The same rule as the device: a choice of ways, an end, or a change of name.
const J=N.filter(n=>n.ways.length!==2||E[n.ways[0][0]].n!==E[n.ways[1][0]].n);J.forEach((n,i)=>n.no=i+1);
const along=(e,m)=>{for(let i=0;i+1<e.p.length;i++){const[a,b]=[e.p[i],e.p[i+1]],d=Math.hypot(b[0]-a[0],b[1]-a[1]);if(m<=d&&d)return[a[0]+(b[0]-a[0])*m/d,a[1]+(b[1]-a[1])*m/d,Math.atan2(b[1]-a[1],b[0]-a[0])];m-=d}const a=e.p.at(-2),b=e.p.at(-1);return[...b,Math.atan2(b[1]-a[1],b[0]-a[0])]};
const F=D.features.map(f=>({at:along(E[f[0]],f[2]),t:D.names[f[1]]})),S=D.segments.map(s=>({at:along(E[s[0]],s[3]),t:D.names[s[1]]}));
const tot={};E.forEach(e=>{if(e.n)tot[e.n]=(tot[e.n]||0)+e.len});
const km=m=>m<1000?Math.round(m)+' m':(m/1000).toFixed(1)+' km';
$('sum').textContent=`${Object.keys(tot).length} named ${kind}s, ${km(E.reduce((s,e)=>s+e.len,0))}, ${J.length} junctions and ends`;
const cv=$('map'),g=cv.getContext('2d'),css=getComputedStyle(document.documentElement),C=n=>css.getPropertyValue('--'+n).trim();
const ink=C('ink'),soft=C('soft'),hot=C('hot'),bg=C('bg'),warn=C('warn'),seg=C('seg'),line=C('line');
// Which trails meet, where, and whether the one-way signs let you turn from one to the other.
const links=new Map,meet=new Map,near=new Map(Object.keys(tot).map(n=>[+n,new Map]));
function join(a,b,no,m){const key=a+'>'+b,l=links.get(key);if(!l||m<l.m)links.set(key,{m,no});for(const[x,y]of[[a,b],[b,a]])if(!near.get(x).has(y)||m<near.get(x).get(y))near.get(x).set(y,m)}
const leaves=n=>n.ways.filter(([i,b])=>!b||!E[i].one),arrives=n=>n.ways.filter(([i,b])=>b||!E[i].one);
const names=w=>[...new Set(w.map(([i])=>E[i].n))].filter(Boolean),touch=n=>names(n.ways);
for(const n of N){const here=touch(n);if(!here.length)continue;
 for(const a of here)for(const b of here)if(a!==b){near.get(a).set(b,0);meet.set(a+'>'+b,[...meet.get(a+'>'+b)||[],n.no])}
 // Follow unnamed paths from here until they reach a named one.
 const from=names(arrives(n)),q=[[0,n]],seen=new Set;
 while(q.length){q.sort((a,b)=>a[0]-b[0]);const[m,o]=q.shift();if(seen.has(o))continue;seen.add(o);
  const to=names(leaves(o));for(const a of from)for(const b of to)if(a!==b)join(a,b,n.no,m);
  if(o!==n&&touch(o).length)continue;
  for(const[i,b]of leaves(o))if(!E[i].n)q.push([m+E[i].len,N[b?E[i].a:E[i].b]])}}
// Trails whose ends are within a few metres of each other count as meeting too.
for(const n of N){const from=names(arrives(n)),q=[[0,n]],seen=new Set;if(from.length)while(q.length){q.sort((a,b)=>a[0]-b[0]);const[m,o]=q.shift();if(seen.has(o))continue;seen.add(o);
 if(o!==n)for(const a of from)for(const b of names(leaves(o)))if(a!==b)join(a,b,n.no||o.no,m);
 for(const[i,b]of leaves(o))if(m+E[i].len<=20)q.push([m+E[i].len,N[b?E[i].a:E[i].b]])}}
// A tree for each connected group, biggest first: columns are steps from the start.
const GAP=95,ROW=20;let T={},lines=[],loops=[];const spare=new Map;
function steps(r){const d=new Map([[r,0]]),up=new Map,q=[r];for(const x of q)for(const[y,m]of[...near.get(x)].sort((a,b)=>a[1]-b[1]||near.get(b[0]).size-near.get(a[0]).size))if(!d.has(y)){d.set(y,d.get(x)+1);up.set(y,x);q.push(y)}return{d,up,q}}
function plant(root){T={};lines=[];loops=[];const left=new Set(near.keys()),groups=[];
 for(const n of near.keys())if(left.has(n)){const{q}=steps(n);q.forEach(x=>left.delete(x));groups.push(q)}
 groups.sort((a,b)=>b.length-a.length);let y=0;
 for(const group of groups){const far=r=>[...steps(r).d.values()].reduce((s,v)=>s+v,0);
  const r=group.includes(root)?root:group.length>400?group[0]:group.reduce((b,n)=>{const f=far(n);return f<b[1]?[n,f]:b},[0,1e9])[0];
  const{d,up,q}=steps(r),kids=new Map(q.map(n=>[n,[]]));up.forEach((p,n)=>kids.get(p).push(n));
  const y0=y,put=n=>{const k=kids.get(n);k.forEach(put);T[n]={y:k.length?(T[k[0]].y+T[k.at(-1)].y)/2:(y+=ROW),d:d.get(n),r}};put(r);
  // Columns bow outwards, so a straight line between two trails in one misses those between.
  // Each column is wide enough for the longest name before it.
  g.font='600 17px "Barlow Condensed",sans-serif';const wide=[],at=[0];for(const n of q)wide[T[n].d]=Math.max(wide[T[n].d]||0,g.measureText(D.names[n]).width);wide.forEach((w,i)=>at[i+1]=at[i]+w+GAP);
  const h=y-y0||1;for(const n of q)T[n].x=at[T[n].d]+(T[n].d?100*Math.sin(Math.PI*(T[n].y-y0)/h)*(h>200):0);
  up.forEach((p,n)=>lines.push([p,n]));for(const a of q)for(const b of near.get(a).keys())if(a<b&&up.get(a)!==b&&up.get(b)!==a)loops.push([a,b]);
  y+=ROW*1.2}
 spare.clear();for(const l of loops)for(const n of l)spare.set(n,(spare.get(n)||0)+1)}
plant(0);
// Where you can turn from a trail, following the one-way signs.
const onto=(a,b)=>{const l=links.get(a+'>'+b);return l&&(near.get(a).get(b)||l.m<1)?l:null};
const bare=s=>s.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase();
const byName=(a,b)=>D.names[a].localeCompare(D.names[b],'en',{numeric:true});
const next=n=>[...near.get(n).keys()].filter(b=>onto(n,b)).sort(byName);
// The ride view: this trail, the ones you can turn onto, and where each of those goes. Trails repeat.
let Q=[],trip=[];
function plan(){Q=[];g.font='600 17px "Barlow Condensed",sans-serif';const w=n=>g.measureText(D.names[n]).width;let y=0;
 const a={n:pick,d:0,x:0},one=next(pick),x1=w(pick)+90,x2=x1+Math.max(60,...one.map(w))+90;Q.push(a);
 for(const n of one){const p={n,d:1,x:x1,p:a},k=next(n).filter(b=>b!==pick);Q.push(p);if(!k.length){Q.push({n:pick,d:2,x:x2,y:y+=ROW,p,back:(meet.get(pick+'>'+n)||[0]).length});p.y=y}else{const s=y+ROW;for(const b of k)Q.push({n:b,d:2,x:x2,y:y+=ROW,p});p.y=(s+y)/2}y+=ROW*.5}
 a.y=one.length?(Q.find(r=>r.d===1).y+Q.filter(r=>r.d===1).at(-1).y)/2:0}
function fitRide(){g.font='600 17px "Barlow Condensed",sans-serif';const w=Math.max(...Q.map(r=>r.x+g.measureText(D.names[r.n]).width))+60,h=Math.max(...Q.map(r=>r.y));z=Math.max(.65,Math.min(1.15,(W-40)/w,(H-120)/h));ox=20;oy=h*z<H-120?74+(H-120-h*z)/2:H/2-Q[0].y*z;draw()}
function paintRide(){g.textBaseline='middle';g.textAlign='left';const size=Math.max(11,Math.min(24,17*z));g.font=`600 ${size}px "Barlow Condensed",sans-serif`;
 for(const r of Q){r.t=r.back?(r.back>1?'rejoins ':'only back to ')+D.names[r.n]:D.names[r.n];r.w=g.measureText(r.t).width}
 for(const r of Q)if(r.p){g.strokeStyle=r.d===1?hot:'#9a9da1';g.lineWidth=r.d===1?3:1.5;g.beginPath();g.moveTo(r.p.x*z+ox+r.p.w+14,r.p.y*z+oy);g.lineTo(r.x*z+ox,r.y*z+oy);g.stroke()}
 for(const r of Q){const x=r.x*z+ox,y=r.y*z+oy;g.beginPath();g.arc(x,y,r.d?r.d===1?5:4:8,0,7);{const[,c,rim,core]=tone(r.n);g.fillStyle=r.back===1?C('stop'):r.d?core||rim||c:hot}g.fill();g.lineWidth=5;g.strokeStyle=bg;g.strokeText(r.t,x+10,y);g.fillStyle=r.back===1?C('stop'):r.back?soft:r.d?ink:hot;g.fillText(r.t,x+10,y)}}
function ride(n,back){if(!back&&pick&&pick!==n)trip.push(pick);pick=n;list();plan();card();fitRide()}
// A diagram like an underground map. Trails are lines, junctions are stations, and every line
// runs level, upright or at 45 degrees. Works in grid squares; nothing here is to scale.
function tubeMap(E,N,used){
 const own={};let ed=[...used].map(i=>({...E[i],i}));for(const e of ed)own[e.n]=(own[e.n]||0)+1;
 const up=N.map((_,i)=>i),root=x=>{while(up[x]!==x)x=up[x]=up[up[x]];return x};
 // Junctions a few metres apart become one station, unless that would lose a trail.
 const crowd=N.map((n,i)=>[i]),close=(a,b)=>crowd[a].every(i=>crowd[b].every(j=>Math.hypot(N[i].at[0]-N[j].at[0],N[i].at[1]-N[j].at[1])<20));
 for(const e of [...ed].sort((a,b)=>a.len-b.len))if(e.len<25&&(!e.n||own[e.n]>1)&&root(e.a)!==root(e.b)&&close(root(e.a),root(e.b))){crowd[root(e.b)].push(...crowd[root(e.a)]);up[root(e.a)]=root(e.b);own[e.n]--;e.gone=1}
 ed=ed.filter(e=>!e.gone);for(const e of ed){e.a=root(e.a);e.b=root(e.b)}
 ed=ed.filter(e=>e.a!==e.b||(e.n&&(e.len>80||own[e.n]===1)));
 const at=()=>{const m=new Map;ed.forEach(e=>{for(const v of[e.a,e.b])m.has(v)?m.get(v).push(e):m.set(v,[e])});return m};
 // Leave out unnamed paths that go nowhere, and stops where nothing happens.
 for(let again=1;again;){again=0;let m=at();const keep=ed.filter(e=>e.n||(m.get(e.a).length>1&&m.get(e.b).length>1&&e.a!==e.b));if(keep.length<ed.length){ed=keep;again=1;continue}
  for(const[v,l]of m)if(l.length===2&&l[0]!==l[1]&&l[0].n===l[1].n&&l[0].d===l[1].d&&l[0].a!==l[0].b&&l[1].a!==l[1].b){const[x,y]=l;if(x.b!==v){x.p=[...x.p].reverse();[x.a,x.b]=[x.b,x.a];x.one=-x.one}
   let q=y.p,o=y.b,w=y.one;if(y.a!==v){q=[...q].reverse();o=y.a;w=w?-w:0}x.p=[...x.p,...q];x.b=o;x.len+=y.len;x.one=x.one===w?w:0;ed.splice(ed.indexOf(y),1);again=1;break}}
 const V=[],id=new Map,members=new Map;N.forEach((n,i)=>{const r=root(i);members.has(r)?members.get(r).push(n):members.set(r,[n])});
 for(const e of ed)for(const v of[e.a,e.b])if(!id.has(v)){const m=members.get(v);id.set(v,V.length);V.push({x:m.reduce((s,n)=>s+n.at[0],0)/m.length,y:m.reduce((s,n)=>s+n.at[1],0)/m.length,nodes:m.filter(n=>n.no),s:1})}
 const S=[],pairs={};for(const e of ed){const k=[e.a,e.b].sort()+'';pairs[k]=(pairs[k]||0)+1}
 const part=(p,t)=>{let L=0;for(let i=1;i<p.length;i++)L+=Math.hypot(p[i][0]-p[i-1][0],p[i][1]-p[i-1][1]);let m=L*t;for(let i=1;i<p.length;i++){const d=Math.hypot(p[i][0]-p[i-1][0],p[i][1]-p[i-1][1]);if(m<=d&&d)return[p[i-1][0]+(p[i][0]-p[i-1][0])*m/d,p[i-1][1]+(p[i][1]-p[i-1][1])*m/d];m-=d}return p.at(-1)};
 // Bends along the way keep a trail's rough shape, and keep two trails between the same stations apart.
 for(const e of ed){const k=e.a===e.b?3:e.len>120||pairs[[e.a,e.b].sort()+'']>1?1:0;let last=id.get(e.a);e.v=[last];for(let j=1;j<=k;j++){const[x,y]=part(e.p,j/(k+1));V.push({x,y});S.push({a:last,b:V.length-1,e});last=V.length-1;e.v.push(last)}S.push({a:last,b:id.get(e.b),e});e.v.push(id.get(e.b))}
 const inc=V.map(()=>[]);S.forEach((s,i)=>{inc[s.a].push(i);inc[s.b].push(i)});
 const LEN=3.2,ds=S.map(s=>Math.hypot(V[s.a].x-V[s.b].x,V[s.a].y-V[s.b].y)).sort((a,b)=>a-b),k0=LEN/(ds[ds.length>>1]||1);
 for(const v of V){v.x*=k0;v.y*=k0}
 // Spread crowded parts out and pull empty parts in.
 for(let t=0;t<260;t++){const f=V.map(()=>[0,0]);
  for(const s of S){const a=V[s.a],b=V[s.b],dx=b.x-a.x,dy=b.y-a.y,d=Math.hypot(dx,dy)||.01,p=(d-LEN)/d*.12;f[s.a][0]+=dx*p;f[s.a][1]+=dy*p;f[s.b][0]-=dx*p;f[s.b][1]-=dy*p}
  const box=new Map,bk=v=>Math.floor(v.x/3.3)*65536+Math.floor(v.y/3.3);V.forEach((v,i)=>{const b=bk(v);box.has(b)?box.get(b).push(i):box.set(b,[i])});
  for(let i=0;i<V.length;i++){const js=[],b=bk(V[i]);for(let p=-1;p<2;p++)for(let q=-1;q<2;q++)for(const j of box.get(b+p*65536+q)||[])if(j>i)js.push(j);js.sort((a,b)=>a-b);for(const j of js){let dx=V[j].x-V[i].x,dy=V[j].y-V[i].y,d=Math.hypot(dx,dy);if(d>3.3)continue;if(d<.05){dx=.05*Math.cos(i);dy=.05*Math.sin(i);d=.05}const p=(3.3-d)/d*.1;f[i][0]-=dx*p;f[i][1]-=dy*p;f[j][0]+=dx*p;f[j][1]+=dy*p}}
  V.forEach((v,i)=>{const m=Math.hypot(...f[i]),c=m>.4?.4/m:1;v.x+=f[i][0]*c;v.y+=f[i][1]*c})}
 const taken=new Map,key=(x,y)=>x*4096+y;
 V.map((v,i)=>i).sort((a,b)=>inc[b].length-inc[a].length).forEach(i=>{const v=V[i];v.hx=v.x;v.hy=v.y;let best=1e9,c;for(let r=0;r<12&&!c;r++)for(let x=Math.round(v.x)-r;x<=Math.round(v.x)+r;x++)for(let y=Math.round(v.y)-r;y<=Math.round(v.y)+r;y++)if(!taken.has(key(x,y))){const d=Math.hypot(x-v.x,y-v.y);if(d<best){best=d;c=[x,y]}}[v.x,v.y]=c;taken.set(key(...c),i)});
 const cross=(a,b,c,d)=>{const o=(p,q,r)=>Math.sign((q.x-p.x)*(r.y-p.y)-(q.y-p.y)*(r.x-p.x));return o(a,b,c)*o(a,b,d)<0&&o(c,d,a)*o(c,d,b)<0};
 const off=(p,a,b)=>{const dx=b.x-a.x,dy=b.y-a.y,l=dx*dx+dy*dy||1,t=((p.x-a.x)*dx+(p.y-a.y)*dy)/l;return t<=0||t>=1?9:Math.abs((p.x-a.x)*dy-(p.y-a.y)*dx)/Math.sqrt(l)};
 const dir=(i,s)=>{const o=S[s].a===i?S[s].b:S[s].a;return Math.atan2(V[o].y-V[i].y,V[o].x-V[i].x)};
 function corner(i){let c=0;const l=inc[i];for(let a=0;a<l.length;a++)for(let b=a+1;b<l.length;b++){let d=Math.abs(dir(i,l[a])-dir(i,l[b]));if(d>Math.PI)d=2*Math.PI-d;const same=S[l[a]].e===S[l[b]].e||(S[l[a]].e.n&&S[l[a]].e.n===S[l[b]].e.n);if(same)c+=[0,1,4,12,30][Math.round((Math.PI-d)/(Math.PI/4))]*(V[i].s?.6:1);if(d<.7)c+=(.7-d)*45}return c}
 // Which segments pass through each 8 by 8 block of the grid
 const B=8,bins=new Map,seen=new Int32Array(S.length);let look=0;
 const blocks=(x0,y0,x1,y1,f)=>{for(let p=Math.floor(Math.min(x0,x1)/B);p<=Math.floor(Math.max(x0,x1)/B);p++)for(let q=Math.floor(Math.min(y0,y1)/B);q<=Math.floor(Math.max(y0,y1)/B);q++)f(p*65536+q)};
 const file=(si,add)=>blocks(V[S[si].a].x,V[S[si].a].y,V[S[si].b].x,V[S[si].b].y,k=>{let b=bins.get(k);if(!b)bins.set(k,b=new Set);add?b.add(si):b.delete(si)});S.forEach((_,i)=>file(i,1));
 const passing=(x0,y0,x1,y1,f)=>{look++;blocks(x0,y0,x1,y1,k=>{const b=bins.get(k);if(b)for(const si of b)if(seen[si]!==look){seen[si]=look;f(S[si])}})};
 // The stations within about one square of a segment
 const beside=(a,b,f)=>{const dx=b.x-a.x,dy=b.y-a.y,flat=Math.abs(dx)>=Math.abs(dy),[p0,p1,q0,m]=flat?[a.x,b.x,a.y,dy/(dx||1)]:[a.y,b.y,a.x,dx/(dy||1)];for(let p=Math.min(p0,p1)-1;p<=Math.max(p0,p1)+1;p++){const q=q0+m*(p-p0);for(let r=Math.ceil(q-1.4);r<=q+1.4;r++){const j=taken.get(flat?key(p,r):key(r,p));if(j!==undefined)f(j)}}};
 function cost(i,most=1e9){const v=V[i];let c=.05*((v.x-v.hx)**2+(v.y-v.hy)**2)+corner(i);
  for(const si of inc[i]){const s=S[si],o=V[s.a===i?s.b:s.a],dx=o.x-v.x,dy=o.y-v.y,d=Math.hypot(dx,dy);c+=2*(d/LEN-1)**2+7*Math.abs(Math.sin(4*Math.atan2(dy,dx)))+corner(s.a===i?s.b:s.a)}
  if(c>=most)return c;
  for(const si of inc[i]){const s=S[si],o=V[s.a===i?s.b:s.a];
   passing(v.x,v.y,o.x,o.y,t=>{if(t.a===s.a||t.a===s.b||t.b===s.a||t.b===s.b)return;if(cross(v,o,V[t.a],V[t.b]))c+=22});
   if(c>=most)return c;
   beside(v,o,j=>{if(j!==s.a&&j!==s.b&&off(V[j],v,o)<.95)c+=14})}
  passing(v.x-1,v.y-1,v.x+1,v.y+1,t=>{if(t.a!==i&&t.b!==i&&off(v,V[t.a],V[t.b])<.95)c+=14});return c}
 for(let t=0;t<26;t++){const r=t<8?4:t<16?3:t<22?2:1;let moved=0;for(let i=0;i<V.length;i++){const v=V[i],x0=v.x,y0=v.y;let best=cost(i),bx=x0,by=y0;for(let x=x0-r;x<=x0+r;x++)for(let y=y0-r;y<=y0+r;y++){if(taken.has(key(x,y)))continue;v.x=x;v.y=y;const c=cost(i,best);if(c<best-1e-6){best=c;bx=x;by=y}}v.x=bx;v.y=by;if(bx!==x0||by!==y0){v.x=x0;v.y=y0;inc[i].forEach(s=>file(s));v.x=bx;v.y=by;inc[i].forEach(s=>file(s,1));taken.delete(key(x0,y0));taken.set(key(bx,by),i);moved++}}if(!moved&&t>21)break}
 // Anything still off the eight directions gets one bend, on the side that runs over least.
 const legs=[];for(const e of ed)for(let j=1;j<e.v.length;j++){const a=V[e.v[j-1]],b=V[e.v[j]],dx=b.x-a.x,dy=b.y-a.y,m=Math.min(Math.abs(dx),Math.abs(dy)),A=[a.x,a.y],B=[b.x,b.y],u=[Math.sign(dx)*m,Math.sign(dy)*m];
  const ways=!m||Math.abs(dx)===Math.abs(dy)?[[A,B]]:[[A,[A[0]+u[0],A[1]+u[1]],B],[A,[B[0]-u[0],B[1]-u[1]],B],[A,[A[0]+(dx-u[0])/2,A[1]+(dy-u[1])/2],[B[0]-(dx-u[0])/2,B[1]-(dy-u[1])/2],B]];
  legs.push({e,ways:ways.map(p=>{const dots=[];for(let i=1;i<p.length;i++){const d=Math.hypot(p[i][0]-p[i-1][0],p[i][1]-p[i-1][1]),n=Math.ceil(d*2);for(let q=0;q<=n;q++)dots.push([p[i-1][0]+(p[i][0]-p[i-1][0])*q/n,p[i-1][1]+(p[i][1]-p[i-1][1])*q/n])}return{p,dots:dots.filter(q=>Math.hypot(q[0]-A[0],q[1]-A[1])>.6&&Math.hypot(q[0]-B[0],q[1]-B[1])>.6),a:e.v[j-1],b:e.v[j]}}),pick:0})}
 const spot=q=>Math.round(q[0]*2)+','+Math.round(q[1]*2),busy=new Map,mark=(l,d)=>l.ways[l.pick].dots.forEach(q=>busy.set(spot(q),(busy.get(spot(q))||0)+d));legs.forEach(l=>mark(l,1));
 for(let t=0;t<4;t++)for(const l of legs)if(l.ways.length>1){mark(l,-1);let best=1e9;l.ways.forEach((w,i)=>{let c=i*.2+(i===2?.8:0);for(const q of w.dots){c+=2*(busy.get(spot(q))||0);for(let x=Math.ceil(q[0]-.6);x<=q[0]+.6;x++)for(let y=Math.ceil(q[1]-.6);y<=q[1]+.6;y++){const j=taken.get(key(x,y));if(j!==undefined&&j!==w.a&&j!==w.b&&Math.abs(x-q[0])<.6&&Math.abs(y-q[1])<.6)c+=3}}if(c<best){best=c;l.pick=i}});mark(l,1)}
 for(const l of legs)l.e.pts=[...(l.e.pts||[]),...l.ways[l.pick].p.slice(l.e.pts?1:0)];
 V.forEach((v,i)=>{v.i=i});return{lines:ed,stops:V.filter(v=>v.s),all:V};
}

// Drawing it. Sizes are in grid squares.
const INKY=C('black'),RIM=C('black-edge'),LEVEL=[['Easiest',C('easiest')],['Green, easy',C('green')],['Blue, intermediate',C('blue')],['Black, difficult',INKY,RIM],['Double black, extreme',INKY,RIM,C('double-black')]],UNRATED=['Not rated',C('unrated')];
const level=d=>LEVEL[d]||UNRATED,rated=E.some(e=>e.n&&e.d!==null);
// With no ratings at all, as on roads, each one gets a colour of its own instead.
// These are softer versions of the London Underground's line colours.
const PAINT=[1,2,3,4,5,6,7,8].map(i=>C('trail-'+i)),HUES=['Red','Blue','Green','Yellow','Purple','Orange','Pink','Turquoise'],PLAIN=C('trail');
let scheme='pastel';try{scheme=localStorage.getItem('trail-colours')||scheme}catch{}if(!['one','level','pastel'].includes(scheme)||scheme==='level'&&!rated)scheme='pastel';
// Trails that meet get different colours, the busiest trails choosing first.
let owns=null;const own=n=>{if(!owns){owns=new Map;const used=PAINT.map(()=>0);for(const a of[...near.keys()].sort((a,b)=>near.get(b).size-near.get(a).size||a-b)){const by=[...near.get(a).keys()].map(b=>owns.get(b)),i=PAINT.map((_,i)=>[by.filter(x=>x===i).length*1000+used[i],i]).sort((a,b)=>a[0]-b[0])[0][1];used[i]++;owns.set(a,i)}}return owns.get(n)||0};
// What colour a trail is now: fill, and for black trails an edge and a middle
const graded=()=>rated&&scheme==='level',tone=(n,d=levels(n).at(-1))=>scheme==='one'?['',PLAIN]:graded()?level(d):['',PAINT[own(n)]],hue=e=>tone(e.n,e.d);
// The shades of a trail, hardest last. A trail can change along its length.
const levels=n=>[...new Set(E.filter(e=>e.n===n).map(e=>e.d??-1))].sort((a,b)=>a-b);
const chip=d=>{const[,c,rim,core]=level(d);return`<i class="key" style="background:${core?`linear-gradient(${c} 34%,${core} 34% 66%,${c} 66%)`:c};box-shadow:0 0 0 1.5px ${rim||'transparent'}"></i>`};
const badge=n=>graded()?chip(levels(n).at(-1)):scheme==='one'?'':`<i class="key" style="background:${PAINT[own(n)]}"></i>`;
let tube=null,stop=null;
// A whole valley is too much for one diagram, so a big network shows the trails nearest the one picked.
const SOME=70;let vast=null,mid=0,total=null,wait=0;
function around(){const keep=new Set([mid]);for(const a of keep){for(const b of near.get(a)?.keys()||[])if(keep.size<SOME||a===mid)keep.add(b);if(keep.size>=SOME)break}
 const at=new Set,es=new Set;E.forEach((e,i)=>{if(e.n&&keep.has(e.n)){es.add(i);at.add(e.a).add(e.b)}});for(let t=0;t<2;t++){const more=[];E.forEach((e,i)=>{if(!e.n&&!es.has(i)&&(at.has(e.a)||at.has(e.b))){es.add(i);more.push(e.a,e.b)}});more.forEach(v=>at.add(v))}return{keep,es}}
function dig(){if(vast===null)vast=new Set([...mainEdges].map(i=>E[i].n).filter(Boolean)).size>150;const every=vast&&$('every').checked;if(every){if(total){tube=total;return}}else if(tube&&tube!==total&&(!vast||!pick||tube.keep.has(pick)&&[...near.get(pick).keys()].every(n=>tube.keep.has(n))))return;
 let part=null;if(every)delete saved.tube;else if(vast){mid=pick||[...near.keys()].reduce((a,b)=>near.get(b).size>near.get(a).size?b:a);part=around();delete saved.tube}tube=tubeMap(E,N,part?part.es:mainEdges);tube.keep=part?.keep;if(every)total=tube;const L=tube.lines,by=new Map;for(const e of L)if(e.n)by.has(e.n)?by.get(e.n).push(e):by.set(e.n,[e]);
 tube.by=by;tube.gone=[...near.keys()].filter(n=>!by.has(n)).sort(byName);
 tube.stops.forEach(s=>{s.on=new Set});for(const e of L)for(const v of[e.v[0],e.v.at(-1)]){tube.all[v].on.add(e.n);tube.all[v].k=(tube.all[v].k||0)+1;tube.all[v].e=e}
 // Names go beside their longest clear stretch.
 const dots=[];for(const e of L)for(let i=1;i<e.pts.length;i++){const[a,b]=[e.pts[i-1],e.pts[i]],d=Math.hypot(b[0]-a[0],b[1]-a[1]);for(let q=0;q<=d;q+=.25)dots.push([a[0]+(b[0]-a[0])*q/(d||1),a[1]+(b[1]-a[1])*q/(d||1)])}
 const cells=()=>{const m=new Map;return{add:(x,y,v)=>{const q=Math.floor(x)*65536+Math.floor(y);m.has(q)?m.get(q).push(v):m.set(q,[v])},each:(a,b,c,d,f)=>{for(let x=Math.floor(a);x<=c;x++)for(let y=Math.floor(b);y<=d;y++){const l=m.get(x*65536+y);if(l)for(const v of l)f(v)}}}},spots=cells(),halts=cells(),held=cells();dots.forEach(d=>spots.add(d[0],d[1],d));tube.stops.forEach(s=>halts.add(s.x,s.y,s));let turnNo=0;
 const boxes={push:b=>{b.seen=0;for(let x=Math.floor(b[0]);x<=b[0]+b[2];x++)for(let y=Math.floor(b[1]);y<=b[1]+b[3];y++)held.add(x,y,b)}};
 const hits=(x,y,w,h)=>{let c=0;spots.each(x-.2,y-.12,x+w+.2,y+h+.12,d=>{if(d[0]>x-.2&&d[0]<x+w+.2&&d[1]>y-.12&&d[1]<y+h+.12)c+=1});turnNo++;held.each(x-.25,y,x+w+.25,y+h,b=>{if(b.seen===turnNo)return;b.seen=turnNo;if(b[0]<x+w+.25&&b[0]+b[2]+.25>x&&b[1]<y+h&&b[1]+b[3]>y)c+=60});halts.each(x-.5,y-.45,x+w+.5,y+h+.45,s=>{if(s.x>x-.5&&s.x<x+w+.5&&s.y>y-.45&&s.y<y+h+.45)c+=9});return c};
 g.font='600 20px "Barlow Condensed",sans-serif';tube.words=[];
 const size=n=>by.get(n).reduce((s,e)=>s+e.len,0);
 for(const n of[...by.keys()].sort((a,b)=>size(b)-size(a))){let best=null;const w=g.measureText(D.names[n]).width/20*.95,h=.85;
  for(const e of by.get(n))for(let i=1;i<e.pts.length;i++){const[a,b]=[e.pts[i-1],e.pts[i]],d=Math.hypot(b[0]-a[0],b[1]-a[1]);if(d<.7)continue;for(const t of[.5,.3,.7]){const x=a[0]+(b[0]-a[0])*t,y=a[1]+(b[1]-a[1])*t;
   for(const[X,Y]of[[x+.45,y-h/2],[x-.45-w,y-h/2],[x-w/2,y-h-.3],[x-w/2,y+.3],[x+.35,y+.2],[x+.35,y-h-.2],[x-w-.35,y+.2],[x-w-.35,y-h-.2]]){const c=hits(X,Y,w,h)*3-d*.4+(t!==.5)*.3;if(!best||c<best[0])best=[c,X,Y]}}}
  boxes.push([best[1],best[2],w,h]);tube.words.push({n,x:best[1],y:best[2]+h/2,w})}
 for(const s of tube.stops){const no=s.nodes.map(n=>n.no).sort((a,b)=>a-b)[0];if(!no)continue;s.no=no;let best=null;const w=String(no).length*.3,h=.5;for(const[X,Y]of[[s.x+.45,s.y-.8],[s.x+.45,s.y+.3],[s.x-.45-w,s.y-.8],[s.x-.45-w,s.y+.3],[s.x+.55,s.y-.25],[s.x-.55-w,s.y-.25],[s.x-w/2,s.y-1],[s.x-w/2,s.y+.5]]){const c=hits(X,Y,w,h);if(!best||c<best[0])best=[c,X,Y]}if(best[0]<60)boxes.push([best[1],best[2],w,h]);s.t=best[0]<60?[best[1],best[2]+h/2]:null}}
function fitTube(){const X=[...tube.lines.flatMap(e=>e.pts.map(p=>p[0])),...tube.words.flatMap(w=>[w.x,w.x+w.w])],Y=tube.lines.flatMap(e=>e.pts.map(p=>p[1])),a=Math.min(...X),b=Math.min(...Y),w=Math.max(...X)-a,h=Math.max(...Y)-b;const all=tube===total;z=Math.max(all?.8:11,Math.min(30,(W-50)/w,(H-110)/h));ox=W/2-(a+w/2)*z;oy=h*z<H-110?72+(H-110-h*z)/2-b*z:72-b*z;const aim=pick||vast&&mid,t=aim&&!all&&tube.words.find(t=>t.n===aim);if(t){const x=t.x*z+ox,y=t.y*z+oy;if(x<20||x>W-150)ox+=W*.45-x;if(y<80||y>H-80)oy+=H/2-y}draw()}
function paintTube(){if(plotting&&sheet&&!wait)return paintSheet();if(wait){g.font='600 22px "Barlow Condensed",sans-serif';g.textAlign='center';g.textBaseline='middle';g.fillStyle=ink;g.fillText(`Laying out all ${near.size} ${kind}s. This takes a few seconds.`,W/2,H/2);return}const w=.38*z,at=p=>[p[0]*z+ox,p[1]*z+oy],lit=e=>pick?e.n===pick:stop?stop.on.has(e.n):1;
 const trace=e=>{g.beginPath();const P=e.pts.map(at).filter((p,i,l)=>!i||Math.hypot(p[0]-l[i-1][0],p[1]-l[i-1][1])>.5);g.moveTo(...P[0]);for(let i=1;i<P.length-1;i++)g.arcTo(...P[i],...P[i+1],.45*z);g.lineTo(...P.at(-1));g.stroke()};
 for(const e of[...tube.lines].sort((a,b)=>lit(a)-lit(b)||!!a.n-!!b.n)){const[,c,rim,core]=hue(e),fat=pick&&lit(e)?1.25:1;g.globalAlpha=lit(e)?1:.36;
  if(!e.n){g.strokeStyle='#72767b';g.lineWidth=w*.4;trace(e);continue}
  g.strokeStyle=bg;g.lineWidth=w*fat+.2*z;trace(e);if(rim){g.strokeStyle=rim;g.lineWidth=w*fat+.14*z;trace(e)}
  g.strokeStyle=c;g.lineWidth=w*fat;trace(e);if(core){g.strokeStyle=core;g.lineWidth=w*fat*.34;trace(e)}}
 g.globalAlpha=1;
 if(z>14)for(const e of tube.lines)if(e.one&&e.n)for(let i=1;i<e.pts.length;i++){let[a,b]=[at(e.pts[i-1]),at(e.pts[i])];if(e.one<0)[a,b]=[b,a];const d=Math.hypot(b[0]-a[0],b[1]-a[1]);if(d<1.3*z)continue;g.save();g.translate((a[0]+b[0])/2,(a[1]+b[1])/2);g.rotate(Math.atan2(b[1]-a[1],b[0]-a[0]));g.beginPath();g.moveTo(-.08*z,-.1*z);g.lineTo(.06*z,0);g.lineTo(-.08*z,.1*z);g.strokeStyle=e.d>2?'#fff':C('casing');g.lineWidth=.06*z;g.stroke();g.restore()}
 for(const s of tube.stops){if(!s.nodes.length&&s.k===2)continue;const[x,y]=at([s.x,s.y]),on=pick?s.on.has(pick):stop?s===stop:1;g.globalAlpha=on?1:.45;
  if(s.k===1){const p=s.e.pts,q=s.e.v[0]===s.i?p[1]:p.at(-2),t=Math.atan2(q[1]-s.y,q[0]-s.x)+Math.PI/2;g.strokeStyle=s.e.n?hue(s.e)[2]||hue(s.e)[1]:'#72767b';g.lineCap='butt';g.lineWidth=w;g.beginPath();g.moveTo(x-Math.cos(t)*.42*z,y-Math.sin(t)*.42*z);g.lineTo(x+Math.cos(t)*.42*z,y+Math.sin(t)*.42*z);g.stroke();g.lineCap='round'}
  else{g.beginPath();g.arc(x,y,(s.on.size>2?.36:.27)*z,0,7);g.fillStyle=ink;g.fill();g.strokeStyle=s===stop?hot:C('casing');g.lineWidth=.1*z*(s===stop?2:1);g.stroke()}
  if(z>19&&s.t){g.font=`500 ${.62*z}px "Barlow Condensed",sans-serif`;g.textAlign='left';g.textBaseline='middle';const p=at(s.t);g.fillStyle=soft;g.fillText(s.no,...p)}}
 g.textAlign='left';g.textBaseline='middle';g.font=`600 ${.95*z}px "Barlow Condensed",sans-serif`;
 for(const t of tube.words){if(z<6.5&&t.n!==pick)continue;const p=at([t.x,t.y]);if(z<6.5)g.font='600 18px "Barlow Condensed",sans-serif';g.globalAlpha=pick?t.n===pick||near.get(pick).has(t.n)?1:.5:stop&&!stop.on.has(t.n)?.5:1;g.lineWidth=.22*z;g.strokeStyle=bg;g.strokeText(D.names[t.n],...p);g.fillStyle=t.n===pick?hot:ink;g.fillText(D.names[t.n],...p)}
 g.globalAlpha=1}
function tubes(c){if(wait){c.innerHTML='<p>Working on it…</p>';return}if(stop){const l=[...stop.on].filter(Boolean).sort(byName);c.innerHTML=`<h2>${stop.nodes.length?`Junction${stop.nodes.length>1?'s':''} ${stop.nodes.map(n=>n.no).sort((a,b)=>a-b).join(', ')}`:'Junction'}</h2><p>${stop.nodes.length>1?'These are within 20 m of each other, so they share a station. ':''}${l.length?'Change here for:':''}</p><ul>${l.map(n=>`<li><button data-n="${n}">${badge(n)}${esc(D.names[n])}</button></li>`).join('')}</ul>${stop.nodes.length===1?hub(stop.nodes[0]):''}`;c.querySelectorAll('ul button').forEach(b=>b.onclick=()=>choose(+b.dataset.n));return}
 c.innerHTML=`<p>Each line is a ${kind}, ${graded()?'coloured by difficulty':scheme==='one'?'all in one colour':'in its own colour'}, and each circle is a junction, or a few within 20 m of each other. Distances and shapes aren't to scale, so use Map to find your way.</p><p>Thin lines are unnamed paths. Click a line or a junction to pick it out.</p>${vast&&tube===total?`<p>This is every connected ${kind}. Names appear as you zoom in.</p>${tube.gone.length?`<p>${tube.gone.length} ${kind}s aren't connected to the rest, so they're not shown.</p>`:''}`:vast?`<p>There are a lot of ${kind}s here, so this shows the ${tube.by.size} nearest ${esc(D.names[mid])}. Pick any ${kind} from the list to see the ones around it, or tick <b>All trails</b>.</p>`:tube.gone.length?`<p>Not connected, so not shown: ${tube.gone.map(n=>esc(D.names[n])).join(', ')}.</p>`:''}`}
// The Tube map as pen strokes, for a plotter: one layer for each pen, single-line lettering, and
// nothing hidden underneath. Letters are the Hershey Simplex font, by Dr. A. V. Hershey.
const HAND=["16","10|5,21 5,7|5,2 4,1 5,0 6,1 5,2","16|4,21 4,14|12,21 12,14","21|11,25 4,-7|17,25 10,-7|4,12 18,12|3,6 17,6","20|8,25 8,-4|12,25 12,-4|17,18 15,20 12,21 8,21 5,20 3,18 3,16 4,14 5,13 7,12 13,10 15,9 16,8 17,6 17,3 15,1 12,0 8,0 5,1 3,3","24|21,21 3,0|8,21 10,19 10,17 9,15 7,14 5,14 3,16 3,18 4,20 6,21 8,21 10,20 13,19 16,19 19,20 21,21|17,7 15,6 14,4 14,2 16,0 18,0 20,1 21,3 21,5 19,7 17,7","26|23,12 23,13 22,14 21,14 20,13 19,11 17,6 15,3 13,1 11,0 7,0 5,1 4,2 3,4 3,6 4,8 5,9 12,13 13,14 14,16 14,18 13,20 11,21 9,20 8,18 8,16 9,13 11,10 16,3 18,1 20,0 22,0 23,1 23,2","10|5,19 4,20 5,21 6,20 6,18 5,16 4,15","14|11,25 9,23 7,20 5,16 4,11 4,7 5,2 7,-2 9,-5 11,-7","14|3,25 5,23 7,20 9,16 10,11 10,7 9,2 7,-2 5,-5 3,-7","16|8,15 8,3|3,12 13,6|13,12 3,6","26|13,18 13,0|4,9 22,9","8|5,4 4,3 3,4 4,5 5,4 5,2 3,0","26|4,9 22,9","8|4,5 3,4 4,3 5,4 4,5","22|20,25 2,-7","20|9,21 6,20 4,17 3,12 3,9 4,4 6,1 9,0 11,0 14,1 16,4 17,9 17,12 16,17 14,20 11,21 9,21","20|6,17 8,18 11,21 11,0","20|4,16 4,17 5,19 6,20 8,21 12,21 14,20 15,19 16,17 16,15 15,13 13,10 3,0 17,0","20|5,21 16,21 10,13 13,13 15,12 16,11 17,8 17,6 16,3 14,1 11,0 8,0 5,1 4,2 3,4","20|13,21 3,7 18,7|13,21 13,0","20|15,21 5,21 4,12 5,13 8,14 11,14 14,13 16,11 17,8 17,6 16,3 14,1 11,0 8,0 5,1 4,2 3,4","20|16,18 15,20 12,21 10,21 7,20 5,17 4,12 4,7 5,3 7,1 10,0 11,0 14,1 16,3 17,6 17,7 16,10 14,12 11,13 10,13 7,12 5,10 4,7","20|17,21 7,0|3,21 17,21","20|8,21 5,20 4,18 4,16 5,14 7,13 11,12 14,11 16,9 17,7 17,4 16,2 15,1 12,0 8,0 5,1 4,2 3,4 3,7 4,9 6,11 9,12 13,13 15,14 16,16 16,18 15,20 12,21 8,21","20|16,14 15,11 13,9 10,8 9,8 6,9 4,11 3,14 3,15 4,18 6,20 9,21 10,21 13,20 15,18 16,14 16,9 15,4 13,1 10,0 8,0 5,1 4,3","8|4,12 3,11 4,10 5,11 4,12|4,5 3,4 4,3 5,4 4,5","8|4,12 3,11 4,10 5,11 4,12|5,4 4,3 3,4 4,5 5,4 5,2 3,0","24|20,18 4,9 20,0","26|4,12 22,12|4,6 22,6","24|4,18 20,9 4,0","18|3,16 3,17 4,19 5,20 7,21 11,21 13,20 14,19 15,17 15,15 14,13 13,12 9,10 9,7|9,2 8,1 9,0 10,1 9,2","27|18,13 17,15 15,16 12,16 10,15 9,14 8,11 8,8 9,6 11,5 14,5 16,6 17,8|12,16 10,14 9,11 9,8 10,6 11,5|18,16 17,8 17,6 19,5 21,5 23,7 24,10 24,12 23,15 22,17 20,19 18,20 15,21 12,21 9,20 7,19 5,17 4,15 3,12 3,9 4,6 5,4 7,2 9,1 12,0 15,0 18,1 20,2 21,3|19,16 18,8 18,6 19,5","18|9,21 1,0|9,21 17,0|4,7 14,7","21|4,21 4,0|4,21 13,21 16,20 17,19 18,17 18,15 17,13 16,12 13,11|4,11 13,11 16,10 17,9 18,7 18,4 17,2 16,1 13,0 4,0","21|18,16 17,18 15,20 13,21 9,21 7,20 5,18 4,16 3,13 3,8 4,5 5,3 7,1 9,0 13,0 15,1 17,3 18,5","21|4,21 4,0|4,21 11,21 14,20 16,18 17,16 18,13 18,8 17,5 16,3 14,1 11,0 4,0","19|4,21 4,0|4,21 17,21|4,11 12,11|4,0 17,0","18|4,21 4,0|4,21 17,21|4,11 12,11","21|18,16 17,18 15,20 13,21 9,21 7,20 5,18 4,16 3,13 3,8 4,5 5,3 7,1 9,0 13,0 15,1 17,3 18,5 18,8|13,8 18,8","22|4,21 4,0|18,21 18,0|4,11 18,11","8|4,21 4,0","16|12,21 12,5 11,2 10,1 8,0 6,0 4,1 3,2 2,5 2,7","21|4,21 4,0|18,21 4,7|9,12 18,0","17|4,21 4,0|4,0 16,0","24|4,21 4,0|4,21 12,0|20,21 12,0|20,21 20,0","22|4,21 4,0|4,21 18,0|18,21 18,0","22|9,21 7,20 5,18 4,16 3,13 3,8 4,5 5,3 7,1 9,0 13,0 15,1 17,3 18,5 19,8 19,13 18,16 17,18 15,20 13,21 9,21","21|4,21 4,0|4,21 13,21 16,20 17,19 18,17 18,14 17,12 16,11 13,10 4,10","22|9,21 7,20 5,18 4,16 3,13 3,8 4,5 5,3 7,1 9,0 13,0 15,1 17,3 18,5 19,8 19,13 18,16 17,18 15,20 13,21 9,21|12,4 18,-2","21|4,21 4,0|4,21 13,21 16,20 17,19 18,17 18,15 17,13 16,12 13,11 4,11|11,11 18,0","20|17,18 15,20 12,21 8,21 5,20 3,18 3,16 4,14 5,13 7,12 13,10 15,9 16,8 17,6 17,3 15,1 12,0 8,0 5,1 3,3","16|8,21 8,0|1,21 15,21","22|4,21 4,6 5,3 7,1 10,0 12,0 15,1 17,3 18,6 18,21","18|1,21 9,0|17,21 9,0","24|2,21 7,0|12,21 7,0|12,21 17,0|22,21 17,0","20|3,21 17,0|17,21 3,0","18|1,21 9,11 9,0|17,21 9,11","20|17,21 3,0|3,21 17,21|3,0 17,0","14|4,25 4,-7|5,25 5,-7|4,25 11,25|4,-7 11,-7","14|0,21 14,-3","14|9,25 9,-7|10,25 10,-7|3,25 10,25|3,-7 10,-7","16|8,23 0,9|8,23 16,9","18|0,-7 18,-7","8|5,16 3,14 3,12 4,11 5,12 4,13 3,12","19|15,14 15,0|15,11 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","19|4,21 4,0|4,11 6,13 8,14 11,14 13,13 15,11 16,8 16,6 15,3 13,1 11,0 8,0 6,1 4,3","18|15,11 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","19|15,21 15,0|15,11 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","18|3,8 15,8 15,10 14,12 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","12|10,21 8,21 6,20 5,17 5,0|2,14 9,14","19|15,14 15,-2 14,-5 13,-6 11,-7 8,-7 6,-6|15,11 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","19|4,21 4,0|4,10 7,13 9,14 12,14 14,13 15,10 15,0","8|3,21 4,20 5,21 4,22 3,21|4,14 4,0","10|5,21 6,20 7,21 6,22 5,21|6,14 6,-3 5,-6 3,-7 1,-7","17|4,21 4,0|14,14 4,4|8,8 15,0","8|4,21 4,0","30|4,14 4,0|4,10 7,13 9,14 12,14 14,13 15,10 15,0|15,10 18,13 20,14 23,14 25,13 26,10 26,0","19|4,14 4,0|4,10 7,13 9,14 12,14 14,13 15,10 15,0","19|8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3 16,6 16,8 15,11 13,13 11,14 8,14","19|4,14 4,-7|4,11 6,13 8,14 11,14 13,13 15,11 16,8 16,6 15,3 13,1 11,0 8,0 6,1 4,3","19|15,14 15,-7|15,11 13,13 11,14 8,14 6,13 4,11 3,8 3,6 4,3 6,1 8,0 11,0 13,1 15,3","13|4,14 4,0|4,8 5,11 7,13 9,14 12,14","17|14,11 13,13 10,14 7,14 4,13 3,11 4,9 6,8 11,7 13,6 14,4 14,3 13,1 10,0 7,0 4,1 3,3","12|5,21 5,4 6,1 8,0 10,0|2,14 9,14","19|4,14 4,4 5,1 7,0 10,0 12,1 15,4|15,14 15,0","16|2,14 8,0|14,14 8,0","22|3,14 7,0|11,14 7,0|11,14 15,0|19,14 15,0","17|3,14 14,0|14,14 3,0","16|2,14 8,0|14,14 8,0 6,-4 4,-6 2,-7 1,-7","17|14,14 3,0|3,14 14,14|3,0 14,0","14|9,25 7,24 6,23 5,21 5,19 6,17 7,16 8,14 8,12 6,10|7,24 6,22 6,20 7,18 8,17 9,15 9,13 8,11 4,9 8,7 9,5 9,3 8,1 7,0 6,-2 6,-4 7,-6|6,8 8,6 8,4 7,2 6,1 5,-1 5,-3 6,-5 7,-6 9,-7","8|4,25 4,-7","14|5,25 7,24 8,23 9,21 9,19 8,17 7,16 6,14 6,12 8,10|7,24 8,22 8,20 7,18 6,17 5,15 5,13 6,11 10,9 6,7 5,5 5,3 6,1 7,0 8,-2 8,-4 7,-6|8,8 6,6 6,4 7,2 8,1 9,-1 9,-3 8,-5 7,-6 5,-7","24|3,6 3,8 4,11 6,12 8,12 10,11 14,8 16,7 18,7 20,8 21,10|3,8 4,10 6,11 8,11 10,10 14,7 16,6 18,6 20,7 21,10 21,12"];
const MARKS={'\u0300':'-3,3 2,-1','\u0301':'-2,-1 3,3','\u0302':'-4,-1 0,3 4,-1','\u0303':'-5,0 -2,2 2,0 5,2','\u0304':'-4,1 4,1','\u0308':'-3,1 -3,2|3,1 3,2','\u030a':'0,0 2,1 2,3 0,4 -2,3 -2,1 0,0','\u030c':'-4,3 0,-1 4,3'};
const strokes=s=>s?s.split('|').map(l=>l.split(' ').map(p=>p.split(',').map(Number))):[];
function letters(text){const out=[];let x=0;for(const c of text.replace(/œ/g,'oe').replace(/Œ/g,'OE').replace(/æ/g,'ae').replace(/Æ/g,'AE').normalize('NFD')){
  if(MARKS[c]||c==='\u0327'){const at=out.last;if(at){if(c==='\u0327')out.push(...strokes('0,0 1,-2 0,-4 -2,-4').map(l=>l.map(([a,b])=>[a+at.x,b])));else{if('ij'.includes(at.c))out.splice(at.i,1);out.push(...strokes(MARKS[c]).map(l=>l.map(([a,b])=>[a+at.x,b+at.top+3])))}}continue}
  if(c==='©'){const[,...r]=HAND[35].split('|'),ring=[];for(let i=0;i<=20;i++)ring.push([x+13+12*Math.cos(i*Math.PI/10),10.5+12*Math.sin(i*Math.PI/10)]);out.push(ring,...strokes(r.join('|')).map(l=>l.map(([a,b])=>[x+13+(a-10.5)*.55,10.5+(b-10.5)*.55])));x+=27;continue}
  const h=HAND[c.charCodeAt(0)-32];if(!h)continue;const[w,...r]=h.split('|'),l=strokes(r.join('|'));out.last={c,i:out.length,x:x+w/2,top:/[A-Zbdfhklt]/.test(c)?21:14};out.push(...l.map(s=>s.map(([a,b])=>[a+x,b])));x+=+w}
 return{w:x,l:out}}
const SHEETS={letter:['Letter',279.4,215.9],tabloid:['11 × 17 in',431.8,279.4],a4:['A4',297,210],a3:['A3',420,297]};
const PENS={light:{grey:['Grey','#8d9196'],green:['Green','#5b9e68'],blue:['Blue','#4b82b5'],red:['Red','#c95f52'],main:['Black','#000000'],text:['Black for lettering','#000000']},dark:{grey:['Grey','#8d9196'],green:['Green','#86bd8f'],blue:['Blue','#76a5d1'],red:['Red','#d9786a'],main:['White','#ffffff'],text:['White for lettering','#ffffff']}};
function plot(o){const[,PW,PH]=SHEETS[o.sheet],dark=o.paper==='dark',pens={...PENS[o.paper]},pen=+o.pen,EDGE=10;
 const xs=[],ys=[];for(const e of tube.lines)for(const p of e.pts){xs.push(p[0]-.5,p[0]+.5);ys.push(p[1]-.5,p[1]+.5)}for(const t of tube.words){xs.push(t.x,t.x+t.w);ys.push(t.y-.5,t.y+.5)}
 const x0=Math.min(...xs),y0=Math.min(...ys),w=Math.max(...xs)-x0,h=Math.max(...ys)-y0,room=(a,b)=>Math.min((a-2*EDGE)/w,(b-2*EDGE-26)/h),wide=room(PW,PH)>=room(PH,PW),A=wide?PW:PH,B=wide?PH:PW,k=room(A,B),ox=(A-w*k)/2-x0*k,oy=EDGE+13+(B-2*EDGE-26-h*k)/2-y0*k;
 const ink={},put=(name,l)=>{if(l.length>1)(ink[name]=ink[name]||[]).push(l)},mm=([x,y])=>[x*k+ox,y*k+oy];
 // What each line is made of: the pen, whether it's hollow, and a second pen down the middle
 const kind=e=>{if(scheme==='one')return e.n?{pen:'main'}:{thin:'main'};if(!e.n)return{thin:'grey'};if(!graded()){const c=own(e.n);pens['c'+c]=[HUES[c],PAINT[c]];return{pen:'c'+c}}
  return e.d==null?{pen:'grey'}:e.d===0?{pen:'main',hollow:!dark,dash:1}:e.d===1?{pen:'green'}:e.d===2?{pen:'blue'}:{pen:'main',hollow:dark,core:e.d>3?'red':0}};
 // Round the corners, then draw as many strokes side by side as the width needs
 const soft=P=>{P=P.filter((p,i)=>!i||Math.hypot(p[0]-P[i-1][0],p[1]-P[i-1][1])>.01);const out=[P[0]];for(let i=1;i<P.length-1;i++){const[a,b,c]=[P[i-1],P[i],P[i+1]],u=[a[0]-b[0],a[1]-b[1]],v=[c[0]-b[0],c[1]-b[1]],U=Math.hypot(...u),V=Math.hypot(...v),turn=Math.PI-Math.acos(Math.max(-1,Math.min(1,(u[0]*v[0]+u[1]*v[1])/U/V))),r=Math.min(.5*Math.tan(turn/2),U*.45,V*.45);if(turn<.02)continue;const s=[b[0]+u[0]/U*r,b[1]+u[1]/U*r],t=[b[0]+v[0]/V*r,b[1]+v[1]/V*r];for(let q=0;q<=6;q++){const f=q/6,m=1-f;out.push([m*m*s[0]+2*m*f*b[0]+f*f*t[0],m*m*s[1]+2*m*f*b[1]+f*f*t[1]])}}out.push(P.at(-1));return out};
 const aside=(P,d)=>{P=P.filter((p,i)=>!i||Math.hypot(p[0]-P[i-1][0],p[1]-P[i-1][1])>1e-4);if(!d)return P;const nm=P.slice(1).map((p,i)=>{const a=p[0]-P[i][0],b=p[1]-P[i][1],m=Math.hypot(a,b);return[-b/m,a/m]});return P.map((p,i)=>{const a=nm[i-1]||nm[i],b=nm[i]||nm[i-1],s=[a[0]+b[0],a[1]+b[1]],q=2/Math.max(.5,s[0]*s[0]+s[1]*s[1]);return[p[0]+s[0]*q*d,p[1]+s[1]*q*d]})};
 // Lines stop short of stations and names, since a pen can't paint over what's already there
 const walls=new Map,wall=(a,b,c,d,f)=>{for(let x=Math.floor(a);x<=c;x++)for(let y=Math.floor(b);y<=d;y++){const q=x*65536+y;walls.has(q)?walls.get(q).push(f):walls.set(q,[f])}},rings=[];
 for(const s of tube.stops){if(!s.nodes.length&&s.k===2||s.k===1)continue;const r=s.on.size>2?.36:.27;rings.push([s,r]);wall(s.x-r,s.y-r,s.x+r,s.y+r,(x,y)=>(x-s.x)**2+(y-s.y)**2<r*r)}
 if(o.names)for(const t of tube.words){const a=t.x-.08,b=t.y-.42,c=t.x+t.w+.08,d=t.y+.42;wall(a,b,c,d,(x,y)=>x>a&&x<c&&y>b&&y<d)}
 const hid=(x,y)=>{const l=walls.get(Math.floor(x)*65536+Math.floor(y));return l&&l.some(f=>f(x,y))};
 const cut=(P,gap)=>{const out=[];let run=[],far=0;const end=()=>{if(run.length>1)out.push(run);run=[]};for(let i=1;i<P.length;i++){const[a,b]=[P[i-1],P[i]],d=Math.hypot(b[0]-a[0],b[1]-a[1]),n=Math.max(1,Math.ceil(d/.04));for(let q=i>1?1:0;q<=n;q++){const x=a[0]+(b[0]-a[0])*q/n,y=a[1]+(b[1]-a[1])*q/n;if(hid(x,y)||gap&&(far+d*q/n)%.5>.3)end();else run.push([x,y])}far+=d}end();return out.map(slim)};
 const slim=P=>{const out=[P[0]];let a=0;for(let i=2;i<P.length;i++){const p=P[a],q=P[i],dx=q[0]-p[0],dy=q[1]-p[1],m=Math.hypot(dx,dy)||1;let bad=0;for(let j=a+1;j<i;j++)if(Math.abs((P[j][0]-p[0])*dy-(P[j][1]-p[1])*dx)/m>.004){bad=1;break}if(bad){a=i-1;out.push(P[a])}}out.push(P.at(-1));return out};
 const WIDE=.38,lineMM=WIDE*k,lay=(P,name,offs,gap)=>{const runs=offs.flatMap(d=>cut(aside(P,d/k),gap)),reach=Math.max(pen*1.6,offs.length>1?Math.abs(offs[1]-offs[0])*1.3:0)/k;let l=null;while(runs.length){let best=-1,flip=0;if(l&&!gap&&offs.length>2){const t=l.at(-1);for(let i=0;i<runs.length;i++)for(const f of[0,1]){const p=f?runs[i].at(-1):runs[i][0];if(Math.hypot(p[0]-t[0],p[1]-t[1])<reach){best=i;flip=f;break}}}if(best<0){if(l)put(name,l.map(mm));l=runs.shift();continue}const r=runs.splice(best,1)[0];l=[...l,...(flip?r.reverse():r)]}if(l)put(name,l.map(mm))};
 const fill=m=>{const n=Math.max(1,Math.ceil(m/pen*.999)),s=Math.max(0,m-pen);return n<2?[0]:Array.from({length:n},(_,i)=>(i/(n-1)-.5)*s)},shell=m=>m<pen*2?[0]:[-(m-pen)/2,(m-pen)/2];
 const stripe=(P,t)=>{if(t.thin)return lay(P,t.thin,[0]);if(o.look==='single'||lineMM<pen*2)return lay(P,t.core||t.pen,[0],t.dash&&!dark);
  if(t.core){const c=Math.max(pen,lineMM*.3),all=t.hollow||o.look==='outline'?shell(lineMM):fill(lineMM).filter(d=>Math.abs(d)>c/2+pen*.7);lay(P,t.pen,all.length?all:shell(lineMM));return lay(P,t.core,o.look==='outline'?[0]:fill(c))}
  lay(P,t.pen,t.hollow||o.look==='outline'?shell(lineMM):fill(lineMM))};
 for(const e of tube.lines)stripe(soft(e.pts),kind(e));
 for(const s of tube.stops)if(s.k===1){const p=s.e.pts,q=s.e.v[0]===s.i?p[1]:p.at(-2),t=Math.atan2(q[1]-s.y,q[0]-s.x)+Math.PI/2,c=Math.cos(t)*.42,n=Math.sin(t)*.42,y=kind(s.e);put(y.thin||y.pen,[mm([s.x-c,s.y-n]),mm([s.x+c,s.y+n])])}
 for(const[s,r]of rings){const c=[];for(let i=0;i<=24;i++)c.push(mm([s.x+r*Math.cos(i*Math.PI/12),s.y+r*Math.sin(i*Math.PI/12)]));put('main',c)}
 const write=(text,x,y,cap,fit,right)=>{const t=letters(text),s=cap/21,f=fit?Math.min(1,fit/(t.w*s)):1;if(right)x-=t.w*s*f;for(const l of t.l)put('text',l.map(([a,b])=>[x+a*s*f,y-b*s]));return t.w*s*f};
 const cap=.6*k;if(o.names)for(const t of tube.words)write(D.names[t.n],t.x*k+ox,t.y*k+oy+cap/2,cap,t.w*k);
 if(o.numbers)for(const s of tube.stops)if(s.t&&s.no){const[x,y]=mm(s.t);write(String(s.no),x,y+.2*k,.4*k,String(s.no).length*.3*k)}
 // Title, key and credit
 write(D.title,EDGE,EDGE+7,7);const base=B-EDGE;write('Map data © OpenStreetMap contributors. Unofficial map.',EDGE,base,2.2);
 if(graded()){const kinds=[...new Set(tube.lines.filter(e=>e.n).map(e=>e.d??-1))].sort((a,b)=>a-b),f=Math.min(1,(A-2*EDGE)/kinds.reduce((s,d)=>s+17+letters(level(d)[0]).w*2.4/21,-6)),y=base-7;let x=EDGE;for(const d of kinds){const a=(x-ox)/k,b=(x+9*f-ox)/k,v=(y-1.2-oy)/k;stripe([[a,v],[b,v]],kind({n:1,d:d<0?null:d}));x+=17*f+write(level(d)[0],x+11*f,y,2.4*f)}}
 // Shortest trips between strokes, so the pen spends less time in the air
 const order=['grey','c0','c1','c2','c3','c4','c5','c6','c7','c8','c9','c10','c11','green','blue','red','main','text'];let down=0,up=0,n=0;const view=[];
 const groups=order.filter(i=>ink[i]).map((i,no)=>{const left=ink[i],out=[];let at=[0,0];if(left.length<6000)while(left.length){let best=0,d=1e9,f=0;for(let j=0;j<left.length;j++){const a=left[j][0],b=left[j].at(-1),p=(a[0]-at[0])**2+(a[1]-at[1])**2,q=(b[0]-at[0])**2+(b[1]-at[1])**2;if(p<d){d=p;best=j;f=0}if(q<d){d=q;best=j;f=1}}const l=left[best];left[best]=left.at(-1);left.pop();if(f)l.reverse();out.push(l);up+=Math.sqrt(d);at=l.at(-1)}else out.push(...left.sort((a,b)=>Math.round(a[0][0]/8)-Math.round(b[0][0]/8)||(Math.round(a[0][0]/8)%2?-1:1)*(a[0][1]-b[0][1])));
  for(const l of out)for(let j=1;j<l.length;j++)down+=Math.hypot(l[j][0]-l[j-1][0],l[j][1]-l[j-1][1]);n+=out.length;const[name,colour]=pens[i],ink2=new Path2D;for(const l of out){ink2.moveTo(...l[0]);for(let j=1;j<l.length;j++)ink2.lineTo(...l[j])}view.push([ink2,colour,i==='text'?+o.fine:pen]);
  return`<g id="pen${no+1}" inkscape:groupmode="layer" inkscape:label="${no+1} ${name}" fill="none" stroke="${colour}" stroke-width="${i==='text'?o.fine:pen}" stroke-linecap="round" stroke-linejoin="round">\n${out.map(l=>`<path d="M${l.map(p=>p.map(v=>+v.toFixed(2)).join(' ')).join('L')}"/>`).join('\n')}\n</g>`});
 const title=esc(D.title+' trail map');return{A,B,dark,view,names:order.filter(i=>ink[i]).map(i=>pens[i]),cap,line:lineMM,down,n,wide,svg:`<svg xmlns="http://www.w3.org/2000/svg" xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" width="${A}mm" height="${B}mm" viewBox="0 0 ${A} ${B}" style="background:${dark?'#000':'#fff'}">\n<title>${title}</title>\n${groups.join('\n')}\n</svg>\n`}}
const plotter={sheet:'letter',paper:'light',pen:'0.5',fine:'0.3',look:'filled',names:true,numbers:false};
function plotCard(c){const pick=(id,t,l)=>`<label>${t}<select data-o="${id}">${l.map(([v,s])=>`<option value="${v}"${plotter[id]===v?' selected':''}>${s}</option>`).join('')}</select></label>`,tick=(id,t)=>`<label><span>${t}</span><input type="checkbox" data-o="${id}"${plotter[id]?' checked':''}></label>`;
 c.innerHTML=`<h2>SVG for a pen plotter</h2><div id="opts">${pick('sheet','Paper size',Object.entries(SHEETS).map(([v,s])=>[v,s[0]]))}${pick('paper','Paper colour',[['light','White'],['dark','Black']])}${pick('pen','Pen width',['0.2','0.3','0.4','0.5','0.7','1'].map(v=>[v,v+' mm']))}${pick('fine','Lettering pen',['0.1','0.2','0.3','0.4','0.5'].map(v=>[v,v+' mm']))}${pick('look','Trail lines',[['filled','Filled in'],['outline','Outlined'],['single','Single stroke']])}${tick('names','Trail names')}${tick('numbers','Junction numbers')}</div><div id="plan"></div><button id="save">Save the SVG</button><button id="shut">Close</button><p id="said" role="status"></p>`;
 let made=null;const redo=()=>{const old=sheet;made=sheet=plot(plotter);if(!old||old.A!==made.A||old.B!==made.B)fitSheet();else draw();$('plan').innerHTML=`<p>${made.names.map(([n,col])=>`<i class="key" style="background:${col};box-shadow:0 0 0 1px var(--soft)"></i>${n}`).join('<br>')}</p><p>One layer for each pen, ${(made.down/1000).toFixed(1)} m of ink in ${made.n.toLocaleString('en')} strokes. ${plotter.names?`Names are ${made.cap.toFixed(1)} mm tall${made.cap<4*plotter.fine||made.cap<1?', which is too small for this pen to keep clear. Try bigger paper, a finer pen or fewer trails.':'.'}`:''}</p>`};
 c.querySelectorAll('[data-o]').forEach(i=>i.onchange=()=>{plotter[i.dataset.o]=i.type==='checkbox'?i.checked:i.value;redo()});redo();
 $('save').onclick=()=>{const say=t=>{const p=$('said');if(p)p.textContent=t},name=`${bare(D.title).replace(/[^a-z0-9]+/g,'-').replace(/^-|-$/g,'')}-tube-${plotter.sheet}.svg`;
  if(hosted){if(!saver)say('This shared page can\'t save files for you here. Ask the person who shared it for the SVG.');else saver.save({filename:name,data:made.svg}).then(()=>say('Saved.'),e=>say(e?.code==='declined'?'Not saved.':'That didn\'t save. Try again in a moment.'));return}
  const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([made.svg],{type:'image/svg+xml'}));a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),9000)};$('shut').onclick=()=>endPlot()}
let plotting=0,saver=null,sheet=null,kept=null;
// While the plotter options are open, the canvas shows the sheet as it will be drawn.
function fitSheet(){const top=$('views').offsetHeight+28,h=H-top-foot()-2;z=Math.min((W-40)/sheet.A,h/sheet.B);ox=(W-sheet.A*z)/2;oy=top+(h-sheet.B*z)/2;draw()}
function paintSheet(){g.save();g.translate(ox,oy);g.scale(z,z);g.fillStyle=sheet.dark?'#0b0b0c':'#fdfcf9';g.fillRect(0,0,sheet.A,sheet.B);g.strokeStyle=line;g.lineWidth=1/z;g.strokeRect(0,0,sheet.A,sheet.B);for(const[p,c,w]of sheet.view){g.strokeStyle=c;g.lineWidth=Math.max(w,.5/z);g.stroke(p)}g.restore()}
function endPlot(){if(!plotting)return;plotting=0;sheet=null;if(kept)[z,ox,oy]=kept;legend();card();draw()}
const hosted=!!window.claude?.use;if(hosted)$('by').target='_blank';if(hosted)window.claude.use('downloads').then(d=>{saver=d},()=>{});
// The mesh: every trail is a dot, pulled towards those it meets and pushed away from the rest.
const still=matchMedia('(prefers-reduced-motion:reduce)').matches;
const tint=o=>{const[,c,rim,core]=tone(o.n);Object.assign(o,{c,rim,core,glow:core||rim||c})};
let mesh=null,hover=0,drag=null,heat=0,ticking=0;
function weave(){if(mesh)return;const all=[...near.keys()],at=new Map,w=Math.max(...E.flatMap(e=>e.p).map(p=>Math.abs(p[0])))||1;
 mesh={dots:all.map((n,i)=>{const p=E.filter(e=>e.n===n).flatMap(e=>e.p),s=620/w,k=near.get(n).size;
  const o={n,k,r:5+2.6*Math.sqrt(k),x:p.reduce((s,q)=>s+q[0],0)/p.length*s+i%7,y:p.reduce((s,q)=>s+q[1],0)/p.length*s+i%5,vx:0,vy:0};tint(o);at.set(n,o);return o}),ties:[],at};
 g.font='600 15px "Barlow Condensed",sans-serif';const mx=mesh.dots.reduce((s,d)=>s+d.x,0)/all.length,my=mesh.dots.reduce((s,d)=>s+d.y,0)/all.length;
 for(const d of mesh.dots){d.x-=mx;d.y-=my;d.w=g.measureText(D.names[d.n]).width}
 for(const a of all)for(const b of near.get(a).keys())if(a<b)mesh.ties.push([at.get(a),at.get(b)]);
 heat=1;for(let i=0;i<420;i++)step();heat=still?0:.12}
function step(){const L=mesh.dots;
 for(let i=0;i<L.length;i++){const a=L[i];const pull=a.k?1:3.2;a.vx-=a.x*.03*pull*heat;a.vy-=a.y*.036*pull*heat;
  for(let j=i+1;j<L.length;j++){const b=L[j],dx=b.x-a.x||.1,dy=b.y-a.y||.1,d=dx*dx+dy*dy,f=1700*(a.k&&b.k?1:.5)*heat/(d+120);a.vx-=dx*f/8;a.vy-=dy*f/8;b.vx+=dx*f/8;b.vy+=dy*f/8;
   // Names need more room across than down.
   const ox=(a.w+b.w)/2+10-Math.abs(dx),oy=a.r+b.r+24-Math.abs(dy);if(ox>0&&oy>0){const s=Math.sign(dy)*Math.min(oy,12)*.16;a.vy-=s;b.vy+=s;const t=Math.sign(dx)*Math.min(ox,20)*.03;a.vx-=t;b.vx+=t}}}
 for(const[a,b]of mesh.ties){const dx=b.x-a.x,dy=b.y-a.y,d=Math.hypot(dx,dy)||1,f=(d-78)/d*heat*.75/Math.min(a.k,b.k);a.vx+=dx*f;a.vy+=dy*f;b.vx-=dx*f;b.vy-=dy*f}
 for(const d of L){if(d===drag?.d){d.vx=d.vy=0;continue}d.vx*=.55;d.vy*=.55;d.x+=Math.max(-30,Math.min(30,d.vx));d.y+=Math.max(-30,Math.min(30,d.vy))}
 heat*=heat>.1?.992:.97}
function settle(){if(ticking)return;const go=()=>{ticking=0;if(mode!=='mesh'||heat<.004&&!drag)return;step();draw();ticking=requestAnimationFrame(go)};ticking=requestAnimationFrame(go)}
function fitMesh(){const X=mesh.dots.flatMap(d=>[d.x-d.w/2,d.x+d.w/2]),Y=mesh.dots.flatMap(d=>[d.y-d.r,d.y+d.r+20]),a=Math.min(...X),b=Math.min(...Y),w=Math.max(...X)-a,h=Math.max(...Y)-b;z=Math.max(.2,Math.min(1.6,(W-40)/w,(H-120)/h));ox=W/2-(a+w/2)*z;oy=74+(H-120)/2-(b+h/2)*z;draw()}
// How many trails away each one is from the one picked or pointed at: 0, 1, 2 or not in here.
function reach(n){const d=new Map([[n,0]]);for(const a of near.get(n).keys())d.set(a,1);for(const a of near.get(n).keys())for(const b of near.get(a).keys())if(!d.has(b))d.set(b,2);return d}
function paintMesh(){const n=hover||pick,far=n?reach(n):null,X=d=>d.x*z+ox,Y=d=>d.y*z+oy,step=d=>far?far.get(d.n)??3:1;
 const tie=([a,b],alpha,w,c)=>{const x0=X(a),y0=Y(a),x1=X(b),y1=Y(b);if(c)g.strokeStyle=c;else{const s=g.createLinearGradient(x0,y0,x1,y1);s.addColorStop(0,a.glow);s.addColorStop(1,b.glow);g.strokeStyle=s}g.globalAlpha=alpha;g.lineWidth=w;g.beginPath();g.moveTo(x0,y0);g.lineTo(x1,y1);g.stroke()};
 const rank=([a,b])=>{const p=step(a),q=step(b);return p+q===1?0:p+q===3&&p!==3&&q!==3&&Math.min(p,q)===1?1:2};
 if(!far)for(const t of mesh.ties)tie(t,.62,Math.max(1.2,1.7*z));
 else{for(const t of mesh.ties)if(rank(t)===2)tie(t,.07,1);for(const t of mesh.ties)if(rank(t)===1)tie(t,.38,Math.max(1,1.4*z));for(const t of mesh.ties)if(rank(t)===0)tie(t,1,Math.max(2,3*z),hot)}
 for(const d of mesh.dots){const x=X(d),y=Y(d),r=Math.max(2.5,d.r*z),s=step(d),me=far&&!s;g.globalAlpha=[1,1,.75,.3][s];
  g.beginPath();g.arc(x,y,r,0,7);g.fillStyle=d.c;g.fill();if(d.rim){g.strokeStyle=d.rim;g.lineWidth=Math.max(1.2,2*z);g.stroke()}
  if(d.core){g.beginPath();g.arc(x,y,r*.45,0,7);g.fillStyle=d.core;g.fill()}
  if(me){g.beginPath();g.arc(x,y,r+4,0,7);g.strokeStyle=hot;g.lineWidth=2.5;g.stroke()}}
 g.textAlign='center';g.textBaseline='middle';
 for(const d of[...mesh.dots].sort((a,b)=>step(b)-step(a))){const s=step(d);if(z<.55&&(far?s>1:d.k<7))continue;const size=Math.max(s<2&&far?13:10,Math.min(24,15*z));g.globalAlpha=[1,1,.8,.42][s];g.font=`600 ${size}px "Barlow Condensed",sans-serif`;const y=Y(d)+Math.max(2.5,d.r*z)+size*.75;g.lineWidth=4;g.strokeStyle=bg;if(s<3)g.strokeText(D.names[d.n],X(d),y);g.fillStyle=far&&!s?hot:ink;g.fillText(D.names[d.n],X(d),y)}
 g.globalAlpha=1}
const dotAt=(x,y)=>{let best=null,m=1e9;for(const d of mesh.dots){const dx=x-d.x*z-ox,dy=y-d.y*z-oy,r=Math.max(12,d.r*z+5),q=Math.hypot(dx,dy);if(q<r&&q<m){m=q;best=d}else if(!best&&Math.abs(dx)<d.w*z/2&&dy>0&&dy<d.r*z+20)best=d}return best};
// The chord view: trails round a circle, with a ribbon between each two that meet. Wider ribbons
// mean more shared junctions. An arrow means the one-way signs only let you turn that way.
const CR=300;let ring=null,band=null;
function bend(){if(ring)return;const turns=new Map;for(const n of N)for(const a of names(arrives(n)))for(const b of names(leaves(n)))if(a!==b)turns.set(a+'>'+b,(turns.get(a+'>'+b)||0)+1);
 const pairs=[],ids=[...near.keys()].filter(n=>near.get(n).size);for(const a of ids)for(const b of near.get(a).keys())if(a<b){const on=!!onto(a,b),back=!!onto(b,a);pairs.push({a,b,v:Math.max(1,turns.get(a+'>'+b)||0,turns.get(b+'>'+a)||0),on,back})}
 // Start from where each trail lies, then move them round until linked ones are close together.
 const mid=new Map(ids.map(n=>{const p=E.filter(e=>e.n===n).flatMap(e=>e.p);return[n,[p.reduce((s,q)=>s+q[0],0)/p.length,p.reduce((s,q)=>s+q[1],0)/p.length]]})),cx=[...mid.values()].reduce((s,p)=>s+p[0],0)/ids.length,cy=[...mid.values()].reduce((s,p)=>s+p[1],0)/ids.length;
 let o=ids.sort((a,b)=>Math.atan2(mid.get(a)[1]-cy,mid.get(a)[0]-cx)-Math.atan2(mid.get(b)[1]-cy,mid.get(b)[0]-cx));const L=o.length;
 const spread=l=>{const at=new Map(l.map((n,i)=>[n,i]));let s=0;for(const p of pairs){const d=Math.abs(at.get(p.a)-at.get(p.b));s+=Math.sqrt(Math.min(d,L-d))}return s};
 if(L<160){let best=spread(o);for(let again=1,t=0;again&&t<8;t++){again=0;for(const n of[...o]){const rest=o.filter(x=>x!==n);let to=-1;for(let i=0;i<L;i++){const s=spread([...rest.slice(0,i),n,...rest.slice(i)]);if(s<best-1e-9){best=s;to=i}}if(to>=0){o=[...rest.slice(0,to),n,...rest.slice(to)];again=1}}}}
 const at=new Map(o.map((n,i)=>[n,i])),sum=new Map(o.map(n=>[n,0]));for(const p of pairs)for(const n of[p.a,p.b])sum.set(n,sum.get(n)+p.v);
 const pad=Math.min(.02,1.6/L),total=[...sum.values()].reduce((s,v)=>s+v,0),unit=(2*Math.PI-pad*L)/total;let t=-Math.PI/2;ring={arcs:[],at:new Map,pairs};
 g.font='600 13px "Barlow Condensed",sans-serif';
 for(const[i,n]of o.entries()){const[,c,rim,core]=tone(n),arc={n,t0:t,t1:t+sum.get(n)*unit,c:core||rim||c,w:g.measureText(D.names[n]).width};
  // Within an arc, ribbons are in the order that stops them twisting.
  for(const p of pairs.filter(p=>p.a===n||p.b===n).sort((p,q)=>{const d=x=>(at.get(x.a===n?x.b:x.a)-i+L)%L;return d(q)-d(p)})){const w=p.v*unit;p[p.a===n?'pa':'pb']=[t,t+w];t+=w}
  t+=pad;ring.arcs.push(arc);ring.at.set(n,arc)}
 const r=CR-6,pt=(t,q)=>[Math.cos(t)*q,Math.sin(t)*q];
 for(const p of pairs){const s=new Path2D,[a,b]=!p.on&&p.back?[p.pb,p.pa]:[p.pa,p.pb],arrow=p.on!==p.back;p.from=!p.on&&p.back?p.b:p.a;p.to=p.from===p.a?p.b:p.a;
  // Each side bends round its own point, which keeps a ribbon the same width all along.
  const A=pt((a[0]+a[1])/2,r),B=pt((b[0]+b[1])/2,r),wide=p.v*unit*r,side=(u,v)=>{const x=u[0]+v[0]-A[0]-B[0],y=u[1]+v[1]-A[1]-B[1],d=Math.hypot(x,y)||1;return[(A[0]+B[0])*.27+x/d*wide*.75,(A[1]+B[1])*.27+y/d*wide*.75]};
  const b0=pt(b[0],arrow?r-13:r),b1=pt(b[1],arrow?r-13:r),a0=pt(a[0],r),a1=pt(a[1],r);
  s.moveTo(...a0);s.arc(0,0,r,a[0],a[1]);s.quadraticCurveTo(...side(a1,b0),...b0);if(arrow){s.lineTo(...B);s.lineTo(...b1)}else s.arc(0,0,r,b[0],b[1]);s.quadraticCurveTo(...side(b1,a0),...a0);s.closePath();p.path=s;p.arrow=arrow}}
function fitChord(){z=Math.max(.3,Math.min(1.5,(W-20)/(2*CR+290),(H-84)/(2*CR+290)));ox=W/2;oy=72+(H-72)/2;draw()}
function paintChord(){const n=hover||pick,one=band,hit=p=>one?p===one:n?p.a===n||p.b===n:null,dpr=devicePixelRatio||1;
 g.save();g.translate(ox,oy);g.scale(z,z);
 for(const pass of[0,1])for(const p of ring.pairs){const h=hit(p);if((h?1:0)!==pass)continue;const from=ring.at.get(p.from),to=ring.at.get(p.to);let c=from.c;
  if(!p.arrow){const q=g.createLinearGradient(...[Math.cos((p.pa[0]+p.pa[1])/2)*CR,Math.sin((p.pa[0]+p.pa[1])/2)*CR,Math.cos((p.pb[0]+p.pb[1])/2)*CR,Math.sin((p.pb[0]+p.pb[1])/2)*CR]);q.addColorStop(0,ring.at.get(p.a).c);q.addColorStop(1,ring.at.get(p.b).c);c=q}
  g.globalAlpha=h===null?(p.on||p.back?.5:.26):h?.92:.13;g.fillStyle=c;g.fill(p.path);if(h!==false){g.globalAlpha=h?1:.55;g.strokeStyle=bg;g.lineWidth=.8/z;g.stroke(p.path)}}
 const near1=n?near.get(n):null;
 for(const a of ring.arcs){const me=one?one.a===a.n||one.b===a.n:a.n===n,by=near1?.has(a.n)&&!one,on=me||by||!n&&!one;g.globalAlpha=on?1:.48;g.fillStyle=me?hot:a.c;g.beginPath();g.arc(0,0,CR+9,a.t0,a.t1);g.arc(0,0,CR-2,a.t1,a.t0,true);g.closePath();g.fill();
  const t=(a.t0+a.t1)/2,flip=Math.cos(t)<0,size=Math.max(me||by?13:10,13*z)/z;g.save();g.rotate(t);g.translate(CR+15,0);if(flip)g.rotate(Math.PI);g.textAlign=flip?'right':'left';g.textBaseline='middle';g.font=`600 ${size}px "Barlow Condensed",sans-serif`;let s=D.names[a.n];if(!me&&s.length>23)s=s.slice(0,21).trim()+'…';if(z>.5||me||by||near.get(a.n).size>6){g.fillStyle=me?hot:ink;g.fillText(s,0,0)}g.restore()}
 g.restore();g.globalAlpha=1;
 if(one){const s=`${D.names[one.from]} ${one.arrow?'→':one.on?'↔':'×'} ${D.names[one.to]}`,d=`${one.v} junction${one.v>1?'s':''}${one.arrow?', this way only':one.on?'':', but no turn allowed'}`;g.font='600 20px "Barlow Condensed",sans-serif';const w=Math.max(g.measureText(s).width,160)+28;const x=Math.max(w/2+6,Math.min(W-w/2-6,ox));g.fillStyle=C('deep');g.globalAlpha=.94;g.beginPath();g.roundRect(x-w/2,oy-32,w,62,8);g.fill();g.globalAlpha=1;g.textAlign='center';g.textBaseline='middle';g.fillStyle=ink;g.fillText(s,x,oy-11);g.font='500 16px "Barlow Condensed",sans-serif';g.fillStyle=soft;g.fillText(d,x,oy+13)}}
function chordAt(px,py){const x=(px-ox)/z,y=(py-oy)/z,d=Math.hypot(x,y);if(d>CR-4){let t=Math.atan2(y,x);if(t<-Math.PI/2)t+=2*Math.PI;let best=null,m=.03;for(const a of ring.arcs){const q=t<a.t0?a.t0-t:t>a.t1?t-a.t1:0;if(q<m){m=q;best=a}}return best&&d<CR+24+best.w*1.1?{arc:best}:{}}
 g.save();g.setTransform(1,0,0,1,0,0);const L=pick?[...ring.pairs].sort((p,q)=>(q.a===pick||q.b===pick)-(p.a===pick||p.b===pick)):[...ring.pairs].reverse(),p=L.find(p=>g.isPointInPath(p.path,x,y));g.restore();return p?{pair:p}:{}}
// The sunburst: where you are in the middle, and each ring is one turn further on. Trails repeat
// wherever you could ride them, and are fainter once there's a quicker way to get there.
const S0=82,SR=116;let sun=null,ray=null,turn=null;
function rings(){const most=near.size>400||W<560?2:3,soon=new Map([[pick,0]]);let q=[pick];for(let d=1;d<=most;d++){const more=[];for(const a of q)for(const b of next(a))if(!soon.has(b)){soon.set(b,d);more.push(b)}q=more}
 const grow=(n,d,up)=>{const o={n,d,up,kids:[],late:d>soon.get(n)},on=x=>{for(let p=o;p;p=p.up)if(p.n===x)return true},k=next(n).filter(b=>!on(b));o.end=!!up&&next(n).every(b=>b===up.n);if(d<most)o.kids=k.map(b=>grow(b,d+1,o));o.v=o.kids.reduce((s,c)=>s+c.v,0)**.75||1;if(o.v<1.4)o.v=1.4;return o};
 const root=grow(pick,0,null),L=[];const lay=(o,a,b)=>{o.a=a;o.b=b;L.push(o);const t=o.kids.reduce((s,c)=>s+c.v,0);let x=a;for(const c of o.kids){const w=(b-a)*c.v/t;lay(c,x,x+w);x+=w}};lay(root,0,2*Math.PI);sun={root,all:L,most}}
function go(n,back){if(!n||n===pick&&sun?.root.n===n)return;const o=sun?.all.find(o=>o===ray)||sun?.all.find(o=>o.d&&o.n===n);if(!back&&pick&&pick!==n)trip.push(pick);const old=sun;pick=n;ray=null;list();rings();card();
 if(!still&&old&&o&&o.n===n&&!back){turn={old,o,t0:performance.now()};spin()}else{turn=still?null:{t0:performance.now()-420};spin()}}
function spin(){draw();if(turn)requestAnimationFrame(()=>{if(performance.now()-turn?.t0>760||mode!=='sun'){turn=null;draw()}else if(turn)spin()})}
function fitSun(){const R=S0+SR*sun.most+14;const top=W<560?104:78;z=Math.max(.3,Math.min(1.3,(W-24)/(2*R),(H-top-14)/(2*R)));ox=W/2;oy=top+(H-top-8)/2;draw()}
function sunDraw(L,f,alpha){const path=new Set;for(let p=ray;p;p=p.up)path.add(p);
 for(const o of L){if(!o.d)continue;let[a,b,d]=f?f(o):[o.a,o.b,o.d];if(b-a<.0015||d<=0)continue;const r0=Math.max(0,S0+(d-1)*SR),r1=S0+d*SR-3,A=a-Math.PI/2,B=b-Math.PI/2,[,c,rim,core]=tone(o.n),on=!ray||path.has(o),same=ray&&o.n===ray.n;
  const shape=(p,q)=>{g.beginPath();g.arc(0,0,q,A,B);g.arc(0,0,p,B,A,true);g.closePath()};
  g.globalAlpha=alpha*(ray?on?1:same?.75:.32:o.late?.5:1);shape(r0,r1);g.fillStyle=c;g.fill();
  if(rim&&(b-a)*r1>2.5){const e=Math.min(1.1/r1,(b-a)/4);g.strokeStyle=rim;g.lineWidth=1;g.beginPath();g.arc(0,0,r1-1,A+e,B-e);g.arc(0,0,r0+1,B-e,A+e,true);g.closePath();g.stroke()}
  if(core){g.beginPath();g.arc(0,0,r1-6,A+4/r1,Math.max(A+4/r1,B-4/r1));g.strokeStyle=core;g.lineWidth=4;g.stroke()}
  g.strokeStyle=bg;g.lineWidth=1.3;shape(r0,r1);g.stroke();
  if(o.end){g.beginPath();g.arc(0,0,r1+5,A,B);g.strokeStyle=C('stop');g.lineWidth=3;g.stroke()}
  if(ray&&on){g.strokeStyle=hot;g.lineWidth=3;shape(r0+1,r1-1);g.stroke()}
  const mid=(r0+r1)/2,size=Math.min(15,(b-a)*mid*.82);if(size*z>7.5){g.save();const t=(A+B)/2;g.rotate(t);g.translate(mid-(core?4:0),0);if(Math.cos(t)<0)g.rotate(Math.PI);g.font=`600 ${size}px "Barlow Condensed",sans-serif`;g.textAlign='center';g.textBaseline='middle';let s=D.names[o.n];const fits=r1-r0-(core?18:10);if(g.measureText(s).width>fits){while(s.length>3&&g.measureText(s+'…').width>fits)s=s.slice(0,-1);s=s.trim()+'…'}g.fillStyle=rim?ink:C('casing');g.fillText(s,0,.5);g.restore()}}}
function paintSun(){g.save();g.translate(ox,oy);g.scale(z,z);const t=turn?performance.now()-turn.t0:9999,ease=x=>x*x*(3-2*x);
 if(turn?.old&&t<420){const p=ease(t/420),o=turn.o,a=o.a*(1-p),b=2*Math.PI+(o.b-2*Math.PI)*p,w=o.b-o.a;
  // The ring you picked opens out to fill the circle while it slides to the middle.
  const f=c=>{const m=x=>{const q=Math.max(0,Math.min(1,(x-o.a)/w))*2*Math.PI;return x*(1-p)+q*p};return[m(c.a),m(c.b),c.d-p*o.d]};sunDraw(turn.old.all,f,1)}
 else sunDraw(sun.all,null,turn?Math.min(1,(t-420)/300*.7+.3):1);
 g.globalAlpha=1;g.beginPath();g.arc(0,0,S0-4,0,7);g.fillStyle=C('deep');g.fill();g.strokeStyle=hot;g.lineWidth=3;g.stroke();
 // The name in the middle, on as many lines as it needs
 const words=D.names[pick].split(' '),rows=[];g.font='600 20px "Barlow Condensed",sans-serif';for(const w of words){const l=rows.at(-1);if(l&&g.measureText(l+' '+w).width<126)rows[rows.length-1]=l+' '+w;else rows.push(w)}
 g.textAlign='center';g.textBaseline='middle';g.fillStyle=hot;const top=-(rows.length-1)*10.5-(trip.length?8:0);rows.forEach((s,i)=>g.fillText(s,0,top+i*21));if(trip.length){g.font='500 14px "Barlow Condensed",sans-serif';g.fillStyle=soft;g.fillText('Click to go back',0,top+rows.length*21+1)}
 if(!sun.root.kids.length){g.font='600 18px "Barlow Condensed",sans-serif';g.fillStyle=soft;g.fillText('No named trail to ride onto from here',0,S0+30)}
 g.restore();
 if(ray&&!turn){const p=[];for(let o=ray;o;o=o.up)p.unshift(D.names[o.n]);let s=p.join('  →  ');g.font='600 18px "Barlow Condensed",sans-serif';while(p.length>2&&g.measureText(s).width>W-50){p.splice(0,1);s='…  →  '+p.join('  →  ')}const w=g.measureText(s).width+28,y=H-76;g.fillStyle=C('deep');g.beginPath();g.roundRect(W/2-w/2,y-19,w,38,8);g.fill();g.fillStyle=ink;g.textAlign='center';g.textBaseline='middle';g.fillText(s,W/2,y)}}
function sunAt(px,py){const x=(px-ox)/z,y=(py-oy)/z,r=Math.hypot(x,y);if(r<S0)return sun.root;const d=Math.floor((r-S0)/SR)+1,t=(Math.atan2(y,x)+Math.PI/2+4*Math.PI)%(2*Math.PI);return sun.all.find(o=>o.d===d&&t>=o.a&&t<o.b)||null}
// The ridgeline: how each trail climbs and falls, one above another, all to the same scale.
const high=E.some(e=>e.n&&e.h);$('v-ridge').hidden=!high;$('land').hidden=!high&&!D.land;
// Where the heights come from: Canada unless the map says otherwise
const lands=D.from||['ca'],SOURCES={ca:'<a href="https://open.canada.ca/data/en/dataset/0fe65119-e96e-4a57-8bfe-9d9245fba06b">Natural Resources Canada</a>',us:'<a href="https://www.usgs.gov/3d-elevation-program">U.S. Geological Survey</a>'};
$('land').innerHTML='. Heights from '+lands.map(c=>SOURCES[c]).join(' and ');
const licence=(lands.includes('ca')?'<p>Contains information licensed under the Open Government Licence – Canada.</p>':'')+(lands.includes('us')?'<p>U.S. heights are from the U.S. Geological Survey’s 3D Elevation Program.</p>':''),spacing=lands.length>1?'10 to 30':lands[0]==='us'?'10':'30';
const rises=new Map,WIN=50;let rows=[],poke=null;
// Joins a trail's stretches end to end. Where it splits, or has a gap, it takes more than one run.
function rise(n){if(rises.has(n))return rises.get(n);let left=E.map((e,i)=>i).filter(i=>E[i].n===n&&E[i].h);const runs=[],head=(i,b,end)=>{const p=b?[...E[i].p].reverse():E[i].p,[u,v]=end?[p.at(-2),p.at(-1)]:[p[0],p[1]];return Math.atan2(v[1]-u[1],v[0]-u[0])};
 while(left.length){let best=[],size=0;for(const s of left)for(const b0 of E[s].one?[0]:[0,1]){const w=[[s,b0]],seen=new Set([s]);let m=E[s].len;for(;;){const[i,b]=w.at(-1),at=N[b?E[i].a:E[i].b],t=head(i,b,1);let go=null,turn=9;for(const[j,c]of at.ways){if(E[j].n!==n||!E[j].h||seen.has(j)||!left.includes(j)||(c&&E[j].one))continue;const d=Math.abs(Math.atan2(Math.sin(head(j,c)-t),Math.cos(head(j,c)-t)));if(d<turn){turn=d;go=[j,c]}}if(!go)break;w.push(go);seen.add(go[0]);m+=E[go[0]].len}if(m>size+.01){size=m;best=w}}
  const one=best.some(([i])=>E[i].one),pts=[];let m=0;const lay=w=>{pts.length=0;m=0;for(const[i,b]of w){const h=b?[...E[i].h].reverse():E[i].h,s=E[i].len/(h.length-1);h.forEach((v,q)=>{if(q||!pts.length)pts.push([m+s*q,v])});m+=E[i].len}};lay(best);
  if(!one&&pts.at(-1)[1]<pts[0][1])lay(best.map(([i,b])=>[i,1-b]).reverse());
  runs.push({one,len:m,pts:[...pts]});const used=new Set(best.map(w=>w[0]));left=left.filter(i=>!used.has(i))}
 if(!runs.length){rises.set(n,null);return null}
 const o={n,runs,len:runs.reduce((s,r)=>s+r.len,0),up:0,down:0,rise:0,fall:0,low:1e9,top:-1e9,one:runs.every(r=>r.one),mixed:runs.some(r=>r.one)};
 for(const r of runs){let ref=r.pts[0][1],far=ref,way=0;// Changes under a metre don't count, so bumps in the data don't add up
  for(const[,h]of r.pts){o.low=Math.min(o.low,h);o.top=Math.max(o.top,h);if(way>=0&&h>far)far=h;else if(way<=0&&h<far)far=h;if(!way){if(Math.abs(h-ref)>=1){way=Math.sign(h-ref);far=h}}else if((far-h)*way>=1){if(way>0)o.up+=far-ref;else o.down+=ref-far;ref=far;far=h;way=-way}}
  if(way>0)o.up+=far-ref;else if(way<0)o.down+=ref-far;
  const win=Math.min(WIN,o.len);if(r.len>=win-.01)for(let i=0,j=0;i<r.pts.length;i++){while(j<r.pts.length-1&&r.pts[j][0]-r.pts[i][0]<win-.01)j++;const d=r.pts[j][0]-r.pts[i][0];if(d<win-.01)break;const s=(r.pts[j][1]-r.pts[i][1])/d;o.rise=Math.max(o.rise,s);o.fall=Math.max(o.fall,-s)}}
 o.steep=Math.max(o.rise,o.fall);rises.set(n,o);return o}
const GAPM=40,top0=()=>$('views').offsetHeight+(graded()&&W>560?88:42),gut=()=>W<560?112:176;
function stack(){const by=$('sort').value;rows=Object.keys(tot).map(n=>rise(+n)).filter(Boolean).sort((a,b)=>by==='name'?byName(a.n,b.n):b[by]-a[by]);rows.span=Math.max(...rows.map(r=>r.len+(r.runs.length-1)*GAPM));rows.tall=Math.max(...rows.map(r=>r.top-r.low))}
const ROWH=30,peak=()=>$('same').checked?54:78,foot=()=>$('credit').offsetHeight+18;
// Room above the first row for whichever of the top few ridges reaches highest
const lead=()=>Math.max(...rows.slice(0,5).map((r,i)=>(r.top-r.low)/rows.tall*peak()-i*ROWH))*z+12;
function fitRidge(whole){z=whole?Math.max(.3,Math.min(1,(H-top0()-foot()-20)/(rows.length*ROWH+peak()*.5))):1;ox=0;oy=top0()+lead();const i=whole?-1:rows.findIndex(r=>r.n===pick),y=oy+i*ROWH*z;if(i>=0&&y>H-foot()-20)oy+=H/2-y;draw()}
const wideR=r=>(W-gut()-92)/($('same').checked?r.len+(r.runs.length-1)*GAPM:rows.span)*(z>1?z:1);
function keepRidge(){const t=top0(),most=t+lead();oy=Math.max(Math.min(most,H-foot()-8-(rows.length-1)*ROWH*z),Math.min(most,oy));ox=z>1?Math.max((W-gut()-92)*(1-z),Math.min(0,ox)):0}
const shade=n=>{const[,c,rim,core]=tone(n);return{fill:c,edge:core||rim||c}};
function paintRidge(){keepRidge();const G=gut(),t0=top0(),hs=peak()/rows.tall*z,size=Math.max(10,Math.min(17,16*z));g.textBaseline='alphabetic';
 rows.forEach((r,i)=>{const y=oy+i*ROWH*z;if(y<t0-4||y-peak()*z>H)return;const k=wideR(r),on=!pick||r.n===pick,c=shade(r.n);let x=G+ox;
  g.save();g.beginPath();g.rect(G-2,0,W,H);g.clip();g.globalAlpha=1;
  for(const u of r.runs){const P=u.pts.map(([m,h])=>[x+m*k,y-(h-r.low)*hs-1]);g.beginPath();g.moveTo(P[0][0],y);P.forEach(p=>g.lineTo(...p));g.lineTo(P.at(-1)[0],y);g.closePath();g.fillStyle=bg;g.fill();g.globalAlpha=on?c.fill===INKY?.95:.5:.2;g.fillStyle=c.fill;g.fill();g.globalAlpha=on?1:.5;g.beginPath();P.forEach((p,j)=>g[j?'lineTo':'moveTo'](...p));g.strokeStyle=r.n===pick?hot:c.edge;g.lineWidth=r.n===pick?3:1.8;g.stroke();x+=(u.len+GAPM)*k}
  r.x1=x-GAPM*k;g.restore();
  g.globalAlpha=on?1:.6;g.textAlign='right';g.font=`600 ${size}px "Barlow Condensed",sans-serif`;let s=D.names[r.n];if(g.measureText(s).width>G-22){while(s.length>3&&g.measureText(s+'…').width>G-22)s=s.slice(0,-1);s=s.trim()+'…'}g.fillStyle=r.n===pick?hot:ink;g.fillText(s,G-10,y);g.globalAlpha=1});
 rows.forEach((r,i)=>{const y=oy+i*ROWH*z;if(y<t0-4||y>H||r.x1<G)return;g.globalAlpha=!pick||r.n===pick?1:.6;g.textAlign='left';g.font=`500 ${Math.max(10,size-1)}px "Barlow Condensed",sans-serif`;const s=$('sort').value==='steep'?Math.round(r.steep*100)+'%':Math.round(r.up)+' m';g.lineWidth=4;g.strokeStyle=bg;g.strokeText(s,r.x1+7,y);g.fillStyle=soft;g.fillText(s,r.x1+7,y)});g.globalAlpha=1;
 // The distance scale stays put while the trails scroll under it.
 g.fillStyle=bg;g.fillRect(0,0,W,t0-2);g.fillRect(0,H-foot(),W,foot());g.font='500 14px "Barlow Condensed",sans-serif';g.fillStyle=soft;g.textAlign='right';
 if(!$('same').checked){const k=wideR(rows[0]),s=[100,200,250,500,1000,2000,5000,10000].find(m=>m*k>70)||1e4;g.strokeStyle=line;g.lineWidth=1;g.textAlign='center';for(let m=0;G+ox+m*k<W-30;m+=s){const x=G+ox+m*k;if(x<G-1)continue;g.fillText(m?m<1000?m+' m':m/1000+' km':'0',x,t0-10);g.beginPath();g.moveTo(x,t0-6);g.lineTo(x,t0);g.stroke()}}
 const bar=[5,10,20,50,100].findLast(m=>m*hs<70)||5,bx=W-20,by=t0+20+bar*hs;g.strokeStyle=ink;g.lineWidth=2;g.beginPath();g.moveTo(bx-4,by);g.lineTo(bx+4,by);g.moveTo(bx,by);g.lineTo(bx,by-bar*hs);g.moveTo(bx-4,by-bar*hs);g.lineTo(bx+4,by-bar*hs);g.stroke();g.textAlign='center';word(bar+' m',bx-3,by+17,ink,14);
 if(poke&&rows.includes(poke.r)){const{r,u,m}=poke,y=oy+rows.indexOf(r)*ROWH*z,h=heightAt(u,m),a=heightAt(u,Math.max(0,m-15)),b=heightAt(u,Math.min(u.len,m+15)),s=Math.round(100*(b-a)/(Math.min(u.len,m+15)-Math.max(0,m-15))),x=poke.x0+m*wideR(r),Y=y-(h-r.low)*hs-1;
  g.strokeStyle=hot;g.lineWidth=1.5;g.beginPath();g.moveTo(x,y);g.lineTo(x,Y);g.stroke();g.beginPath();g.arc(x,Y,5,0,7);g.fillStyle=hot;g.fill();
  const t=`${D.names[r.n]}   ${Math.round(h)} m high, ${s?Math.abs(s)+'% '+(s>0?'up':'down'):'flat'}`;g.font='600 17px "Barlow Condensed",sans-serif';const w=g.measureText(t).width+24,X=Math.max(8,Math.min(W-w-8,x-w/2)),T=Math.max(t0,Y-46);g.fillStyle=C('deep');g.beginPath();g.roundRect(X,T,w,32,7);g.fill();g.fillStyle=ink;g.textAlign='left';g.textBaseline='middle';g.fillText(t,X+12,T+17)}}
function heightAt(u,m){let i=u.pts.findIndex(p=>p[0]>=m);if(i<1)i=i<0?u.pts.length-1:1;const[a,b]=[u.pts[i-1],u.pts[i]];return a[1]+(b[1]-a[1])*Math.max(0,Math.min(1,(m-a[0])/(b[0]-a[0]||1)))}
// The front ridge covers those behind it, so look from the front backwards.
function ridgeAt(x,y){if(y<top0()||y>H-foot())return null;const hs=peak()/rows.tall*z;if(x<gut()){const i=Math.round((y-oy+5*z)/(ROWH*z));return rows[i]?{r:rows[i]}:null}
 for(let i=rows.length-1;i>=0;i--){const r=rows[i],b=oy+i*ROWH*z;if(y>b+3||y<b-peak()*z-8)continue;const k=wideR(r);let x0=gut()+ox;for(const u of r.runs){const m=(x-x0)/k;if(m>=0&&m<=u.len&&y>=b-Math.max(ROWH*z*.9,(heightAt(u,m)-r.low)*hs+4))return{r,u,m,x0};x0+=(u.len+GAPM)*k}}return null}
const roughly=r=>!r?'Heights come from laser scans of the ground.':r>.98?`There are no laser scans here, so heights come from a rougher map with a point every ${spacing} m. Small bumps and drops are missing.`:`Heights come from laser scans where there are any. The other ${Math.round(r*100)||1}% uses a rougher map with a point every ${spacing} m, so small bumps and drops are missing there.`;
function ridgeCard(c){const r=pick&&rise(pick);if(!r){c.innerHTML=pick?`<h2>${esc(D.names[pick])}</h2><p>No heights for this one.</p>`:`<p>Each shape is one ${kind} from start to finish, with its climbs and descents. They share one scale, so taller means more climbing. Heights are stretched to make hills easier to see.</p><p>The number at the end is ${$('sort').value==='steep'?'the steepest 50 m, up or down':'the total climb'}.</p><p>Point at one to read its height and slope, or click it for the details. Scroll or drag to see more.</p><p>${roughly(D.rough)} The ${kind} lines can be a few metres out, so treat all of this as a good estimate.</p>${licence}`;return}
 const w=280,h=110,tall=Math.max(15,r.top-r.low),span=r.len+(r.runs.length-1)*GAPM,s=shade(pick);let x0=0;const art=r.runs.map(u=>{const P=u.pts.map(([m,v])=>`${((x0+m)/span*w).toFixed(1)},${(h-4-(v-r.low)/tall*(h-10)).toFixed(1)}`).join(' '),a=(x0/span*w).toFixed(1),b=((x0+u.len)/span*w).toFixed(1);x0+=u.len+GAPM;return`<polygon points="${a},${h} ${P} ${b},${h}" fill="${s.fill}" opacity=".5"/><polyline points="${P}" fill="none" stroke="${s.edge}" stroke-width="2"/>`}).join('');
 const pc=v=>Math.round(v*100)+'%',win=r.len<WIN?'over its length':'over 50 m';
 c.innerHTML=`<h2>${esc(D.names[pick])}</h2><p>${rated?levels(pick).map(d=>chip(d)+level(d)[0]).join('<br>'):''}</p><svg class="rise" viewBox="0 0 ${w} ${h}" role="img" aria-label="Height along ${esc(D.names[pick])}">${art}</svg><dl><dt>Length</dt><dd>${km(r.len)}</dd><dt>Total climb</dt><dd>${Math.round(r.up)} m</dd><dt>Total descent</dt><dd>${Math.round(r.down)} m</dd><dt>Steepest climb ${win}</dt><dd>${pc(r.rise)}</dd><dt>Steepest drop ${win}</dt><dd>${pc(r.fall)}</dd><dt>Lowest and highest</dt><dd>${Math.round(r.low)} to ${Math.round(r.top)} m</dd></dl><p>${r.one?'Drawn in its one-way direction.':r.mixed?'Partly one-way. Those parts are drawn in the direction you ride them.':'Two-way, drawn from its lower end. Climb and descent swap if you ride it the other way.'}${r.runs.length>1?` It splits or has gaps, so it's drawn in ${r.runs.length} pieces.`:''}</p><button id="tomap">Show on the map</button><button id="go">Ride from here</button>`;
 $('go').onclick=()=>show('ride');$('tomap').onclick=()=>{const p=pick;show('map');sel=spot=null;card();fit(E.filter(e=>e.n===p).flatMap(e=>e.p))}}
let mode='map';const saved={};
let z=1,ox=0,oy=0,W=1,H=1,pick=0,sel=null,spot=null,from=null,queued=0;
const all=E.flatMap(e=>e.p);
function fitTree(){const t=Object.values(T),w=Math.max(...t.map(n=>n.x))+150,h=Math.max(...t.map(n=>n.y));z=Math.max(.6,Math.min(1.15,(W-40)/w,(H-110)/h));ox=20;oy=h*z<H-90?68+(H-110-h*z)/2:68;const r=lines.length?T[lines[0][0]]:t[0];if(h*z>H-90)oy=H/2-r.y*z;draw()}
function paintTree(){g.textBaseline='middle';g.textAlign='left';const size=Math.max(11,Math.min(24,17*z));g.font=`600 ${size}px "Barlow Condensed",sans-serif`;
 const on=l=>pick&&(l[0]===pick||l[1]===pick),at=n=>[T[n].x*z+ox,T[n].y*z+oy],wide=n=>T[n].w=g.measureText(D.names[n]).width;
 for(const n in T)wide(n);
 const rule=(l,c,w,dash)=>{let[a,b]=l;const p=at(a),q=at(b);if(!dash)p[0]+=T[a].w+14+(spare.get(a)?22*Math.max(.7,z):0);g.setLineDash(dash?[5,5]:[]);g.strokeStyle=c;g.lineWidth=w;g.beginPath();g.moveTo(...p);g.lineTo(...q);g.stroke();g.setLineDash([])};
 if($('extra').checked)for(const l of loops)if(!on(l))rule(l,pick?line:'#72767b',1,1);
 for(const l of lines)if(!on(l))rule(l,pick?'#595d62':'#9a9da1',1.6);
 for(const l of loops)if(on(l))rule(l,hot,2.2,1);for(const l of lines)if(on(l))rule(l,hot,3);
 for(const k in T){const n=+k,[x,y]=at(n),mine=n===pick,by=pick&&near.get(pick).has(n);g.beginPath();g.arc(x,y,mine?8:T[n].d?4.5:7,0,7);const[,c,rim]=tone(n);g.globalAlpha=mine||by||!pick?1:.4;g.fillStyle=mine?hot:c;g.fill();if(rim&&!mine){g.strokeStyle=rim;g.lineWidth=1.6;g.stroke()}g.globalAlpha=1;
  g.font=`600 ${size}px "Barlow Condensed",sans-serif`;g.lineWidth=5;g.strokeStyle=bg;g.strokeText(D.names[n],x+10,y);g.fillStyle=mine?hot:by||!pick?ink:soft;g.fillText(D.names[n],x+10,y);const s=spare.get(n);if(s&&size>10){g.strokeText('+'+s,x+16+T[n].w,y);g.fillStyle=mine||by?hot:soft;g.fillText('+'+s,x+16+T[n].w,y)}}}
const legend=()=>{$('levels').hidden=!graded()||plotting||mode==='ride'};
function recolour(s){scheme=s;try{localStorage.setItem('trail-colours',s)}catch{}document.querySelectorAll('#paint button').forEach(b=>b.setAttribute('aria-pressed',b.dataset.s===s));if(mesh)mesh.dots.forEach(tint);if(ring){ring=null;if(mode==='chord')bend()}legend();list();card();if(mode==='ridge')keepRidge();draw()}
document.querySelectorAll('#paint button').forEach(b=>{b.hidden=b.dataset.s==='level'&&!rated;b.onclick=()=>recolour(b.dataset.s)});
function show(m){if(m===mode)return;try{history.replaceState(null,'',m==='tree'?location.pathname+location.search:'#'+m)}catch{}saved[mode]=[z,ox,oy];mode=m;if(plotting&&kept)saved.tube=kept;sheet=null;$('levels').classList.toggle('row',m==='ridge');$('order').hidden=$('even').hidden=m!=='ridge';$('ground').hidden=m!=='map'||!land;$('v-plot').hidden=m!=='tube';plotting=0;legend();poke=null;cv.style.cursor='';hover=0;band=null;ray=turn=null;for(const v of['mesh','tree','ride','sun','ridge','tube','chord','map'])$('v-'+v).setAttribute('aria-pressed',v===m);$('loops').hidden=m!=='tree';
 if(m==='ride'){trip=[];return ride(pick||+Object.keys(T).find(n=>!T[n].d&&(!lines.length||+n===lines[0][0])),1)}
 if(m==='tube'){stop=null;dig()}$('whole').hidden=m!=='tube'||!vast;if(m==='mesh'){weave();settle()}if(m==='chord')bend();if(m==='sun'){trip=[];pick=pick||+Object.keys(T).find(n=>!T[n].d&&(!lines.length||+n===lines[0][0]));rings();list();fitSun();card();return}if(m==='ridge')stack();list();
 if(saved[m]&&m!=='ridge'){[z,ox,oy]=saved[m];draw()}else if(m==='tree')fitTree();else if(m==='tube')fitTube();else if(m==='mesh')fitMesh();else if(m==='chord')fitChord();else if(m==='ridge')fitRidge();else fit(main);card()}
const fit=P=>{let a=1e9,b=1e9,c=-1e9,d=-1e9;for(const[x,y]of P){a=Math.min(a,x);b=Math.min(b,y);c=Math.max(c,x);d=Math.max(d,y)}z=Math.min(4,(W-60)/(c-a||1),(H-70)/(d-b||1));ox=W/2-(a+c)/2*z;oy=H/2-(b+d)/2*z;draw()};
// The biggest connected network, to open on.
let mainEdges=new Set;const main=(()=>{let best=[],m=0;const seen=new Set;for(const n of N){if(seen.has(n.i))continue;const q=[n.i],es=new Set;seen.add(n.i);while(q.length)for(const[i]of N[q.pop()].ways){es.add(E[i]);for(const o of[E[i].a,E[i].b])if(!seen.has(o)){seen.add(o);q.push(o)}}const t=[...es].reduce((s,e)=>s+(e.n?e.len:0),0);if(t>m){m=t;best=[...es];mainEdges=new Set(best.map(e=>E.indexOf(e)))}}return best.filter(e=>e.n).flatMap(e=>e.p)})();
const draw=()=>{if(!queued)queued=requestAnimationFrame(paint)};
// The land behind the map: a shaded picture, and contour lines in two weights.
const land=D.land&&(()=>{const L=D.land,[x0,y0]=xy([L.box[0],L.box[1]]),[x1,y1]=xy([L.box[2],L.box[3]]),fx=(x1-x0)/L.size[0],fy=(y1-y0)/L.size[1],thin=new Path2D,thick=new Path2D,tags=[];
 for(const[h,a,b,...s]of L.lines){const heavy=h%(L.step*5)===0,p=heavy?thick:thin;let x=a,y=b,far=0,next=250;p.moveTo(x0+x*fx,y0+y*fy);for(let i=0;i<s.length;i+=2){const d=Math.hypot(s[i],s[i+1]);if(heavy&&far+d>next&&d>6){let t=Math.atan2(s[i+1],s[i]);if(Math.abs(t)>Math.PI/2)t+=Math.PI;tags.push([x0+(x+s[i]/2)*fx,y0+(y+s[i+1]/2)*fy,t,h]);next=far+d+700}far+=d;x+=s[i];y+=s[i+1];p.lineTo(x0+x*fx,y0+y*fy)}}
 const pic=new Image;pic.onload=()=>{if(mode==='map')draw()};pic.src='data:image/jpeg;base64,'+L.picture;return{x0,y0,w:x1-x0,h:y1-y0,thin,thick,tags,pic}})();
function paintLand(){if(land.pic.complete&&land.pic.naturalWidth)g.drawImage(land.pic,land.x0*z+ox,land.y0*z+oy,land.w*z,land.h*z);
 g.globalAlpha=.34;g.fillStyle=bg;g.fillRect(land.x0*z+ox,land.y0*z+oy,land.w*z,land.h*z);g.globalAlpha=1;
 g.save();g.translate(ox,oy);g.scale(z,z);g.strokeStyle=C('contour');const near=z>.3;if(near){g.globalAlpha=Math.min(.36,z*.5);g.lineWidth=.9/z;g.stroke(land.thin)}g.globalAlpha=near?.65:.42;g.lineWidth=(near?1.5:.9)/z;g.stroke(land.thick);g.restore()}
// Heights sit on their lines, wherever no trail name needs the room.
function tagLand(free){g.font='500 12px "Barlow Condensed",sans-serif';g.textAlign='center';g.textBaseline='middle';for(const[a,b,t,h]of land.tags){if(z<.3&&h%50)continue;const x=a*z+ox,y=b*z+oy;if(x<20||x>W-20||y<20||y>H-20||!free(x,y,46))continue;g.save();g.translate(x,y);g.rotate(t);g.lineWidth=4;g.strokeStyle=C('casing');g.strokeText(h,0,0);g.fillStyle=C('contour');g.fillText(h,0,0);g.restore()}}
function path(e){g.beginPath();e.p.forEach(([x,y],i)=>g[i?'lineTo':'moveTo'](x*z+ox,y*z+oy));g.stroke()}
function dot(p,r,c){g.beginPath();g.arc(p[0]*z+ox,p[1]*z+oy,r,0,7);g.fillStyle=c;g.fill()}
function word(s,x,y,c,size){g.font=`600 ${size}px "Barlow Condensed",sans-serif`;g.lineWidth=5;g.strokeStyle=bg;g.strokeText(s,x,y);g.fillStyle=c;g.fillText(s,x,y)}
function paint(){queued=0;const r=devicePixelRatio||1;g.setTransform(r,0,0,r,0,0);g.fillStyle=bg;g.fillRect(0,0,W,H);g.lineCap=g.lineJoin='round';if(mode==='tree')return paintTree();if(mode==='ride')return paintRide();if(mode==='tube')return paintTube();if(mode==='mesh')return paintMesh();if(mode==='chord')return paintChord();if(mode==='sun')return paintSun();if(mode==='ridge')return paintRidge();
 const w=Math.max(z>.08?2.3:1.6,Math.min(6,z*7)),hills=land&&$('topo').checked;if(hills){paintLand();
  // A dark edge keeps the trails clear of the contour lines
  for(const e of E)if(e.n){g.strokeStyle=C('casing');g.lineWidth=w+2.4;path(e)}}
 for(const e of E)if(!e.n){g.strokeStyle=hills?'#a3a6a4':line;g.lineWidth=hills?w*.6:w;path(e)}
 // By difficulty where that's known. Edges go down first, so they don't cut across other trails.
 {for(const mine of[0,1]){const L=E.filter(e=>e.n&&(pick&&e.n===pick)==mine);if(!L.length)continue;g.globalAlpha=pick&&!mine?.4:1;const t=w+(mine?1.5:0);
   if(mine){g.strokeStyle=hot;g.lineWidth=t+7;L.forEach(path);g.strokeStyle=C('casing');g.lineWidth=t+3.4;L.forEach(path)}
   for(const e of L){const r=hue(e)[2];if(r){g.strokeStyle=r;g.lineWidth=t+Math.min(2.6,1.4+z*2);path(e)}}
   for(const e of L){const[,c,,core]=hue(e);g.strokeStyle=c;g.lineWidth=t;path(e);if(core){g.strokeStyle=core;g.lineWidth=Math.max(1,t*.36);path(e)}}}g.globalAlpha=1}
 if(z>.28)for(const e of E)if(e.one)for(let m=e.len/2%(90/z);m<e.len;m+=90/z){const[x,y,t]=along(e,m);g.save();g.translate(x*z+ox,y*z+oy);g.rotate(t);g.beginPath();g.moveTo(6,0);g.lineTo(-4,-5);g.lineTo(-4,5);g.closePath();g.fillStyle=e.n&&e.n===pick?hot:e.n?ink:soft;g.lineWidth=3;g.strokeStyle=bg;g.stroke();g.fill();g.restore()}
 for(const n of J)if(z>.08||sel===n)dot(n.at,sel===n?9:Math.max(2,Math.min(6,z*12)),sel===n||!pick?hot:soft);
 g.textAlign='center';g.textBaseline='middle';
 const used=[],free=(x,y,w)=>!used.some(u=>Math.abs(u[0]-x)<(u[2]+w)/2+6&&Math.abs(u[1]-y)<20)&&used.push([x,y,w]);
 const best={};for(const e of E)if(e.n&&(!best[e.n]||e.len>best[e.n].len))best[e.n]=e;
 for(const e of Object.values(best).sort((a,b)=>(b.n===pick)-(a.n===pick)||b.len-a.len)){const[x,y]=along(e,e.len/2),X=x*z+ox,Y=y*z+oy-12,s=D.names[e.n];if(X>0&&X<W&&Y>0&&Y<H&&(e.n===pick||tot[e.n]*z>70)&&free(X,Y,s.length*8))word(s,X,Y,e.n===pick?hot:ink,e.n===pick?20:17)}
 if(z>.6)for(const n of J){const X=n.at[0]*z+ox+14,Y=n.at[1]*z+oy+12;if(X>0&&X<W&&Y>0&&Y<H&&free(X,Y,18))word(n.no,X,Y,soft,14)}
 if(hills&&z>.12)tagLand(free);
 for(const[L,c]of[[F,warn],[S,seg]])for(const f of L){dot(f.at,7,bg);dot(f.at,5,c);if(z>.2)word(f.t,f.at[0]*z+ox,f.at[1]*z+oy+16,c,16)}
 if(from)dot(from,6,seg);if(spot)dot(spot,6,ink);
 const nice=[20,50,100,200,500,1000,2000,5000].find(m=>m*z>60)||5000;g.strokeStyle=ink;g.lineWidth=2;g.beginPath();const by=H-foot();g.moveTo(16,by);g.lineTo(16+nice*z,by);g.stroke();g.textAlign='left';word(km(nice),16,by-13,ink,15);g.textAlign='center'}
function hub(n){const ways=n.ways.map(([i,b])=>{const e=E[i],m=Math.min(15,e.len/2),q=along(e,b?e.len-m:m);return{n:e.n,i,no:e.one&&b,t:(Math.atan2(q[0]-n.at[0],n.at[1]-q[1])+2*Math.PI)%(2*Math.PI)}}).sort((a,b)=>a.t-b.t);
 return`<svg viewBox="-95 -100 190 190" role="img" aria-label="Ways out of junction ${n.no}, north at the top"><text y="-84" text-anchor="middle" fill="var(--stop)" font-size="16" font-weight="600">N</text>${ways.map((w,i)=>{const s=Math.sin(w.t),c=-Math.cos(w.t);return`<line x2="${s*52}" y2="${c*52}" stroke="var(--${w.no?'stop':'hot'})" stroke-width="${w.no?4:8}" ${w.no?'stroke-dasharray="7 7"':''}/><text x="${s*66}" y="${c*66+7}" text-anchor="middle" fill="var(--ink)" font-size="20" font-weight="600">${i+1}</text>`}).join('')}<circle r="11" fill="var(--ink)"/></svg><ol>${ways.map((w,i)=>`<li class="${w.no?'no':''}"><b>${i+1}</b><span>${esc(D.names[w.n]||none)}${w.no?', no entry':''}</span></li>`).join('')}</ol>`}
const pos=p=>p.map(v=>v.toFixed(6)).join(',');
function copy(b,s){navigator.clipboard.writeText(s).then(()=>b.textContent='Copied',()=>b.textContent='Select the text instead')}
function further(){const d=[...reach(pick)].filter(e=>e[1]===2).map(e=>e[0]).sort(byName);return d.length?`<p>One ${kind} further on</p><ul>${d.map(n=>`<li><button data-n="${n}">${esc(D.names[n])}<small>Through ${[...near.get(n).keys()].filter(b=>near.get(pick).has(b)).sort(byName).map(b=>esc(D.names[b])).join(' or ')}</small></button></li>`).join('')}</ul>`:''}
function trees(c){
 if(!pick&&mode==='mesh'){c.innerHTML=`<p>Every ${kind} is a dot, joined to all the others it meets. The bigger the dot, the more connections it has.</p><p>Point at one to light up where it leads, or click to keep it lit. You can drag the dots around.</p>`;return}
 if(!pick&&mode==='chord'){const some=ring.pairs.some(p=>p.arrow),lone=near.size-ring.arcs.length;c.innerHTML=`<p>The ${kind}s sit round the circle, and a ribbon joins each two that meet. A wider ribbon means they meet at more junctions.</p><p>${some?'An arrow means the one-way signs only let you turn that way. Ribbons without one work both ways.':`No one-way ${kind}s meet here, so no ribbon has an arrow.`}</p><p>Point at a name or a ribbon to pick it out, or click a name to keep it lit.</p>${lone?`<p>${lone} ${kind}${lone>1?'s':''} with no connections ${lone>1?'are':'is'} left out.</p>`:''}`;return}
 if(!pick){c.innerHTML=`<p>Each line joins two ${kind}s that meet. The tree reaches each ${kind} once, by its solid line. Dashed lines are its other connections, and <b>+2</b> means it has two of them.</p><p>So the end of a branch is not a dead end. <b>Ride</b> shows where you can go next.</p><p>Click a ${kind} to see what it connects to.</p>`;return}
 const rows=[...near.get(pick)].sort((a,b)=>D.names[a[0]].localeCompare(D.names[b[0]],'en',{numeric:true})).map(([n,m])=>{const key=[pick+'>'+n,n+'>'+pick],[out,back]=key.map(k=>links.get(k)).map(l=>l&&(m||l.m<1)?l:null),at=meet.get(key[0])||[...new Set([out,back].filter(Boolean).map(l=>l.no))];
  const way=out&&back?'Both ways':out?'You can ride onto it':back?'You arrive from it':'They cross, but one-way signs stop the turn';
  return`<li><button data-n="${n}">${esc(D.names[n])}<small>${way}${m>20?`, by ${km(m)} of unnamed path`:m?', a few metres apart':''}${at.length?`, junction${at.length>1?'s':''} ${at.join(', ')}`:''}</small></button></li>`});
 c.innerHTML=`<h2>${esc(D.names[pick])}</h2><p>${!rated?'':levels(pick).map(d=>chip(d)+level(d)[0]).join('<br>')+'<br>'}${rows.length?`Connects to ${rows.length} ${kind}${rows.length>1?'s':''}`:`Doesn't connect to any other named ${kind} here`}</p><button id="go">Ride from here</button><button id="root">Start the tree here</button><button id="tomap">Show on the map</button><ul>${rows.join('')}</ul>${mode==='mesh'||mode==='chord'?further():''}`;
 $('go').onclick=()=>show('ride');$('root').onclick=()=>{show('tree');plant(pick);fitTree()};$('tomap').onclick=()=>{const p=pick;show('map');sel=spot=null;card();fit(E.filter(e=>e.n===p).flatMap(e=>e.p))};
 c.querySelectorAll('ul button').forEach(b=>b.onclick=()=>choose(+b.dataset.n))}
function rides(c){const k=next(pick);c.innerHTML=`<h2>${esc(D.names[pick])}</h2><p>${k.length?`From here you can ride onto ${k.length} ${kind}${k.length>1?'s':''}. ${mode==='sun'?'They make the first ring, and each ring further out is one more turn.':'The last column is where each of those goes next.'}`:`No named ${kind} to ride onto from here.`} Click any name to ride on.</p>${mode==='sun'?`<p>Fainter ${kind}s can be reached in fewer turns another way. A pink edge marks one that only leads back to the ${kind} before it.</p>`:''}${trip.length?`<button id="back">Back to ${esc(D.names[trip.at(-1)])}</button>`:''}<button id="tomap">Show on the map</button><ul>${k.map(n=>{const l=onto(pick,n),at=meet.get(pick+'>'+n)||[l.no];return`<li><button data-n="${n}">${esc(D.names[n])}<small>Junction${at.length>1?'s':''} ${at.join(', ')}${l.m>20?`, by ${km(l.m)} of unnamed path`:l.m>1?', a few metres apart':''}</small></button></li>`}).join('')}</ul>`;
 if(trip.length)$('back').onclick=()=>(mode==='sun'?go:ride)(trip.pop(),1);$('tomap').onclick=()=>{show('map');sel=spot=null;card();fit(E.filter(e=>e.n===pick).flatMap(e=>e.p))};
 c.querySelectorAll('ul button').forEach(b=>b.onclick=()=>(mode==='sun'?go:ride)(+b.dataset.n))}
function card(){const c=$('card');if(mode==='ride'||mode==='sun')return rides(c);if(mode==='ridge')return ridgeCard(c);if(mode==='tube'&&plotting&&!wait)return plotCard(c);if(mode==='tube'&&(wait||stop||!pick))return tubes(c);if(mode!=='map')return trees(c);
 if(sel){c.innerHTML=`<h2>Junction ${sel.no}</h2>${hub(sel)}<p><code>${pos(sel.ll)}</code></p>`;return}
 if(spot){const p=pos(ll(...spot));c.innerHTML=`<h2>This spot</h2><p><code id="txt">${p}</code></p><button id="haz">Copy for features.csv</button><button id="st">Segment starts here</button>${from?'<button id="en">Copy segment to here</button>':''}`;
  $('haz').onclick=e=>{$('txt').textContent=p+',Label';copy(e.target,p+',Label')};$('st').onclick=()=>{from=spot;card();draw()};
  if(from)$('en').onclick=e=>{const s='Name,'+pos(ll(...from))+','+p;$('txt').textContent=s;copy(e.target,s)};return}
 c.innerHTML=`<p>Click a junction to see it as the bike computer shows it, or anywhere else to get coordinates.</p>${land?`<p>Contour lines are ${D.land.step} m apart, with a heavier one every ${D.land.step*5} m. The finer ones appear as you zoom in. The land here runs from ${D.land.low} to ${D.land.high} m above sea level.</p>${D.land.rough>.005?`<p>${roughly(D.land.rough)}</p>`:''}${licence}`:''}`}
function choose(n){if(mode==='ride')return ride(n);if(mode==='sun')return go(n);pick=pick===n?0:n;document.querySelectorAll('#list button').forEach(b=>{b.classList.toggle('on',+b.dataset.n===pick);b.setAttribute('aria-pressed',+b.dataset.n===pick)});if(mode==='ridge'){const i=rows.findIndex(r=>r.n===pick),y=oy+i*ROWH*z;if(i>=0&&(y<top0()+50||y>H-80))oy+=H/2-y;card();draw()}else if(mode==='chord'){hover=0;band=null;card();draw()}else if(mode==='mesh'){hover=0;if(pick){const d=mesh.at.get(pick),x=d.x*z+ox,y=d.y*z+oy;if(x<40||x>W-40)ox+=W/2-x;if(y<80||y>H-60)oy+=H/2-y}card();draw()}else if(mode==='tube'){stop=null;if(pick&&vast){const old=tube;dig();if(tube!==old){fitTube();kept=[z,ox,oy]}}if(plotting){sheet=null;card();return}const t=pick&&tube.words.find(t=>t.n===pick);if(t){const x=t.x*z+ox,y=t.y*z+oy;if(x<20||x>W-120)ox+=W*.4-x;if(y<70||y>H-60)oy+=H/2-y}card();draw()}else if(mode==='tree'){if(pick){const t=T[pick],x=t.x*z+ox,y=t.y*z+oy;if(x<20||x>W-150)ox+=W*.4-x;if(y<70||y>H-60)oy+=H/2-y}card();draw()}else if(pick)fit(E.filter(e=>e.n===pick).flatMap(e=>e.p));else draw()}
function list(){const q=bare($('find').value);$('list').innerHTML=Object.keys(tot).map(Number).filter(n=>bare(D.names[n]).includes(q)).sort((a,b)=>D.names[a].localeCompare(D.names[b],'en',{numeric:true})).map(n=>`<button data-n="${n}" class="${n===pick?'on':''}" aria-pressed="${n===pick}"><span>${badge(n)}${esc(D.names[n])}</span><span>${mode==='ridge'&&rise(n)?Math.round(rise(n).up)+' m up':km(tot[n])}</span></button>`).join('')||`<p>No ${kind} matches that.</p>`}
$('list').onclick=e=>{const b=e.target.closest('button');if(b)choose(+b.dataset.n)};$('find').oninput=list;
const zoom=(f,x=W/2,y=H/2)=>{const n=Math.max(mode==='tube'?.8:.02,Math.min(mode==='tube'?70:12,z*f));ox=x-(x-ox)*n/z;oy=y-(y-oy)*n/z;z=n;draw()};
$('in').onclick=()=>zoom(1.6);$('out').onclick=()=>zoom(1/1.6);$('fit').onclick=()=>mode==='tree'?fitTree():mode==='ride'?fitRide():mode==='tube'?plotting?fitSheet():fitTube():mode==='mesh'?fitMesh():mode==='chord'?fitChord():mode==='sun'?fitSun():mode==='ridge'?fitRidge(z>.99&&rows.length*ROWH>H-200):fit(all);
$('v-tree').onclick=()=>show('tree');$('v-mesh').onclick=()=>show('mesh');$('v-ride').onclick=()=>show('ride');$('v-ridge').onclick=()=>show('ridge');$('sort').onchange=()=>{stack();fitRidge();card()};$('same').onchange=()=>fitRidge();$('v-sun').onclick=()=>show('sun');$('v-chord').onclick=()=>show('chord');$('v-plot').onclick=()=>{if(plotting)return endPlot();plotting=1;sheet=null;kept=[z,ox,oy];plotter.names=tube!==total||!vast;legend();card()};$('every').onchange=()=>{const go=()=>{wait=0;stop=null;plotter.names=!$('every').checked;delete saved.tube;if(!$('every').checked)tube=null;dig();fitTube();kept=[z,ox,oy];sheet=null;card()};if($('every').checked&&!total){wait=1;draw();card();setTimeout(go,80)}else go()};
$('v-tube').onclick=()=>show('tube');$('v-map').onclick=()=>show('map');$('extra').onchange=$('topo').onchange=draw;
cv.addEventListener('wheel',e=>{e.preventDefault();if(mode==='ridge'&&!e.ctrlKey){oy-=e.deltaY;ox-=e.deltaX;poke=null;draw();return}zoom(Math.exp(-e.deltaY*.0015),e.offsetX,e.offsetY)},{passive:false});
const P=new Map;let moved=0;
cv.onpointerdown=e=>{cv.setPointerCapture(e.pointerId);P.set(e.pointerId,[e.offsetX,e.offsetY]);if(P.size===1){moved=0;const d=mode==='mesh'&&dotAt(e.offsetX,e.offsetY);drag=d?{d}:null}else drag=null};
cv.onpointerleave=()=>{if(hover||band||ray||poke){hover=0;band=ray=poke=null;draw()}};
cv.onpointermove=e=>{const o=P.get(e.pointerId);if(!o){if(mode==='ridge'&&e.pointerType==='mouse'){const h=ridgeAt(e.offsetX,e.offsetY);cv.style.cursor=h?'pointer':'';poke=h?.u?h:null;draw()}
 if(mode==='sun'&&e.pointerType==='mouse'&&!turn){const h=sunAt(e.offsetX,e.offsetY);cv.style.cursor=h&&(h.d||trip.length)?'pointer':'';const r=h?.d?h:null;if(r!==ray){ray=r;draw()}}
 if(mode==='chord'&&e.pointerType==='mouse'){const h=chordAt(e.offsetX,e.offsetY),n=h.arc?.n||0,b=h.pair||null;cv.style.cursor=n?'pointer':'';if(n!==hover||b!==band){hover=n;band=b;draw()}}
 if(mode==='mesh'&&e.pointerType==='mouse'){const h=dotAt(e.offsetX,e.offsetY)?.n||0;cv.style.cursor=h?'pointer':'';if(h!==hover){hover=h;draw()}}return}const n=[e.offsetX,e.offsetY];
 if(drag&&P.size===1){moved+=Math.hypot(n[0]-o[0],n[1]-o[1]);P.set(e.pointerId,n);if(moved>5){drag.d.x=(n[0]-ox)/z;drag.d.y=(n[1]-oy)/z;heat=Math.max(heat,still?0:.25);settle()}draw();return}if(P.size===1){ox+=n[0]-o[0];oy+=n[1]-o[1]}else{const t=[...P].find(([i])=>i!==e.pointerId)[1];zoom(Math.hypot(n[0]-t[0],n[1]-t[1])/(Math.hypot(o[0]-t[0],o[1]-t[1])||1),t[0],t[1]);moved=9}moved+=Math.hypot(n[0]-o[0],n[1]-o[1]);P.set(e.pointerId,n);draw()};
cv.onpointercancel=e=>{P.delete(e.pointerId);drag=null};
cv.onpointerup=e=>{P.delete(e.pointerId);drag=null;if(moved>5)return;
 if(mode==='ridge'){const h=ridgeAt(e.offsetX,e.offsetY);if(h){choose(h.r.n);if(e.pointerType!=='mouse')poke=pick&&h.u?h:null}else if(pick)choose(pick);return}
 if(mode==='sun'){if(turn)return;const h=sunAt(e.offsetX,e.offsetY);if(h?.d){ray=h;go(h.n)}else if(h&&trip.length)go(trip.pop(),1);return}
 if(mode==='chord'){const h=chordAt(e.offsetX,e.offsetY);if(h.arc)choose(h.arc.n);else if(h.pair&&e.pointerType!=='mouse'){band=band===h.pair?null:h.pair;draw()}else if(pick)choose(pick);return}
 if(mode==='mesh'){const d=dotAt(e.offsetX,e.offsetY);if(d||pick)choose(d?d.n:pick);return}
 if(mode==="tube"){if(plotting)return;const x=(e.offsetX-ox)/z,y=(e.offsetY-oy)/z,r=Math.max(.45,9/z);const s=tube.stops.find(s=>Math.hypot(s.x-x,s.y-y)<r);if(s){if(pick)choose(pick);stop=s===stop?null:s;card();draw();return}
  let hit=0,d=r;for(const w of tube.words)if(x>w.x&&x<w.x+w.w&&Math.abs(y-w.y)<.5)hit=w.n;if(!hit)for(const l of tube.lines)if(l.n)for(let i=1;i<l.pts.length;i++){const[a,b]=[l.pts[i-1],l.pts[i]],u=b[0]-a[0],v=b[1]-a[1],t=Math.max(0,Math.min(1,((x-a[0])*u+(y-a[1])*v)/(u*u+v*v||1))),q=Math.hypot(a[0]+u*t-x,a[1]+v*t-y);if(q<d){d=q;hit=l.n}}
  if(hit||pick)choose(hit||pick);else{stop=null;card();draw()}return}
 if(mode==="ride"){const r=Q.find(r=>{const X=r.x*z+ox,Y=r.y*z+oy;return e.offsetX>X-14&&e.offsetX<X+14+r.w&&Math.abs(e.offsetY-Y)<Math.max(9,ROW*z/2)});if(r&&r.d)ride(r.n);return}
 if(mode==="tree"){let hit=0;for(const n in T){const X=T[n].x*z+ox,Y=T[n].y*z+oy;if(e.offsetX>X-14&&e.offsetX<X+14+T[n].w&&Math.abs(e.offsetY-Y)<Math.max(10,ROW*z/2))hit=+n}if(hit||pick)choose(hit||pick);return}
 const x=(e.offsetX-ox)/z,y=(e.offsetY-oy)/z;let b=null,d=14/z;for(const n of J){const q=Math.hypot(n.at[0]-x,n.at[1]-y);if(q<d){d=q;b=n}}sel=b;spot=b?null:[x,y];card();draw()};
// Phones can shrink the details to a bar. It stays that way on the next map
function fold(on){document.body.classList.toggle('folded',on);$('fold').textContent=on?'Show':'Hide';$('fold').setAttribute('aria-label',(on?'Show':'Hide')+' the details');$('fold').setAttribute('aria-expanded',!on);try{localStorage.setItem('trail-details',on?'hidden':'shown')}catch{}}
$('fold').onclick=()=>fold(!document.body.classList.contains('folded'));try{if(localStorage.getItem('trail-details')==='hidden')fold(true)}catch{}
let first=1;const ro=new ResizeObserver(()=>{const r=devicePixelRatio||1;if(!first&&mode!=='ridge'){ox+=(cv.clientWidth-W)/2;oy+=(cv.clientHeight-H)/2}W=cv.clientWidth;H=cv.clientHeight;cv.width=W*r;cv.height=H*r;if(first){first=0;fit(main);if(D.roads){$('v-map').setAttribute('aria-pressed',true);$('loops').hidden=true;$('ground').hidden=!land}else{show('tree');delete saved.map;const v=$('v-'+asked);if(v&&!v.hidden&&asked!=='plot'&&asked!=='tree')show(asked)}legend()}else draw()});ro.observe(cv);
recolour(scheme);$('levels').innerHTML=[...new Set(E.filter(e=>e.n).map(e=>e.d??-1))].sort((a,b)=>(a<0)-(b<0)||a-b).map(d=>`<li>${chip(d)}${level(d)[0]}</li>`).join('');
sel=J.reduce((a,b)=>{const c=n=>new Set(n.ways.map(w=>E[w[0]].n).filter(Boolean)).size;return c(b)>c(a)?b:a});list();card();document.fonts?.load('600 17px "Barlow Condensed"').then(()=>{plant(0);if(mode==='tree')fitTree();else if(mode==='ride'){plan();fitRide()}else if(mode==='tube'){tube=total=null;dig();fitTube()}else if(mode==='mesh'){mesh=null;weave();fitMesh();settle()}else if(mode==='chord'){ring=null;bend();fitChord()}else if(mode==='sun')fitSun();else if(mode==='ridge')fitRidge();else draw()},draw)
}
// Loads a trail system and makes the title a menu of the others. The list comes from maps.js.
{
const inside=document.getElementById('data'),maps=window.TRAIL_MAPS||[];
// map.html?map=hydrocut on a computer, or /experiments/trailmaps/hydrocut on the website
const local=/\/map\.html$/.test(location.pathname),to=s=>local?'map.html?map='+s:s,home=local?'index.html':'../trailmaps';
const slug=local?new URLSearchParams(location.search).get('map')||maps[0]?.slug:decodeURIComponent(location.pathname.split('/').pop());
const lost=t=>{const w=document.getElementById('wait');w.textContent=t+' ';const a=document.createElement('a');a.href=home;a.textContent='See all the maps';w.append(a)};
function menu(){const h=document.getElementById('title'),pick=document.createElement('select');
 pick.setAttribute('aria-label','Trail system');pick.append(...maps.map(m=>new Option(m.title,m.slug)),new Option('See all the maps…',''));
 const now=()=>pick.value=slug;now();addEventListener('pageshow',now); // the Back button can bring back the other choice
 pick.onchange=()=>{location.href=pick.value?to(pick.value)+location.hash:home};
 h.className='menu';h.append(pick)}
if(inside)drawMap(JSON.parse(inside.textContent)); // a page that works by itself, with its trails inside
else if(!maps.some(m=>m.slug===slug))lost("There's no map here with that name.");
else{const file=document.createElement('script');file.src='data/'+slug+'.js';
 file.onload=()=>{drawMap(window.TRAIL_DATA);menu()};file.onerror=()=>lost("This map didn't load.");document.head.append(file)}
}
