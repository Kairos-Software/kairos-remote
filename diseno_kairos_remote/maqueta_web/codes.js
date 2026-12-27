// Solo invitaciones simuladas. El código estable llega del lanzador.
const deviceCode=location.hash.match(/^#(?:device|lab)=([1-9][0-9]{8})$/)?.[1]
function invitation(){
 show('Invitación temporal','<p>Solo para la demo. El código fijo del dispositivo se conserva.</p><strong></strong><button class="primary" id="newInvite">Renovar invitación</button>')
 const paint=()=>{modal.querySelector('strong').textContent=fmt(invite)}
 paint()
 $('#newInvite').onclick=()=>{invite=random();paint()}
}
function random(){
 const key='kairos-issued-v1'
 const issued=JSON.parse(localStorage.getItem(key)||'[]')
 const used=new Set([deviceCode,...issued,...state.items.map(item=>item[1])])
 const value=new Uint32Array(1)
 let id
 do{
   crypto.getRandomValues(value)
   id=String(100000000+value[0]%900000000)
 }while(value[0]>=3600000000||used.has(id))
 localStorage.setItem(key,JSON.stringify([...issued.slice(-9999),id]))
 return id
}

if(deviceCode && location.hash.startsWith('#lab='))document.querySelector('.status').textContent='ID de laboratorio'
