import {execFileSync} from 'node:child_process'
import {existsSync,writeFileSync,readFileSync,mkdirSync} from 'node:fs'
import {join} from 'node:path'
import pg from 'pg'
import {token} from './registry.mjs'
const home=join(process.env.LOCALAPPDATA,'KairosRemote','lab')
const bin=join(home,'node_modules','@embedded-postgres','windows-x64','native','bin')
const cluster=join(home,'data')
const pwd=join(home,'admin.secret')
export const deviceFile=join(home,'device.secret')
const run=(cmd,args)=>execFileSync(join(bin,cmd+'.exe'),args,{windowsHide:true,stdio:'inherit'})
export function start(){
 mkdirSync(home,{recursive:true})
 if(!existsSync(cluster)){
  if(existsSync(deviceFile))throw Error('Falta la base, restaurar respaldo')
  if(!existsSync(pwd))writeFileSync(pwd,token(),{flag:'wx'})
  run('initdb',['-D',cluster,'-U','kr_admin','--pwfile='+pwd,'-A','scram-sha-256','--encoding=UTF8','--locale=C'])
 }
 run('pg_ctl',['-D',cluster,'-l',join(home,'postgres.log'),'-o','-h 127.0.0.1 -p 55439','-w','start'])
}
export function stop(){run('pg_ctl',['-D',cluster,'-m','fast','-w','stop'])}
export function pool(database='postgres'){
 return new pg.Pool({host:'127.0.0.1',port:55439,user:'kr_admin',database,password:readFileSync(pwd,'utf8').trim(),connectionTimeoutMillis:8000})
}
export async function migrate(db){
 await db.query(readFileSync(new URL('./schema.sql',import.meta.url),'utf8'))
}
