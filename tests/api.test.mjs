// Exercise registered HTTP routes on an isolated loopback port by default.
// Set DSH_PORT to require the running desktop backend. Never fall back on failure.
import { test, describe, before, after } from 'node:test'
import assert from 'node:assert/strict'
import http from 'node:http'
import { once } from 'node:events'
import { fileURLToPath } from 'node:url'
import { apply } from '../index.js'

const folder=fileURLToPath(new URL('../tests/',import.meta.url))
const fixtureFile=fileURLToPath(new URL(import.meta.url))
let PORT, server
const cleanup=[]
before(async()=>{
  if(process.env.DSH_PORT){
    PORT=Number(process.env.DSH_PORT)
    assert.equal((await post(PORT,'/ssh-servers/api/version',{}))?.code,200,'指定的 DSH 插件不可用')
    return
  }
  const routes=new Map()
  apply({
    effect:fn=>cleanup.push(fn()),get:()=>undefined,
    webServer:{register:({path,handler})=>routes.set(path,handler)},
  })
  server=http.createServer((req,res)=>{
    const handler=routes.get(req.url)
    if(!handler||!/^\/ssh-servers\/api\/(version|list-keys|connection-state|fs-download-part)$/.test(req.url)){
      res.writeHead(404);res.end();return
    }
    handler(req,res)
  })
  server.listen(0,'127.0.0.1')
  await once(server,'listening')
  PORT=server.address().port
})
after(()=>{
  server?.close()
  for(const stop of cleanup)if(typeof stop==='function')stop()
})

/** 向指定端口发送 POST，返回 { code, body } 或 null（不可达）。 */
function post(port, path, payload, timeoutMs = 8000) {
  return new Promise((resolve) => {
    const data = JSON.stringify(payload)
    const req = http.request({
      host: '127.0.0.1',
      port,
      path,
      method: 'POST',
      headers: { 'content-type': 'application/json', 'content-length': Buffer.byteLength(data) },
    }, (res) => {
      let buf = ''
      res.on('data', (c) => (buf += c))
      res.on('end', () => {
        let parsed = null
        try { parsed = JSON.parse(buf) } catch { /* 非 JSON */ }
        resolve({ code: res.statusCode, body: parsed, raw: buf })
      })
    })
    req.on('error', () => resolve(null))
    req.setTimeout(timeoutMs, () => { req.destroy(); resolve(null) })
    req.end(data)
  })
}

test('传输能力和分块端点一致，越界偏移不会访问远端',async()=>{
  const {body}=await post(PORT,'/ssh-servers/api/version',{})
  assert.deepEqual(body.transfers,{upload:268435456,download:268435456,part:1048576,tar:8388608})
  for(const offset of [-1,1,268435456]){
    const res=await post(PORT,'/ssh-servers/api/fs-download-part',{hostId:'h-test',path:'/test',offset})
    assert.equal(res.code,400)
    assert.equal(res.body.code,'invalid-range')
  }
})

describe('目录列举 API', () => {
  test('不存在的目录返回 dir-missing', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: folder+'missing-directory' })
    assert.equal(r.code, 400)
    assert.equal(r.body.code, 'dir-missing')
  })

  test('相对路径被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: 'relative/path' })
    assert.equal(r.body.code, 'invalid-dir')
  })

  test('指向文件而非目录被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: fixtureFile })
    assert.notEqual(r.body?.ok, true)
  })

  test('换行注入被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: 'C:/tmp\nrm -rf /' })
    assert.equal(r.body.code, 'invalid-dir')
  })

  test('null 类型被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: null })
    assert.equal(r.body.ok, false)
  })

  test('数组类型被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: [folder, 'D:/'] })
    assert.equal(r.body.ok, false)
  })

  test('只返回元数据，不泄露文件内容', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/list-keys', { dir: folder })
    assert.equal(r.body?.ok,true)
    assert.ok(r.body.files.some(file => file.name === 'api.test.mjs'))
    for (const f of r.body.files) {
      const keys = Object.keys(f).sort()
      assert.deepEqual(keys, ['likelyKey', 'name', 'path', 'size'], '文件对象字段应固定')
    }
  })

  test('GET 方法返回 405', async (t) => {
    const r = await new Promise((resolve) => {
      const req = http.request({ host: '127.0.0.1', port: PORT, path: '/ssh-servers/api/list-keys', method: 'GET' }, (res) => {
        res.resume()
        resolve(res.statusCode)
      })
      req.on('error', () => resolve(null))
      req.end()
    })
    assert.equal(r, 405)
  })
})

describe('连接状态 API', () => {
  test('未连接的服务器返回 not-connected', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/connection-state', { hostId: 'h-nonexistent' })
    assert.equal(r.body.connected, false)
    assert.equal(r.body.alive, false)
    assert.equal(r.body.reason, 'not-connected')
  })

  test('非法 hostId 被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/connection-state', { hostId: '../etc/passwd' })
    assert.equal(r.body.ok, false)
  })

  test('数字 hostId 被拒绝', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/connection-state', { hostId: 12345 })
    assert.equal(r.body.ok, false)
  })

  test('诊断模式返回连接列表', async (t) => {
    const r = await post(PORT, '/ssh-servers/api/connection-state', { list: true })
    assert.equal(r.body.ok, true)
    assert.equal(typeof r.body.count, 'number')
    assert.ok(Array.isArray(r.body.items))
  })

  test('非法 JSON 返回 400', async (t) => {
    const r = await new Promise((resolve) => {
      const data = 'not-json'
      const req = http.request({
        host: '127.0.0.1', port: PORT, path: '/ssh-servers/api/connection-state', method: 'POST',
        headers: { 'content-type': 'application/json', 'content-length': data.length },
      }, (res) => {
        res.resume()
        resolve(res.statusCode)
      })
      req.on('error', () => resolve(null))
      req.end(data)
    })
    assert.equal(r, 400)
  })
})
