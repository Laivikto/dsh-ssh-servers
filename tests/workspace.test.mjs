import { test } from 'node:test'
import assert from 'node:assert/strict'
import { __test__ as plugin } from '../index.js'

test('文件变更只允许规范绝对路径，不覆盖同名文件', () => {
  const cmd = (path, destination) => plugin.workspaceCommand({ action:'move',path,destination })
  for (const bad of [null,'','/','./tmp','/a/../b','/a//b','/./a','/x\nb','/x\tb','/foo/']) {
    assert.equal(cmd(bad,'/ok'),undefined)
    assert.equal(cmd('/ok',bad),undefined)
  }
  assert.equal(cmd('/a','/a/b'),undefined)
  assert.equal(cmd('/a','/a'),undefined)
  assert.match(cmd('/a b','/c'),/mv -nT -- '/)
  assert.match(cmd('/a b','/c'),/test ! -L/)
})
test('日志、磁盘及容器只读查询使用限定参数', () => {
  const cmd = plugin.workspaceCommand
  assert.equal(cmd({action:'log',path:'/'}),undefined)
  assert.match(cmd({action:'log',path:'/file name'}),/tail -c 65536/)
  assert.match(cmd({action:'usage',path:'/'}),/max-depth=1/)
  assert.equal(cmd({action:'containerLog',id:'--all'}),undefined)
  assert.match(cmd({action:'containerLog',id:'a'.repeat(64)}),/docker logs --tail 200/)
  assert.equal(cmd({action:'unknown'}),undefined)
})
test('兼容无网络计数的旧主机',()=>{
  const text = 'disk 12\nmemory 100 50\nload 1 1 1\n'
  assert.equal(plugin.parseSnapshot(text,[]).net,undefined)
  assert.deepEqual(plugin.parseSnapshot(text+'net 123 567\n',[]).net,[123,567])
})

test('工作台写操作不接受根路径、相对路径或伪回收文件',()=>{
  const cmd=plugin.workspaceCommand
  for(const action of ['copy','mkdir','create','purge','zip','tar','gz','extract','chunk','stat','search','large']){
    for(const path of ['/','relative','/tmp/../x','/dir//x','/file\n']){
      assert.equal(cmd({action,path,destination:'/other',query:'test',offset:0}),undefined)
    }
  }
  assert.equal(cmd({action:'purge',path:'/tmp/ordinary'}),undefined)
  assert.equal(cmd({action:'purge',path:'/tmp/.dsh-trash-1234'}),undefined)
  assert.equal(cmd({action:'copy',path:'/tmp/a',destination:'/tmp/a/sub'}),undefined)
  assert.match(cmd({action:'create',path:'/tmp/empty'}),/set -C/)
  assert.match(cmd({action:'copy',path:'/tmp/file',destination:'/tmp/new'}),/--no-clobber/)
})
test('证书、文件搜索和分块查询限定参数',()=>{
  const cmd=plugin.workspaceCommand
  for(const query of ['host','https://example.com','bad.example;id','-opt.example','test.example:444','01.02.03.04'])
    assert.equal(cmd({action:'certificate',query}),undefined)
  assert.match(cmd({action:'certificate',query:'demo.example'}),/demo.example:443/)
  for(const offset of [-1,0.5,'1',8388608])assert.equal(cmd({action:'chunk',path:'/file',offset}),undefined)
  assert.match(cmd({action:'chunk',path:'/file',offset:262144}),/skip=262144/)
  assert.equal(cmd({action:'search',path:'/dir',query:'bad\nline'}),undefined)
  assert.match(cmd({action:'search',path:'/dir',query:'-options'}),/grep -IlF -- '-options'/)
})

test('SFTP 仅对同一暂存文件续传一次，验证结果后才允许提交',async()=>{
  const commands=[]
  const job={payload:'/qa/.dsh-upload-1/payload',size:500,digest:'1'.repeat(64),checkConnection:async()=>{},
    transfer:async line=>{commands.push(line);if(line.startsWith('put '))throw Error('interrupted')},
    inspect:async line=>line.includes('sha256sum')?{exists:true,size:500,digest:'1'.repeat(64)}:{exists:true,size:128}}
  assert.equal(await plugin.sendStagedFile(job),128)
  assert.deepEqual(commands,['put payload "/qa/.dsh-upload-1/payload"','reput payload "/qa/.dsh-upload-1/payload"'])
  await assert.rejects(plugin.sendStagedFile({...job,digest:'2'.repeat(64)}),/校验|verification/)
  await assert.rejects(plugin.sendStagedFile({...job,checkConnection:async()=>{throw Error('disconnected')}}),/disconnected/)
  await assert.rejects(plugin.sendStagedFile({...job,inspect:async()=>({exists:false})}),/interrupted/)
  assert.equal(commands.filter(x=>x.startsWith('reput')).length,2)
})
test('SFTP 速率只接受预设 KiB/s，转换为十进制 Kbit/s',()=>{
  for(const n of [0,null,'512',-1,2049,Infinity]) assert.deepEqual(plugin.sftpRateArgs(n),[])
  assert.deepEqual(plugin.sftpRateArgs(512),['-l','4194'])
  assert.deepEqual(plugin.sftpRateArgs(2048),['-l','16777'])
})
test('传输上限、分块偏移、超时及二进制分帧',()=>{
  const MiB=1024**2
  assert.ok(plugin.uploadTimeout(256*MiB,512)>512000)
  assert.ok(plugin.uploadTimeout(256*MiB,512)>plugin.uploadTimeout(256*MiB,2048))
  assert.equal(plugin.transferCaps.tar,8*MiB)
  for(const off of [-1,1,'0',256*MiB])assert.equal(plugin.rangeCommand('/x',off),undefined)
  assert.match(plugin.rangeCommand('/x',255*MiB),/skip=255/)
  const binary=Buffer.from([0,255,1,2])
  const part=plugin.decodeRange(Buffer.concat([Buffer.from('4|9|mtime|ctime\n'),binary]),0)
  assert.deepEqual(part.bytes,binary)
  assert.equal(part.stamp.length,64)
  for(const line of ['5|9|mtime|ctime\nabc','268435457|7|t|c\n','garbage\n'])assert.equal(plugin.decodeRange(Buffer.from(line),0),undefined)
})
