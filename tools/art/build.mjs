// Rebuild only the vector sprites. ui/main.json owns placement and bindings.
// The cub and voice frames are rendered separately by tools/bear/render.sh.
import {readFileSync} from 'node:fs';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {dirname, resolve} from 'node:path';
const root=dirname(fileURLToPath(import.meta.url));
const ui=resolve(root,'../../components/app_hello/ui');
const source=name=>readFileSync(resolve(root,name+'.svg'),'utf8');
const home=source('home'), dialog=source('dialogue'), player=source('player');
const defs=svg=>svg.match(/<defs>[\s\S]*?<\/defs>/)[0];
const section=(svg,from,to)=>{
    const i=svg.indexOf(from), j=svg.indexOf(to,i+from.length);
    if(i<0 || j<0) throw new Error(from);
    return svg.slice(i,j);
};
function sprite(name,width,height,body,origin='0 0',library=dialog) {
    const svg='<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="'+width+'" height="'+height+'" viewBox="'+origin+' '+width+' '+height+'" stroke-linejoin="round" stroke-linecap="round">'+defs(library)+body+'</svg>';
    execFileSync('rsvg-convert',['-o',resolve(ui,'art/'+name+'.png')],{input:svg});
}
const parts=home.split(/\n(?=<g transform="translate\()/);
const groups=parts.slice(1);
if(groups.length!==5) throw new Error('Home icons');
for(const [i,name] of ['television','headset','voice','microphone'].entries()){
    const x=12+(i%2)*233,y=12+Math.floor(i/2)*233;
    const tile=home.match(/<rect x="[^"]+" y="[^"]+" width="223"[^>]+>/g)[i];
    sprite(name,223,223,'<rect width="480" height="480" fill="#fff8e7"/>'+tile+groups[i],x+' '+y,home);
}
sprite('house',96,96,'<use xlink:href="#house"/>','15 15');
for(const [name,d] of [['pause','M50 44V92M86 44V92'],['play','M52 44L91 68L52 92Z']]){
    sprite(name,136,136,'<circle cx="68" cy="68" r="66" fill="#283b62"/><path stroke="#fff9e9" fill="#fff9e9" stroke-width="'+(name==='play'?9:19)+'" d="'+d+'"/>');
}
// Separate image resources prevent a stale movie canvas appearing in the voice page.
sprite('portrait',480,480,'<rect width="480" height="480" fill="#ffdb98"/>');
sprite('film',480,480,'<rect width="480" height="480" fill="#193149"/>');
sprite('music',268,268,section(player,'<circle cx="240" cy="174"','<use xlink:href="#spark"'),'106 40',player);
sprite('wave',308,264,section(dialog,'<circle cx="240" cy="187"','<use xlink:href="#spark"'),'86 55');
sprite('mic',286,276,section(dialog,'<circle cx="240" cy="221"','<rect x="133"'),'97 83');
