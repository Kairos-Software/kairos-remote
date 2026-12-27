import {readFileSync,existsSync,writeFileSync} from 'node:fs'
import {spawn} from 'node:child_process'
import {resolve,join} from 'node:path'
import {pathToFileURL} from 'node:url'
import {start,stop,pool,migrate,deviceFile} from './lab.mjs'
import {token,provision} from './registry.mjs'
import {serve,lookup} from './client.mjs'

async function registerLab(){
 start()
 const db=pool()
 let server
 try{
  await migrate(db)
  if(!existsSync(deviceFile)){
   const key=token()
   await provision(db,key)
   writeFileSync(deviceFile,key,{flag:'wx'})
  }
  server=await serve(db)
  return await lookup(server,readFileSync(deviceFile,'utf8').trim())
 }finally{
  server?.close()
  await db.end()
  stop()
 }
}
const id=await registerLab()
console.log('Registro central de laboratorio verificado:',id)
if(!process.argv.includes('--check')){
 const browser=[process.env['ProgramFiles(x86)'],process.env.ProgramFiles].filter(Boolean)
  .map(folder=>join(folder,'Microsoft/Edge/Application/msedge.exe')).find(existsSync)
 if(!browser)throw Error('Se requiere Microsoft Edge para esta demo')
 const url=pathToFileURL(resolve('../../../diseno_kairos_remote/maqueta_web/index.html')).href+'#lab='+id
 spawn(browser,['--app='+url,'--start-maximized'],{detached:true,stdio:'ignore'}).unref()
}
