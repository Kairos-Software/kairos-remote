import {once} from 'node:events'
import {api} from './registry.mjs'
export async function serve(pool){
 const server=api(pool)
 server.listen(0,'127.0.0.1',1024)
 await once(server,'listening')
 return server
}
export async function lookup(server,key){
 let response
 const timeout=AbortSignal.timeout(15000)
 for(let attempt=0;attempt<5;attempt++){
  try{
   response=await fetch('http://127.0.0.1:'+server.address().port+'/v1/device',{
  method:'POST',headers:{Authorization:'Bearer '+key},redirect:'error',signal:timeout
 })
   break
  }catch(error){
   if(attempt===4||error.cause?.code!=="ECONNREFUSED")throw error
   await new Promise(resolve=>setTimeout(resolve,100*(2**attempt)+Math.random()*300))
  }
 }
 if(!response.ok)throw Error('Registro no disponible: '+response.status)
 const {code}=await response.json()
 if(!Number.isInteger(code)||code<100000000||code>999999999)throw Error('ID inválido')
 return code
}


