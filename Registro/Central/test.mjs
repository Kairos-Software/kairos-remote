import assert from 'node:assert/strict'
import {start,stop,pool,migrate} from './lab.mjs'
import {serve,lookup} from './client.mjs'
import {provision,token,reserve,resolveActive} from './registry.mjs'
const name='test_'+token().slice(0,16)
let admin,db,server,running=false
try{
 start();running=true
 admin=pool()
 await admin.query('CREATE DATABASE '+name)
 db=pool(name)
 await migrate(db);await migrate(db)
 server=await serve(db)
 const keys=Array.from({length:100},()=>token())
 const ids=await Promise.all(keys.map(k=>provision(db,k)))
 const batch=keys.flatMap(k=>[k,k,k]),results=[]
 for(let i=0;i<batch.length;i+=300)results.push(...await Promise.all(batch.slice(i,i+300).map(k=>lookup(server,k))))
 const codes=results.filter((_,i)=>i%3===0)
 assert.equal(new Set(codes).size,100)
 assert.deepEqual(results,codes.flatMap(c=>[c,c,c]))
 await assert.rejects(lookup(server,token()),/403/)
 await assert.rejects(lookup(server,'bad'),/401/)
 await db.query('UPDATE kairos.installations SET disabled_at=now() WHERE id=$1',[ids[0]])
 await assert.rejects(lookup(server,keys[0]),/403/)
 await assert.rejects(db.query('DELETE FROM kairos.reservations'),/permanentes/)
 await assert.rejects(db.query('UPDATE kairos.reservations SET code=code'),/permanentes/)
 assert.equal(await resolveActive(db,codes[0]),null)
 assert.equal(await resolveActive(db,codes[1]),ids[1])
 assert.equal(await resolveActive(db,1),null)
 const extra=token()
 await provision(db,extra)
 await assert.rejects(reserve(db,extra,()=>codes[0]),/Sin reserva/)
 let free=123456789
 while(codes.includes(free))free++
 const queue=[codes[0],codes[1],free]
 assert.equal(await reserve(db,extra,()=>queue.shift()),free)
 await db.end();await admin.end()
 await assert.rejects(lookup(server,keys[1]),/503/)
 server.close()
 stop();running=false
 start();running=true
 admin=pool();db=pool(name)
 server=await serve(db)
 assert.equal(await lookup(server,keys[1]),codes[1])
 assert.equal((await db.query('SELECT count(*) FROM kairos.reservations')).rows[0].count,'101')
 console.log('OK: 300 solicitudes / 100 identidades, 401/403, baja, reservas, colisiones, 503 y reinicio')
}finally{
 server?.close()
 if(db&&!db.ended)await db.end()
 if(admin&&!admin.ended){
  await admin.query('DROP DATABASE IF EXISTS '+name)
  await admin.end()
 }
 if(running)stop()
}



