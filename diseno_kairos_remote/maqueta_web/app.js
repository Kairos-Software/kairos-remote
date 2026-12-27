const $=q=>document.querySelector(q),main=$('main'),modal=$('dialog')
const icon=n=>'<i aria-hidden="true">'+symbols[n]+'</i>'
const pages=['Inicio','Recientes','Favoritos','Ajustes'],icons=['house','history','star','settings']
const fmt=s=>s.match(/.{1,3}/g)?.join(' ')||''
let view=0,timer
let state=JSON.parse(localStorage.getItem('kairos-demo-v1')||'null')||{compact:false,items:[['Oficina principal','563192748',true,'monitor'],['Móvil de pruebas','842593271',false,'smartphone'],['Portátil','273186429',false,'laptop']]}
const code=deviceCode
let invite=random()
function save(){localStorage.setItem('kairos-demo-v1',JSON.stringify(state))}
function toast(t){clearTimeout(timer);$('#toast').textContent=t;$('#toast').hidden=false;timer=setTimeout(()=>$('#toast').hidden=true,2500)}
function show(title,body){modal.innerHTML='<div class="row"><h2>'+title+'</h2><span></span><button aria-label="Cerrar" onclick="modal.close()">'+icon('x')+'</button></div>'+body;modal.showModal()}
function help(){show('Prueba local','<p>Prueba con el código <em>563 192 748</em> o elige un equipo reciente. Puedes simular la aceptación o el rechazo. No se transmite la pantalla ni se contacta con ningún dispositivo.</p><button class="primary" onclick="modal.close();render(0);fill()">Probar con un ejemplo</button>')}
function fill(){$('input').value='563 192 748';$('input').focus()}
function request(id){
 if(!/^[0-9]{9}$/.test(id)||(id===code||id===invite)){toast((id===code||id===invite)?'Usa el código de otro equipo':'Introduce un código de 9 dígitos');$('input')?.focus();return}
 if(state.unstable&&state.route==='Directa P2P'){toast('Demo · Ruta directa no disponible. Prueba la ruta automática.');return}
 show('Solicitud simulada','<p>Equipo '+fmt(id)+'<br>¿Qué respuesta quieres probar?</p><button class="primary" onclick="accept(\''+id+'\')">Simular aceptación</button><button onclick="modal.close();toast(\'Solicitud rechazada en la demo\')">Simular rechazo</button>')
}
function accept(id){
 let item=state.items.find(x=>x[1]===id)||['Equipo de prueba',id,false,'monitor']
 if(state.history){state.items=[item,...state.items.filter(x=>x[1]!==id)];save()};render(view)
 modal.addEventListener('close',()=>{if(state.rotate)invite=random()},{once:true})
 show('Sesión simulada','<p>'+item[0]+' · '+fmt(id)+'<br>'+sessionSummary()+'<br>Sin transmisión de pantalla ni control remoto.</p><button class="primary" onclick="modal.close();toast(\'Simulación finalizada\')">Finalizar simulación</button>')
}
function list(){
 return state.items.filter(x=>view!==2||x[2]).slice(0,view?undefined:2).map(([name,id,fav,type])=>'<div class="device">'+icon(type)+'<span>'+name+'<small>'+fmt(id)+'</small></span><small>Demo</small><button title="'+(fav?'Quitar de':'Añadir a')+' favoritos" class="'+(fav?'fav':'')+'" onclick="star(\''+id+'\')">'+icon('star')+'</button><button title="Solicitar acceso a '+name+'" onclick="request(\''+id+'\')">'+icon('chevron-right')+'</button></div>').join('')||'<p>Marca la estrella de un equipo en Recientes para verlo aquí.</p>'
}
function star(id){let x=state.items.find(x=>x[1]===id);x[2]=!x[2];save();$('#list').innerHTML=list();toast(x[2]?'Añadido a favoritos':'Eliminado de favoritos')}
async function copyCode(){try{await navigator.clipboard.writeText(code);toast('Código copiado')}catch{show('Copia manual','<p>Selecciona el código y pulsa Ctrl+C.</p><input readonly value="'+code+'">');modal.querySelector('input').select()}}
function render(n){
 view=n;theme();document.body.classList.toggle('compact',state.compact)
 $('aside').innerHTML=pages.map((p,j)=>'<button title="'+p+'" class="'+(n===j?'on':'')+'" onclick="render('+j+')">'+icon(icons[j])+p+'</button>').join('')+'<span></span><button title="Ayuda" onclick="help()">'+icon('circle-help')+'Ayuda</button>'
 main.innerHTML='<h1>'+(n?pages[n]:'Asistencia remota')+'</h1>'
 if(n===3){settings();return}
 if(!n)main.innerHTML+='<div class="cards"><article><h2><b>'+icon('monitor-down')+'</b>Recibir asistencia</h2><p>Comparte este código con tu técnico de confianza.</p><small>Código fijo del dispositivo</small><div class="row"><strong>'+fmt(code)+'</strong><span></span><button class="copy" title="Copiar código" onclick="copyCode()">'+icon('copy')+'</button></div><button class="link renew" onclick="invitation()">'+icon('refresh-cw')+'Invitación temporal</button></article><article><h2><b>'+icon('monitor-up')+'</b>Dar asistencia</h2><p>Introduce el código del equipo al que quieres conectarte.</p><form><input inputmode="numeric" aria-label="Código del equipo" placeholder="Código del equipo" autocomplete="off"><button class="primary">Solicitar acceso '+icon('arrow-right')+'</button></form></article></div><div class="row"><h3>Equipos recientes</h3><span></span><button class="link" onclick="render(1)">Ver todos '+icon('arrow-right')+'</button></div>'
 main.innerHTML+='<div id="list">'+list()+'</div><footer>'+icon('shield-check')+'Modo de prueba · Sin conexiones reales ni acceso a la pantalla.</footer>'
 if(!n){displayCode();const input=$('input');input.oninput=()=>{input.value=fmt(input.value.replace(/\D/g,'').slice(0,9))};$('form').onsubmit=e=>{e.preventDefault();request(input.value.replaceAll(' ',''))}}
}



