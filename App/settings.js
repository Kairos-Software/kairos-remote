const groups=[
 ['General','sliders-horizontal','Simular inicio',[
 ['language','Idioma','Vista previa del saludo.',['Español','English','Português']],
 ['boot','Iniciar con Windows','Simula el inicio automático.',false],
 ['tray','Minimizar a la bandeja','Simula el cierre de la ventana.',true]]],
 ['Apariencia','palette','Ver ejemplo',[
 ['compact','Tamaño de la lista','Recientes y favoritos.',['Normal','Compacto']],
 ['accent','Color de acento','Botones e indicadores.',['Cian','Azul']],
 ['motion','Animaciones','Movimiento de botones.',true]]],
 ['Seguridad','shield-check','Probar solicitud',[
 ['permissions','Permiso de sesión','Siempre requiere aceptación.',['Solo ver','Ver y controlar']],
 ['confirm','Confirmación adicional','Pide un segundo paso al aceptar.',false],
 ['block','Bloquear solicitudes','Rechaza solicitudes entrantes simuladas.',false]]],
 ['Privacidad','lock-keyhole','Ver código',[
 ['hide','Ocultar mi código','Pulsa los puntos para verlo.',false],
 ['rotate','Renovar invitación','Al terminar, cambia solo la invitación temporal.',true],
 ['history','Guardar recientes','Añade los equipos tras cada simulación.',true]]],
 ['Pantalla','monitor','Previsualizar',[
 ['resolution','Resolución','Tamaño de pantalla remota.',['Original','1920 × 1080','1280 × 720','1024 × 768']],
 ['quality','Calidad','Perfil de imagen.',['Equilibrada','Alta','Ahorro']],
 ['fps','Fotogramas por segundo','Límite de la simulación.',['30 FPS','15 FPS','60 FPS']],
 ['fit','Ajustar a la ventana','Conserva las proporciones.',true]]],
 ['Audio','volume-2','Probar audio',[
 ['sound','Audio remoto','Reproduce un tono de ejemplo.',true],
 ['mic','Micrófono','Simula el envío de voz sin grabar.',false],
 ['alerts','Notificaciones','Aviso sonoro de prueba.',true]]],
 ['Conexión','network','Simular conexión',[
 ['route','Ruta preferida','En automático se intenta primero la directa.',['Automática','Directa P2P','Relay VPS']],
 ['adaptive','Calidad adaptativa','Reduce calidad si empeora la red.',true],
 ['unstable','Simular red limitada','Prueba con la ruta directa no disponible.',false]]],
 ['Transferencias','folder-down','Simular recepción',[
 ['destination','Carpeta de destino','Ubicación de ejemplo.',['Descargas','Documentos','Escritorio']],
 ['ask','Confirmar recepción','Pregunta antes de aceptar un archivo ficticio.',true]]],
 ['Actualizaciones','download','Buscar actualizaciones',[
 ['autoCheck','Comprobar al iniciar','Muestra un aviso local al abrir la demo.',false],
 ['channel','Canal de prueba','Usa un catálogo ficticio.',['Estable','Beta']]]],
 ['Acerca de','info','Información técnica',[]]
]
const defaults=Object.fromEntries(groups.flatMap(g=>g[3].map(([k,,,v])=>[k,k==='compact'?false:Array.isArray(v)?v[0]:v])))
state={...defaults,...state}
let category=0
function theme(){
 document.body.classList.toggle('blue',state.accent==='Azul')
 document.body.classList.toggle('still',!state.motion)
 document.body.classList.toggle('compact',state.compact)
}
function option([key,title,desc,v]){
 const choices=Array.isArray(v)
 const control=choices?'<select name="'+key+'">'+v.map((x,j)=>'<option '+((key==='compact'?Number(state.compact)===j:state[key]===x)?'selected':'')+'>'+x+'</option>').join('')+'</select>':'<input type="checkbox" role="switch" name="'+key+'" '+(state[key]?'checked':'')+'>'
 return '<label><span>'+title+'<small>'+desc+'</small></span>'+control+'</label>'
}
function settings(n=category){
 category=n
 const [title,symbol,action,fields]=groups[n]
 const tabs=groups.map(([t,s],j)=>`<button aria-pressed="${j===n}" onclick="settings(${j})">${icon(s)}${t}</button>`).join('')
 main.innerHTML=`<div class="row head"><h1>Ajustes</h1><span></span><small>${icon('check')} Guardado local automático</small></div>
 <div class="cards prefs hub"><nav>${tabs}</nav>
 <article><h2><b>${icon(symbol)}</b>${title}</h2>
 ${fields.map(option).join('')||'<div class="brandInfo"><img src="../Diseno/Marca/Logo.svg" alt="Kairos Remote"><p>Grupo Kairos · Kairos Software<br>Versión de demostración 0.1.0</p></div>'}
 <div class="testbar"><small>${[1,3,9].includes(n)?'Preferencias locales':'Simulación local · Sin cambios en el sistema'}</small><button class="primary" id="test">${action} ${icon('arrow-right')}</button></div></article></div>
 <div class="row actions"><button class="link" id="reset">${icon('refresh-cw')}Restablecer ajustes</button><span></span><button class="link" onclick="render(0)">Volver al inicio ${icon('arrow-right')}</button></div>`
 $('.prefs').onchange=e=>{
 const el=e.target
 state[el.name]=el.name==='compact'?!!el.selectedIndex:el.type==='checkbox'?el.checked:el.value
 save();theme()
 }
 $('#test').onclick=preview
 $('#reset').onclick=()=>{
 show('Restablecer ajustes','<p>Se recuperarán los valores iniciales. Tus equipos y favoritos se conservarán.</p><button class="primary" id="confirmReset">Restablecer</button>')
 $('#confirmReset').onclick=()=>{Object.assign(state,defaults);save();modal.close();render(3)}
 }
}
function route(){
 if(state.route==='Automática')return state.unstable?'Relay VPS':'Directa P2P'
 if(state.unstable&&state.route==='Directa P2P')return 'Ruta directa no disponible'
 return state.route
}
function sessionSummary(){
 return [route(),state.adaptive&&state.unstable?'Ahorro':state.quality,state.fps].join(' · ')
}
function updates(){return state.channel==='Beta'?'Versión de prueba 0.2.0-beta disponible':'Versión estable 0.1.0 al día'}
function preview(){
 const s=state
 const report=(text,extra='')=>show(groups[category][0]+' · Demo','<p>'+text+'</p>'+extra)
 const action=(title,fn)=>{modal.insertAdjacentHTML('beforeend','<button id="next" class="primary">'+title+'</button>');$('#next').onclick=fn}
 switch(category){
 case 0:
 report(({Español:'Bienvenido',English:'Welcome',Português:'Bem-vindo'})[s.language]+' · Kairos Remote<br>Inicio '+(s.boot?'automático':'manual')+'<br>Al cerrar '+(s.tray?'se minimizaría a la bandeja.':'saldría de la aplicación.'))
 break
 case 1:report(s.accent+' · '+(s.motion?'Con movimiento':'Sin movimiento'),'<div class="device">'+icon('monitor')+'Oficina principal</div>');action('Volver',()=>modal.close());break
 case 2:
 if(s.block)return report('Solicitud bloqueada antes de iniciar la sesión.')
 report('Oficina principal solicita acceso.<br>Permiso solicitado · '+s.permissions)
 const allow=()=>report('Permiso simulado · '+s.permissions+'. No se comparte la pantalla.')
 action('Aceptar',()=>{if(!s.confirm)return allow();report('¿Confirmas el permiso solicitado?');action('Confirmar',allow)})
 modal.insertAdjacentHTML('beforeend','<button onclick="modal.close();toast(\'Solicitud rechazada\')">Rechazar</button>')
 break
 case 3:report('Código fijo del dispositivo','<strong></strong>');displayCode();action('Ver invitación temporal',invitation);break
 case 4:
 report(s.resolution+' · '+s.quality+' · '+s.fps+'<br>Vista ilustrativa, sin vídeo real.','<div class="screen"><div style="aspect-ratio:'+(s.resolution==='1024 × 768'?'4/3':'16/9')+';width:'+(s.fit?'100%':'135%')+';filter:blur('+({Alta:0,Equilibrada:0.35,Ahorro:1.4})[s.quality]+'px)"><img src="../Diseno/Marca/Logo.svg" alt="Kairos Remote"></div></div>');break
 case 5:
 report('Micrófono '+(s.mic?'simulado':'desactivado')+' · Sin captura de voz.<br>Audio remoto '+(s.sound?'activo':'silenciado')+' · Avisos '+(s.alerts?'activos':'silenciados'))
 if(s.sound||s.alerts){
 const ctx=new AudioContext()
 for(const [enabled,hz,delay] of [[s.sound,440,0],[s.alerts,880,.38]])if(enabled){
 const o=ctx.createOscillator(),gain=ctx.createGain(),t=ctx.currentTime+delay
 o.frequency.value=hz;gain.gain.setValueAtTime(.045,t);gain.gain.exponentialRampToValueAtTime(.0001,t+.25)
 o.connect(gain).connect(ctx.destination);o.start(t);o.stop(t+.26)}
 setTimeout(()=>ctx.close(),1100)}
 break
 case 6:report(sessionSummary()+'<br>Sin tráfico de red.');break
 case 7:{
 const receive=()=>report('Destino simulado · '+s.destination+'/informe.pdf<br>No se ha escrito ningún archivo.')
 if(!s.ask)return receive()
 report('¿Aceptar informe.pdf en '+s.destination+'?');action('Aceptar',receive);break}
 case 8:report(updates()+'<br>Catálogo de demostración sin descargas.');break
 case 9:report('Interfaz local HTML, CSS y JavaScript.<br>Área disponible · '+innerWidth+' × '+innerHeight+' px<br>Iconos Lucide · Sin conexión a la VPS.');break
 }
}
function displayCode(){
 const el=$('strong')
 if(!el)return
 el.textContent=state.hide?'••• ••• •••':fmt(code)
 if(state.hide){
 el.tabIndex=0;el.role='button';el.title='Mostrar u ocultar código';el.style.cursor='pointer'
 el.onclick=()=>{el.textContent=el.textContent.includes('•')?fmt(code):'••• ••• •••'}
 el.onkeydown=e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();el.click()}}
 }
}
 
if(code)render(0)
else main.innerHTML='<h1>Registro local</h1><p>Abre Kairos Remote.cmd desde la carpeta del proyecto para recuperar el código de este dispositivo.</p>'

if(state.autoCheck)toast('Demo · '+updates())
