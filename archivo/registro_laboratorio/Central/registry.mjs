import {randomInt,randomBytes,randomUUID,createHash} from 'node:crypto'
import {createServer} from 'node:http'
const digest=token=>createHash('sha256').update(token).digest()
export const token=()=>randomBytes(32).toString('hex')
// Solo administración local. La API nunca recibe el ID que se desea reservar.
export async function provision(db,secret,id=randomUUID()){
 await db.query('INSERT INTO kairos.installations(id,token_hash) VALUES($1,$2)',[id,digest(secret)])
 return id
}
function draw(){
 let n
 do n=randomInt(100000000,1000000000)
 while([563192748,842593271,273186429].includes(n))
 return n
}
export async function reserve(pool,secret,next=draw){
 const db=await pool.connect()
 try{
  await db.query('BEGIN')
  const {rows:[device]}=await db.query('SELECT id FROM kairos.installations WHERE token_hash=$1 AND disabled_at IS NULL FOR UPDATE',[digest(secret)])
  if(!device){await db.query('ROLLBACK');return null}
  const {rows:[existing]}=await db.query('SELECT code FROM kairos.reservations WHERE installation_id=$1',[device.id])
  let code=existing?.code
  for(let i=0;!code && i<64;i++){
   const result=await db.query('INSERT INTO kairos.reservations(installation_id,code) VALUES($1,$2) ON CONFLICT(code) DO NOTHING RETURNING code',[device.id,next()])
   code=result.rows[0]?.code
  }
  if(!code)throw Error('Sin reserva disponible')
  await db.query('COMMIT')
  return code
 }catch(e){await db.query('ROLLBACK');throw e}
 finally{db.release()}
}
export function api(pool){
 return createServer(async(req,res)=>{
  function send(status,data={}){
   res.writeHead(status,{'Content-Type':'application/json','Cache-Control':'no-store'})
   res.end(JSON.stringify(data))
  }
  if(req.method!=='POST'||req.url!=='/v1/device')return send(404)
  const key=/^Bearer ([a-f0-9]{64})$/.exec(req.headers.authorization||'')?.[1]
  if(!key)return send(401)
  try{
   const code=await reserve(pool,key)
   if(!code)return send(403)
   send(200,{code})
  }catch{send(503)}
 })
}
export async function resolveActive(db,code){
 if(!Number.isInteger(code)||code<100000000||code>999999999)return null
 const {rows}=await db.query('SELECT installation_id FROM kairos.active_devices WHERE code=$1',[code])
 return rows[0]?.installation_id??null
}
