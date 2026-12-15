// Standalone loopback fixture. The SSH endpoint only understands the test protocol.
// Supply an isolated installation of ssh2 via DSH_QA_MODULES. No production credentials.
import {createRequire, syncBuiltinESMExports} from 'node:module'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import fs from 'node:fs'
import {once} from 'node:events'
import {createHash,randomBytes} from 'node:crypto'
import cp from 'node:child_process'
import assert from 'node:assert/strict'
import {__test__ as plugin} from '../index.js'
const {Server,utils} = createRequire(join(process.env.DSH_QA_MODULES,'fixture.cjs'))('ssh2')
const root=fs.mkdtempSync(join(tmpdir(),'dsh-ssh-fixture-'))
const keyPath=join(root,'id'), known=join(root,'known')
const serverKey=utils.generateKeyPairSync('ed25519'), clientKey=utils.generateKeyPairSync('ed25519')
const pub=utils.parseKey(clientKey.public)
const MiB=1024**2
const remote=join(root,'fixture.bin')
let fd, writes=0, interrupt=false, interrupted=false, length=0
const hashFile=async()=>{
  const hash=createHash('sha256')
  for await (const chunk of fs.createReadStream(remote))hash.update(chunk)
  return hash.digest('hex')
}
const attrs=()=>({mode:0o100600,uid:0,gid:0,size:fs.fstatSync(fd).size,atime:1,mtime:1})
const server=new Server({hostKeys:[serverKey.private]},client=>{
  client.on('error',()=>{})
  client.on('authentication',ctx=>{
    if(ctx.method==='publickey'&&ctx.username==='fixture'&&ctx.key.data.equals(pub.getPublicSSH())&&
      (!ctx.signature || pub.verify(ctx.blob,ctx.signature)===true))ctx.accept()
    else ctx.reject()
  })
  client.on('ready',()=>client.on('session',accept=>{
    const sess=accept()
    sess.on('sftp',accept=>{
      const s=accept()
      s.on('error',()=>{})
      s.on('end',()=>s.end())
      s.on('REALPATH',id=>s.name(id,[{filename:'/',longname:'/',attrs:{}}]))
      s.on('STAT',(id,p)=>length?s.attrs(id,attrs()):s.status(id,2))
      s.on('LSTAT',id=>length?s.attrs(id,attrs()):s.status(id,2))
      s.on('FSTAT',id=>s.attrs(id,attrs()))
      s.on('OPEN',(id,p)=>{
        if(!/^\/qa\/\.dsh-upload-[a-f0-9-]+\/payload$/.test(p))return s.status(id,3)
        s.handle(id,Buffer.from('abc'))
      })
      s.on('WRITE',(id,h,offset,data)=>{
        if(offset+data.length>256*MiB)return s.status(id,4)
        if(interrupt && length>=131072){
          if(!interrupted){interrupted=true;client.end()}
          return
        }
        writes++
        fs.writeSync(fd,data,0,data.length,offset)
        length=Math.max(length,offset+data.length)
        s.status(id,0)
      })
      s.on('CLOSE',id=>s.status(id,0))
    })
    sess.on('exec',async(accept,reject,info)=>{
      const s=accept(),command=info.command
      s.on('error',()=>{})
      const send=data=>{s.write(data,()=>{s.exit(0);s.end()})}
      // Never pass a request to a shell. Only return fixture data.
      if(command.includes('dd if=') && command.includes('stamp()')){
        const offset=Number(command.match(/ skip=(\d+)/)?.[1])*MiB
        assert.equal(command,plugin.remotePosixCommand(plugin.rangeCommand('/qa/fixture.bin',offset)))
        const data=Buffer.alloc(Math.min(MiB,length-offset))
        if(data.length)assert.equal(fs.readSync(fd,data,0,data.length,offset),data.length)
        return send(Buffer.concat([Buffer.from(length+'|1|mtime|ctime\n'),data]))
      }
      if(command.includes('__DSH_UPLOAD_FILE__')){
        interrupt=false
        return send('__DSH_UPLOAD_FILE__ '+length+'\n__DSH_UPLOAD_SHA256__ '+await hashFile()+'\n')
      }
      if(command.includes('if link '))return send('__DSH_UPLOAD_OK__\n')
      if(command.includes('mkdir ')||command.includes('rmdir '))return send('\n')
      s.exit(1);s.end()
    })
  }))
})
const hostId='h-qa'
const req=(headers,body)=>({method:'POST',headers:{host:'127.0.0.1:8080',...headers},socket:{remoteAddress:'127.0.0.1'},[Symbol.asyncIterator]:body})
function response(){
  return {writeHead(status,headers){Object.assign(this,{status,headers})},
    end(data){this.data=Buffer.isBuffer(data)?data:JSON.parse(data)}}
}
const original={spawn:cp.spawn,execFile:cp.execFile}
try {
  fs.writeFileSync(keyPath,clientKey.private,{mode:0o600})
  if(process.platform==='win32')cp.execFileSync('icacls.exe',[keyPath,'/inheritance:r','/grant:r',process.env.USERNAME+':F'],{windowsHide:true})
  server.listen(0,'127.0.0.1')
  await once(server,'listening')
  const port=server.address().port
  fs.writeFileSync(known,'[127.0.0.1]:'+port+' '+serverKey.public+'\n')
  // Pin this fixture only. Do not write to the user's known_hosts.
  for(const [name,fn] of Object.entries(original)){
    cp[name]=(file,args,...rest)=>{
      const job=fn(file,['-o','UserKnownHostsFile='+known.replaceAll('\\','/'),...args],...rest)
      return job
    }
  }
  syncBuiltinESMExports()
  const record={host:'127.0.0.1',port,username:'fixture',authMode:'key',keyPath,hostKeyPolicy:'strict'}
  const ctx={get:name=>name==='credentials'?{readRecord:async()=>({kind:'grant',payload:record})}:{requestRejection:()=>undefined}}
  plugin.connections.set('agent-fixture',{...record,hostId,connectedAt:Date.now(),terminal:{info:{state:'running',control:'agent'},read:()=>({text:''})}})
  for(const amount of (process.argv.slice(2).length?process.argv.slice(2).map(Number):[0,8,32,100,256])){
    const size=amount*MiB, started=Date.now()
    const block=randomBytes(MiB)
    const source=createHash('sha256')
    fd=fs.openSync(remote,'w+')
    length=0;writes=0;interrupted=false;interrupt=amount===8
    const meta={hostId,directory:'/qa',name:'fixture.bin',size,limitKiB:amount===8?2048:0}
    const upload=response()
    await plugin.fsUploadHandler(ctx,req({'content-type':'application/octet-stream','content-length':String(size),
      'x-dsh-ssh-upload':encodeURIComponent(JSON.stringify(meta))},async function*(){
        for(let i=0;i<amount;i++){block.writeUInt32LE(i);source.update(block);yield block}
      }),upload)
    assert.equal(upload.status,200,JSON.stringify(upload.data))
    const expected=source.digest('hex')
    assert.equal(upload.data.digest,expected)
    assert.equal(await hashFile(),expected)
    if(amount===8)assert.ok(interrupted&&upload.data.resumedAt>=131072)
    // Separately execute the exact range reader against the fixture, independent
    // of the SFTP simulator. Never execute commands received over the network.
    if(amount===8){
      const windows=process.platform==='win32'
      const bash=windows?join(process.env.ProgramFiles,'Git','bin','bash.exe'):'/bin/bash'
      const path=windows?'/'+remote[0].toLowerCase()+remote.slice(2).replaceAll('\\','/'):remote
      const hash=createHash('sha256')
      let previous
      for(let offset=0;offset<size;offset+=MiB){
        const raw=cp.execFileSync(bash,['--noprofile','--norc','-c',plugin.rangeCommand(path,offset)],
          {maxBuffer:MiB+4096,windowsHide:true})
        const part=plugin.decodeRange(raw,offset)
        assert.equal(part.size,size)
        if(previous)assert.equal(part.stamp,previous)
        previous=part.stamp
        hash.update(part.bytes)
      }
      assert.equal(hash.digest('hex'),expected)
      console.log('POSIX range command: 8 parts verified')
    }
    const output=createHash('sha256')
    let stamp
    for(let offset=0;offset<Math.max(1,size);offset+=MiB){
      const res=response()
      await plugin.downloadPart(ctx,req({'content-type':'application/json'},async function*(){
        yield Buffer.from(JSON.stringify({hostId,path:'/qa/fixture.bin',offset,stamp}))
      }),res)
      assert.equal(res.status,200,res.data?.message)
      stamp=res.headers['x-dsh-stamp']
      assert.equal(createHash('sha256').update(res.data).digest('hex'),res.headers['x-dsh-hash'])
      output.update(res.data)
    }
    assert.equal(output.digest('hex'),expected)
    if(amount===8){
      const changed=response()
      await plugin.downloadPart(ctx,req({'content-type':'application/json'},async function*(){
        yield Buffer.from(JSON.stringify({hostId,path:'/qa/fixture.bin',offset:MiB,stamp:'0'.repeat(64)}))
      }),changed)
      assert.equal(changed.status,409)
      assert.equal(changed.data.code,'file-changed')
      console.log('Stale file identity rejected')
    }
    console.log({MiB:amount,writes,resumedAt:upload.data.resumedAt||0,ms:Date.now()-started,SHA256:'match'})
    fs.closeSync(fd);fd=null
  }
}finally{
  if(fd!=null)fs.closeSync(fd)
  server.close()
  Object.assign(cp,original)
  syncBuiltinESMExports()
  for(const file of [remote,keyPath,known])fs.rmSync(file,{force:true})
  fs.rmdirSync(root)
}
