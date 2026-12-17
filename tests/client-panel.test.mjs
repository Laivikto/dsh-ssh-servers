/**
 * 前端面板回归测试（1.5.1）—— 加载 client.js 的真实实现，用一个最小 hooks 运行时驱动组件。
 *
 * 覆盖审查报告中的前端问题：
 *  #1 已连接时修改主机地址：旧聊天入口与「已连接」状态必须清掉
 *  #4 连接断开后：卡片恢复「连接」按钮
 *  #6 认证失败但终端保留：不得显示「已连接」，也不展开文件浏览
 *  #8 加载中关闭文件预览：响应到达后预览不能自动重新打开
 * 以及：终端被手动接管时提供重新连接入口；心跳旧结果不能覆盖刚建立的连接。
 *
 * 运行时只实现本插件用到的 hooks（useState/useEffect/useRef/useMemo/useCallback），
 * 只渲染传入的顶层组件；子组件以元素形式留在树里，需要时单独渲染。
 */
import { test, describe } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import vm from 'node:vm'
import {createHash} from 'node:crypto'
import { fileURLToPath } from 'node:url'

const HERE = path.dirname(fileURLToPath(import.meta.url))
const source = fs.readFileSync(path.join(HERE, '..', 'client.js'), 'utf8')

// ---------------- 最小 hooks 运行时 ----------------

function depsChanged(a, b) {
  if (a === undefined || b === undefined) return true
  if (a.length !== b.length) return true
  return a.some((value, i) => !Object.is(value, b[i]))
}

function createRuntime(beforeEffects) {
  let current = null
  const React = {
    Fragment: 'Fragment',
    createElement(type, props, ...children) {
      return { type, props: props ?? {}, children: children.flat(Infinity) }
    },
    useState(init) {
      const inst = current
      const i = inst.index++
      if (!(i in inst.hooks)) inst.hooks[i] = { value: typeof init === 'function' ? init() : init }
      const slot = inst.hooks[i]
      const set = (next) => {
        const value = typeof next === 'function' ? next(slot.value) : next
        if (Object.is(value, slot.value)) return
        slot.value = value
        inst.dirty = true
      }
      return [slot.value, set]
    },
    useRef(init) {
      const inst = current
      const i = inst.index++
      if (!(i in inst.hooks)) inst.hooks[i] = { current: init }
      return inst.hooks[i]
    },
    useMemo(fn, deps) {
      const inst = current
      const i = inst.index++
      const slot = inst.hooks[i]
      if (slot === undefined || depsChanged(slot.deps, deps)) {
        inst.hooks[i] = { value: fn(), deps }
      }
      return inst.hooks[i].value
    },
    useCallback(fn, deps) {
      return React.useMemo(() => fn, deps)
    },
    useEffect(fn, deps) {
      const inst = current
      const i = inst.index++
      const slot = inst.hooks[i]
      if (slot === undefined || depsChanged(slot.deps, deps)) {
        inst.pending.push({ i, fn, deps })
      }
    },
  }

  function mount(Component, props) {
    const inst = { hooks: [], pending: [], index: 0, dirty: false, tree: null }
    const render = () => {
      current = inst
      inst.index = 0
      inst.dirty = false
      inst.tree = Component(props)
      beforeEffects?.(inst.tree)
      current = null
      const effects = inst.pending.splice(0)
      for (const { i, fn, deps } of effects) {
        const previous = inst.hooks[i]
        if (typeof previous?.cleanup === 'function') previous.cleanup()
        inst.hooks[i] = { deps, cleanup: fn() }
      }
    }
    render()
    return {
      get tree() { return inst.tree },
      unmount() { for (const slot of inst.hooks) slot?.cleanup?.() },
      /** 让所有挂起的 Promise 跑完并重渲染，直到状态稳定。 */
      async flush() {
        for (let round = 0; round < 50; round++) {
          await new Promise((resolve) => setImmediate(resolve))
          if (!inst.dirty) {
            await new Promise((resolve) => setImmediate(resolve))
            if (!inst.dirty) return
          }
          render()
        }
        throw new Error('组件状态未在 50 轮内稳定')
      },
    }
  }
  return { React, mount }
}

// ---------------- 树查询 ----------------

function* walk(node) {
  if (node === null || node === undefined || typeof node !== 'object') return
  yield node
  for (const child of node.children ?? []) yield* walk(child)
}

function textOf(node) {
  if (node === null || node === undefined || node === false) return ''
  if (typeof node === 'string' || typeof node === 'number') return String(node)
  return (node.children ?? []).map(textOf).join('')
}

function buttons(tree) {
  return [...walk(tree)].filter((n) => n.type === 'button')
}

function buttonByText(tree, label) {
  return buttons(tree).find((b) => textOf(b).trim() === label)
}

function chipText(tree) {
  const chip = [...walk(tree)].find((n) => n.type === 'span' && String(n.props.className ?? '').startsWith('dsh-ssh-chip '))
  return chip === undefined ? '' : textOf(chip)
}

function findComponent(tree, name) {
  return [...walk(tree)].find((n) => typeof n.type === 'function' && n.type.name === name)
}

// ---------------- 加载 client.js ----------------

const PROFILE = {
  id: 'h-test1', name: '测试机', host: 'old.example.com', port: 22, username: 'root',
  authMode: 'key', keyPath: '/home/u/.ssh/id_ed25519', hostKeyPolicy: 'accept-new', addressMode: 'both',
}

/**
 * 加载插件并取出 HostsPanel。
 * routes：接口名 → (body) => 返回值（对象 = 200 成功；{ status, json } = 指定状态码；Promise 可延迟）。
 */
function loadPanel(routes, { beforeEffects, sessionId = 'sess-panel01', lastSession, onUpload, dom, clipboard, openSession = () => {}, profile = PROFILE, profiles = [profile] } = {}) {
  const runtime = createRuntime(beforeEffects)
  const intervals = new Map()
  let intervalId = 0
  const calls = []
  let HostsPanel
  let clientTest
  const storage = new Map([['dsh.ssh-servers.v1', JSON.stringify(profiles)]])
  if (lastSession !== undefined) {
    storage.set('dsh.ssh-servers.session-map.v1', JSON.stringify(Object.fromEntries(profiles.map(item => [item.id, lastSession]))))
  }
  const sandbox = {
    console,
    navigator: clipboard && { clipboard: { writeText: clipboard } },
    AbortController,
    setTimeout: (fn, ms) => setTimeout(fn, Math.min(ms ?? 0, 5)),
    clearTimeout,
    setInterval: (fn, delay) => { intervals.set(++intervalId, { fn, delay }); return intervalId },
    clearInterval: id => intervals.delete(id),
    localStorage: {
      getItem: (k) => (storage.has(k) ? storage.get(k) : null),
      setItem: (k, v) => storage.set(k, v),
      removeItem: (k) => storage.delete(k),
    },
    document: {
      hidden: false,
      baseURI: 'http://127.0.0.1/',
      head: { appendChild() {} },
      body: { appendChild() {}, removeChild() {} },
      createElement: () => ({ setAttribute() {}, remove() {}, style: {} }),
    },
    URL,
    AbortSignal,
    XMLHttpRequest: class {
      headers = {}
      upload = {}
      open(method, url) { assert.equal(method, 'POST'); assert.match(url, /fs-upload$/u) }
      setRequestHeader(name, value) { this.headers[name] = value }
      send(file) {
        const meta = JSON.parse(decodeURIComponent(this.headers['x-dsh-ssh-upload']))
        this.upload.onprogress({ lengthComputable: true, loaded: file.size, total: file.size })
        const result = onUpload(meta, file)
        this.status = result.status
        this.response = result.body
        this.onload()
      }
    },
    async fetch(url, init) {
      const name = String(url).replace(/^.*ssh-servers\/api\//u, '')
      const body = JSON.parse(init.body)
      calls.push({ name, body })
      const handler = routes[name]
      const result = handler === undefined ? { status: 404, json: { ok: false } } : await handler(body)
      if (result?.blob) return result
      const isWrapped = result !== null && typeof result === 'object' && 'status' in result && 'json' in result
      const status = isWrapped ? result.status : 200
      const json = isWrapped ? result.json : result
      return {
        ok: status >= 200 && status < 300,
        status,
        json: async () => json,
        headers: { get: () => 'application/json' },
      }
    },
    ...dom,
  }
  sandbox.window = {
    ...dom?.window,
    __ModuleLoader__: {
      load({ factory }) {
        const mod = factory(() => runtime.React)
        clientTest = mod.__test__
        const effects = []
        const ctx = {
          effect: (fn) => effects.push(fn()),
          locale: {
            bind: () => (key) => key, // 返回 key 本身 → text() 使用中文兜底文案
            register: () => () => {},
            subscribe: () => () => {},
            getLocale: () => ({ active: 'zh' }),
          },
          sidebarRight: { openTab() {} },
          sidebarRightTabs: { register: () => () => {} },
          sessions: { create: async () => ({ sessionId: 'sess-abcdef12' }) },
          uiWorkspace: { openSession, archiveSession: async () => {} },
          slots: {
            inject: (_name, fn) => fn(),
            register: (opts, Component) => {
              if (opts.name === 'sidebar.right.pane.tab') HostsPanel = Component
              return () => {}
            },
          },
        }
        mod.apply(ctx)
      },
    },
  }
  vm.createContext(sandbox)
  vm.runInContext(source, sandbox, { filename: 'client.js' })
  const view = runtime.mount(HostsPanel, { sessionId, useWorkspaces: undefined })
  return {
    view,
    runtime,
    calls,
    clientTest,
    storage,
    intervals,
    /** 手动触发一次 30 秒心跳（先等几毫秒，模拟心跳晚于连接发出）。 */
    async poll() {
      await new Promise((resolve) => setTimeout(resolve, 5))
      for (const { fn } of intervals.values()) fn()
      await view.flush()
    },
  }
}

const STATUS_OK = { ok: true, configured: true, bindingMatches: true, hasPassword: false, hasPassphrase: false }
const NOT_CONNECTED = { connected: false, alive: false, reason: 'not-connected' }
const ALIVE = { connected: true, alive: true, reason: 'alive', control: 'agent' }

function baseRoutes(overrides = {}) {
  let state = NOT_CONNECTED
  const routes = {
    'credentials/status': () => STATUS_OK,
    resolve: () => ({ ok: true, ipv4: ['203.0.113.10'], ipv6: [] }),
    'connection-state': () => ({ ok: true, states: { [PROFILE.id]: state } }),
    connect: () => { state = ALIVE; return { ok: true, status: 'connected', terminalId: 't1' } },
    'fs-list': () => ({ ok: true, path: '/', parent: null, entries: [] }),
    ...overrides,
  }
  return { routes, setState: (next) => { state = next } }
}

async function connectFirst(panel) {
  await panel.view.flush()
  buttonByText(panel.view.tree, '连接').props.onClick()
  await panel.view.flush()
}

test('拖拽排序写入本地配置并保留凭据之外的回退版本', async () => {
  const other = { ...PROFILE, id: 'h-test2', name: '数据库', host: 'db.example.com' }
  const panel = loadPanel(baseRoutes().routes, { profiles: [PROFILE, other] })
  await panel.view.flush()
  const cards = [...walk(panel.view.tree)].filter(node => node.props.className === 'dsh-ssh-card')
  const handle = [...walk(cards[1])].find(node => node.props.draggable)
  handle.props.onDragStart({ dataTransfer: { setData() {} } })
  cards[0].props.onDrop({ preventDefault() {}, stopPropagation() {} })
  await panel.view.flush()
  const saved = JSON.parse(panel.storage.get('dsh.ssh-servers.v1'))
  assert.deepEqual(saved.map(profile => profile.id), [other.id, PROFILE.id])
  const backups = JSON.parse(panel.storage.get('dsh.ssh-servers.profile-history.v1'))
  assert.deepEqual(backups[0].rows.map(profile => profile.id), [PROFILE.id, other.id])
  assert.equal(backups[0].rows.some(profile => 'keyPath' in profile), false)
})

test('共享会话保存组合、对比部分失败、只重连离线主机并显示实际版本', async () => {
  const sessionId = 'sess-panel01'
  const other = { ...PROFILE, id: 'h-test2', name: '数据库', host: 'db.example.com' }
  const summary = { capturedAt: Date.now(), diskUsedPercent: 73, memoryTotalKiB: 1024, memoryAvailableKiB: 512, services: [] }
  const { routes } = baseRoutes({
    version: () => ({ ok: true, version: '2.1.0' }),
    'connection-state': () => ({ ok: true, states: {
      [PROFILE.id]: { ...ALIVE, sessionId },
      [other.id]: NOT_CONNECTED,
    } }),
    snapshot: () => ({ ok: true, snapshot: summary }),
  })
  const panel = loadPanel(routes, { profiles: [PROFILE, other], sessionId, lastSession: sessionId })
  await panel.view.flush()
  assert.match(textOf(panel.view.tree), /面板 2\.6\.1 · 后端 2\.1\.0/u)
  assert.match(textOf(panel.view.tree), /请重启 DSH/u)
  assert.match(textOf(panel.view.tree), /1\/2 台在线/u)
  for (const checkbox of [...walk(panel.view.tree)].filter(node => node.props['aria-label']?.startsWith('选入共享聊天'))) {
    checkbox.props.onChange({ target: { checked: true } })
  }
  await panel.view.flush()
  const input = [...walk(panel.view.tree)].find(node => node.type === 'input' && node.props.maxLength === 40)
  input.props.onChange({ target: { value: '网站运维' } })
  await panel.view.flush()
  const form = [...walk(panel.view.tree)].find(node => node.type === 'form')
  form.props.onSubmit({ preventDefault() {} })
  await panel.view.flush()
  const sets = JSON.parse(panel.storage.get('dsh.ssh-servers.host-sets.v1'))
  assert.equal(sets[0].name, '网站运维')
  assert.deepEqual(sets[0].hostIds, [PROFILE.id, other.id])
  buttonByText(panel.view.tree, '对比主机巡检').props.onClick()
  await panel.view.flush()
  assert.match(textOf(panel.view.tree), /73%/u)
  assert.match(textOf(panel.view.tree), /巡检需要在线的密钥认证主机/u)
  assert.equal(panel.calls.find(call => call.name === 'snapshot').body.sessionId, sessionId)
  buttonByText(panel.view.tree, '重连离线主机').props.onClick()
  await panel.view.flush()
  const attempts = panel.calls.filter(call => call.name === 'connect')
  assert.deepEqual(attempts.map(call => call.body.hostId), [other.id])
  assert.equal(attempts[0].body.offlineOnly, true)
  assert.equal(attempts[0].body.sessionId, sessionId)
})

// ---------------- 测试 ----------------

describe('HostsPanel 连接状态（真实 client.js）', () => {
  test('waits for idle and skips the resolver for IPv4 literals', async () => {
    let idle
    const panel = loadPanel(baseRoutes().routes, {
      profile: { ...PROFILE, host: '192.0.2.7' },
      dom: { window: { requestIdleCallback(fn) { idle = fn; return 1 }, cancelIdleCallback() {} } },
    })
    await panel.view.flush()
    assert.equal(panel.calls.length, 0)
    assert.ok(buttonByText(panel.view.tree, '连接'))
    idle()
    await panel.view.flush()
    assert.deepEqual(panel.calls.map(call => call.name).sort(), ['connection-state', 'credentials/status', 'version'])
    assert.match(textOf(panel.view.tree), /IPv4/u)
  })

  test('回到前台时立即查询连接状态', async () => {
    const listeners = new Map()
    const document = {
      baseURI: 'http://127.0.0.1/',
      hidden: true,
      head: { appendChild() {} },
      createElement: () => ({ setAttribute() {}, remove() {} }),
      addEventListener: (name, callback) => listeners.set(name, callback),
      removeEventListener: (name) => listeners.delete(name),
    }
    const panel = loadPanel(baseRoutes().routes, { dom: { document } })
    await panel.view.flush()
    assert.equal(panel.calls.some(call => call.name === 'connection-state'), false)
    document.hidden = false
    await listeners.get('visibilitychange')()
    await panel.view.flush()
    assert.equal(panel.calls.filter(call => call.name === 'connection-state').length, 1)
  })

  test('取消操作发送当前尝试 ID，并恢复连接按钮', async () => {
    let request
    let finish
    const { routes } = baseRoutes({
      connect: body => { request = body; return new Promise(resolve => { finish = resolve }) },
      'connect/cancel': body => {
        assert.equal(body.attemptId, request.attemptId)
        assert.equal(body.hostId, request.hostId)
        finish({ status: 409, json: { ok: false } })
        return { ok: true, cancelled: true }
      },
    })
    const panel = loadPanel(routes)
    await connectFirst(panel)
    buttonByText(panel.view.tree, '取消连接').props.onClick()
    await panel.view.flush()
    assert.match(textOf(panel.view.tree), /已取消连接/u)
    assert.ok(buttonByText(panel.view.tree, '连接'))
  })

  test('旧聊天打开失败时保留入口并给出重试提示', async () => {
    const panel = loadPanel(baseRoutes().routes, {
      lastSession: 'sess-previous01',
      openSession: async () => { throw new Error('unavailable') },
    })
    await panel.view.flush()
    buttonByText(panel.view.tree, '回到上次聊天').props.onClick()
    await panel.view.flush()
    assert.match(textOf(panel.view.tree), /无法打开聊天/u)
    assert.ok(buttonByText(panel.view.tree, '回到上次聊天'))
  })

  test('刷新后直接复用原聊天 ID 重连', async () => {
    const { routes } = baseRoutes()
    const lastSession = 'sess-original-4321'
    const panel = loadPanel(routes, { sessionId: lastSession, lastSession })
    await panel.view.flush()
    buttonByText(panel.view.tree, '在原聊天中重连').props.onClick()
    await panel.view.flush()
    assert.equal(panel.calls.find(call => call.name === 'connect').body.sessionId, lastSession)
    assert.match(textOf(panel.view.tree), /原聊天已重新连接/u)
    assert.equal(buttonByText(panel.view.tree, '打开新聊天'), undefined)
  })

  test('连接成功：显示「已连接」与「打开新聊天」', async () => {
    const { routes } = baseRoutes()
    const panel = loadPanel(routes)
    await connectFirst(panel)
    assert.equal(chipText(panel.view.tree), '已连接')
    assert.ok(buttonByText(panel.view.tree, '打开新聊天'))
    assert.equal(buttonByText(panel.view.tree, '连接'), undefined)
  })

  test('#4 回归：连接断开后卡片恢复「连接」按钮', async () => {
    const { routes, setState } = baseRoutes()
    const panel = loadPanel(routes)
    await connectFirst(panel)
    setState({ connected: false, alive: false, reason: 'terminal-exited', terminalState: 'exited' })
    await panel.poll()
    assert.ok(buttonByText(panel.view.tree, '连接'), '断线后应出现「连接」')
    assert.equal(buttonByText(panel.view.tree, '打开新聊天'), undefined, '不应再引导进入已断开的聊天')
    assert.notEqual(chipText(panel.view.tree), '已连接')
  })

  test('#6 回归：认证失败但终端保留时，不显示「已连接」、不展开文件浏览', async () => {
    const { routes } = baseRoutes({
      connect: () => ({
        status: 409,
        json: { ok: false, code: 'passphrase-required', message: '私钥需要口令', terminalId: 't9', terminalState: 'running' },
      }),
    })
    const panel = loadPanel(routes)
    await connectFirst(panel)
    const tree = panel.view.tree
    assert.equal(chipText(tree), '认证未完成')
    assert.equal(findComponent(tree, 'FileBrowserSection'), undefined, '未登录不应展开文件浏览')
    assert.equal([...walk(tree)].some((n) => String(n.props?.className ?? '').includes('dsh-ssh-fs-wrap')), false)
    assert.ok(buttonByText(tree, '打开新聊天'), '保留进入该聊天手动处理的入口')
    assert.ok(buttonByText(tree, '连接'), '同时允许修正后重新连接')
  })

  test('#1 回归：已连接时修改主机地址，旧聊天入口与已连接状态被清除', async () => {
    const stub = baseRoutes()
    // 与真实后端一致：目标变化时撤销旧连接，之后的心跳返回 not-connected
    stub.routes.credentials = (body) => {
      assert.equal(body.host, 'new.example.com')
      stub.setState(NOT_CONNECTED)
      return { ...STATUS_OK, invalidated: 1 }
    }
    const { routes } = stub
    const panel = loadPanel(routes)
    await connectFirst(panel)
    assert.equal(chipText(panel.view.tree), '已连接')

    buttonByText(panel.view.tree, '主机管理').props.onClick()
    await panel.view.flush()
    buttonByText(panel.view.tree, '编辑').props.onClick()
    await panel.view.flush()
    const hostInput = [...walk(panel.view.tree)].find((n) => n.type === 'input' && n.props.id === 'dsh-ssh-host')
    hostInput.props.onChange({ target: { value: 'new.example.com' } })
    await panel.view.flush()
    buttonByText(panel.view.tree, '保存主机').props.onClick()
    await panel.view.flush()

    const tree = panel.view.tree
    assert.match(textOf(tree), /new\.example\.com|203\.\*\*\*/u)
    assert.notEqual(chipText(tree), '已连接', '新地址不应显示为已连接')
    assert.equal(buttonByText(tree, '打开新聊天'), undefined, '不应再进入绑定旧服务器的聊天')
    assert.ok(buttonByText(tree, '连接'))
    assert.match(textOf(tree), /旧连接已断开/u)
  })

  test('只改名称（目标不变）时保留连接', async () => {
    const { routes } = baseRoutes({ credentials: () => ({ ...STATUS_OK, invalidated: 0 }) })
    const panel = loadPanel(routes)
    await connectFirst(panel)
    buttonByText(panel.view.tree, '主机管理').props.onClick()
    await panel.view.flush()
    buttonByText(panel.view.tree, '编辑').props.onClick()
    await panel.view.flush()
    const nameInput = [...walk(panel.view.tree)].find((n) => n.type === 'input' && n.props.id === 'dsh-ssh-name')
    nameInput.props.onChange({ target: { value: '改名后' } })
    await panel.view.flush()
    buttonByText(panel.view.tree, '保存主机').props.onClick()
    await panel.view.flush()
    assert.equal(chipText(panel.view.tree), '已连接')
    assert.ok(buttonByText(panel.view.tree, '打开新聊天'))
  })

  test('终端被手动接管：徽章提示并提供「连接」入口', async () => {
    const { routes, setState } = baseRoutes()
    const panel = loadPanel(routes)
    await connectFirst(panel)
    setState({ ...ALIVE, control: 'user' })
    await panel.poll()
    assert.equal(chipText(panel.view.tree), '已手动接管')
    assert.ok(buttonByText(panel.view.tree, '连接'))
    assert.ok(buttonByText(panel.view.tree, '打开新聊天'))
  })

  test('自动重连只对原会话自动尝试一次，后端也只能连接离线主机', async () => {
    const sessionId = 'sess-abcdef12'
    const { routes, setState } = baseRoutes()
    const panel = loadPanel(routes, { sessionId, profile: { ...PROFILE, autoReconnect: true } })
    await connectFirst(panel)
    setState({ connected: false, alive: false, reason: 'terminal-exited', sessionId: 'sess-unrelated' })
    await panel.poll()
    assert.equal(panel.calls.filter(call => call.name === 'connect').length, 1)
    setState({ connected: false, alive: false, reason: 'terminal-exited', sessionId })
    await panel.poll()
    const attempts = panel.calls.filter(call => call.name === 'connect')
    assert.equal(attempts.length, 2)
    assert.equal(attempts[1].body.sessionId, sessionId)
    assert.equal(attempts[1].body.offlineOnly, true)
    setState({ connected: false, alive: false, reason: 'terminal-exited', sessionId })
    await panel.poll()
    assert.equal(panel.calls.filter(call => call.name === 'connect').length, 2)
  })

  test('心跳在连接前发出、连接后才返回：旧结果不能覆盖新连接', async () => {
    let releasePoll
    let pollCount = 0
    const { routes } = baseRoutes()
    routes['connection-state'] = () => {
      pollCount++
      // 挂载时那一轮立即返回；第二轮故意挂起，模拟慢响应
      if (pollCount === 1) return { ok: true, states: { [PROFILE.id]: NOT_CONNECTED } }
      return new Promise((resolve) => { releasePoll = () => resolve({ ok: true, states: { [PROFILE.id]: NOT_CONNECTED } }) })
    }
    const panel = loadPanel(routes)
    await panel.view.flush()
    void panel.poll() // 发出第二轮心跳（挂起）
    await new Promise((resolve) => setTimeout(resolve, 20))
    assert.equal(pollCount, 2, '第二轮心跳应已在连接前发出')
    await panel.view.flush()
    await new Promise((resolve) => setTimeout(resolve, 5))
    buttonByText(panel.view.tree, '连接').props.onClick()
    await panel.view.flush()
    assert.equal(chipText(panel.view.tree), '已连接')
    releasePoll()
    await panel.view.flush()
    assert.equal(chipText(panel.view.tree), '已连接', '早于连接发出的心跳结果应被忽略')
    assert.ok(buttonByText(panel.view.tree, '打开新聊天'))
  })
})

test('右栏只在手动拖动后保存宽度，重新打开 SSH 面板时恢复', () => {
  const listeners = new Map()
  const frame = {
    clientWidth: 1280,
    hasAttribute: name => fullscreen && name === 'data-rightbar-fullscreen',
    addEventListener: (type, callback) => listeners.set(type, callback),
    removeEventListener: type => listeners.delete(type),
  }
  let fullscreen = false
  let width = 570
  const column = { parentElement: frame, getBoundingClientRect: () => ({ width }) }
  const element = { closest: () => column, getBoundingClientRect: () => ({ width }) }
  const native = { panels: { setRightbar: value => { width = value } } }
  let onResize
  const dom = {
    ResizeObserver: class { constructor(callback) { onResize = callback } observe() {} disconnect() {} },
    window: {
      addEventListener: (type, callback) => listeners.set(type, callback),
      removeEventListener: type => listeners.delete(type),
    },
    requestAnimationFrame: callback => { callback(); return 1 },
    cancelAnimationFrame() {},
  }
  const { clientTest, storage } = loadPanel(baseRoutes().routes, { dom })
  const key = 'dsh.ssh-servers.dock-width.v1'
  const dispose = clientTest.rememberDockWidth(native, element)
  listeners.get('pointerdown')({ button: 0, pointerId: 1, target: { closest: () => ({}) } })
  width = 355
  listeners.get('pointerup')({ type: 'pointerup', pointerId: 1 })
  assert.equal(storage.get(key), '355')
  fullscreen = true
  listeners.get('pointerdown')({ button: 0, pointerId: 2, target: { closest: () => ({}) } })
  width = 1280
  listeners.get('pointerup')({ type: 'pointerup', pointerId: 2 })
  assert.equal(storage.get(key), '355')
  dispose()
  assert.equal(listeners.size, 0)
  fullscreen = false
  width = 570
  clientTest.rememberDockWidth(native, element)()
  assert.equal(width, 355)
  storage.set(key, '700')
  frame.clientWidth = 800
  const cleanup = clientTest.rememberDockWidth(native, element)
  assert.equal(width, 560)
  assert.equal(storage.get(key), '700')
  frame.clientWidth = 1200
  onResize()
  assert.equal(width, 700)
  cleanup()
})

test('隐私模式显示匿名状态，分组与单机密度可切换', async () => {
  const panel = loadPanel(baseRoutes().routes, {profile:{...PROFILE,group:'lab'}})
  const click = async name => {
    buttonByText(panel.view.tree,name).props.onClick()
    await panel.view.flush()
  }
  await panel.view.flush()
  await click('▾ lab · 0/1')
  await click('▸ lab · 0/1')
  await click('主机管理')
  await click('本机使用紧凑视图')
  assert.equal([...walk(panel.view.tree)].find(n=>n.props.className==='dsh-ssh-card').props['data-dense'],true)
  await click('隐私模式')
  assert.equal(panel.view.tree.props['data-private'],true)
  const safe = [...walk(panel.view.tree)].find(n=>n.props.className==='dsh-safe-list')
  assert.match(textOf(safe),/主机 1/)
  assert.ok(!textOf(safe).includes(PROFILE.name))
  await click('退出隐私模式')
  assert.equal(panel.view.tree.props['data-private'],false)
})

test('Docker 不可用时折叠诊断信息，重试成功后清除提示', async () => {
  const errors = ['sh: 1: docker: not found','permission denied while trying to connect to the Docker daemon','Cannot connect to the Docker daemon']
  const panel = loadPanel(baseRoutes({ workspace:()=>errors.length
    ? {status:409,json:{ok:false,message:errors.shift()}} : {ok:true,output:'__DSH_STATS__'} }).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'巡检快照').props.onClick()
  await panel.view.flush()
  const el = findComponent(panel.view.tree,'Operations')
  const ops = panel.runtime.mount(el.type,el.props)
  buttonByText(ops.tree,'Docker').props.onClick()
  for (const hint of [/找不到 Docker 命令/,/没有访问 Docker 的权限/,/无法连接 Docker 服务/]) {
    await ops.flush()
    assert.match(textOf(ops.tree),hint)
    assert.equal([...walk(ops.tree)].find(n=>n.type==='details').props.open,undefined)
    assert.ok(![...walk(ops.tree)].some(n=>n.props.role==='alert'))
    buttonByText(ops.tree,'重新检查').props.onClick()
  }
  await ops.flush()
  assert.match(textOf(ops.tree),/没有容器/)
  assert.doesNotMatch(textOf(ops.tree),/重新检查/)
})

test('容器状态、资源和日志按容器 ID 切换，暂停后仍可筛选', async () => {
  const id = 'a'.repeat(64)
  const panel = loadPanel(baseRoutes({ workspace:body => {
    if (body.action==='containers') return {ok:true,output:id+'|demo|Up\n__DSH_STATS__\ndemo|2%|16 MiB'}
    assert.equal(body.id,id)
    return {ok:true,output:'INFO healthy\nERROR repeated'}
  }}).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'巡检快照').props.onClick()
  await panel.view.flush()
  const el = findComponent(panel.view.tree,'Operations')
  const ops = panel.runtime.mount(el.type,el.props)
  buttonByText(ops.tree,'Docker').props.onClick()
  await ops.flush()
  assert.match(textOf(ops.tree),/demo · Up · 2% · 16 MiB/)
  buttonByText(ops.tree,'查看日志').props.onClick()
  await ops.flush()
  const item = findComponent(ops.tree,'LiveLog')
  const log = panel.runtime.mount(item.type,item.props)
  await log.flush()
  buttonByText(log.tree,'暂停').props.onClick()
  await log.flush()
  ;[...walk(log.tree)].find(n=>n.type==='input').props.onChange({target:{value:'error'}})
  await log.flush()
  assert.match(textOf(log.tree),/ERROR repeated/)
  assert.doesNotMatch(textOf(log.tree),/healthy/)
})

describe('FileBrowserSection（真实 client.js）', () => {
  test('限速随上传发送，保留两份先检查新名称且绝不默认覆盖', async () => {
    const uploads = []
    const browser = await mountBrowser(undefined, {
      onCheck: ({name}) => ({ok:true,exists:name!=='sample (2).txt'}),
      onUpload: meta => { uploads.push(meta); return {status:200,body:{ok:true,path:'/sample (2).txt'}} }
    })
    const select = [...walk(browser.tree)].find(n=>n.type==='select' && textOf(n).includes('KiB/s'))
    select.props.onChange({target:{value:'512'}})
    await browser.flush()
    const drop = [...walk(browser.tree)].find(n=>n.props.onDrop)
    drop.props.onDrop({preventDefault(){},dataTransfer:{files:[{name:'sample.txt',size:5}]}})
    await browser.flush()
    for(let i=0;i<2;i++){
      buttonByText(browser.tree,'保留两份').props.onClick()
      await browser.flush()
    }
    assert.equal(uploads.length,0)
    buttonByText(browser.tree,'上传').props.onClick()
    await browser.flush()
    assert.equal(uploads[0].name,'sample (2).txt')
    assert.equal(uploads[0].limitKiB,512)
    assert.equal(uploads[0].overwrite,false)
  })

  test('分块下载暂停保留已验证分块，恢复不会重传首块',async()=>{
    const offsets=[], saved=[]
    const gate=Promise.withResolvers()
    const browser=await mountBrowser(undefined,{
      onList:()=>({ok:true,path:'/',entries:[{name:'a.bin',type:'file',size:1048576}]}),
      onWorkspace:async({offset})=>{
        offsets.push(offset)
        if(offsets.length===2) await gate.promise
        return {ok:true,output:'1048576|stamp\n'+Buffer.alloc(262144).toString('base64')}
      },
      dom:{atob,Blob,document:{baseURI:'http://127.0.0.1/',head:{appendChild(){}},
        body:{appendChild(){},removeChild(){}},createElement:()=>({setAttribute(){},click(){saved.push(this.download)}})}}
    })
    buttons(browser.tree).find(n=>n.props.title==='下载').props.onClick()
    await browser.flush()
    assert.deepEqual(offsets,[0,262144])
    buttonByText(browser.tree,'暂停队列').props.onClick()
    gate.resolve()
    await browser.flush()
    assert.deepEqual(saved,[])
    buttonByText(browser.tree,'继续队列').props.onClick()
    await browser.flush()
    assert.deepEqual(offsets,[0,262144,262144,524288,786432])
    assert.deepEqual(saved,['a.bin'])
  })
  test('批量复制需要确认，冲突后继续其他文件且报告数量',async()=>{
    const calls=[]
    const browser=await mountBrowser(undefined,{
      dom:{window:{confirm:()=>true}},
      onList:()=>({ok:true,path:'/',entries:['a','b'].map(name=>({name,type:'file',size:3}))}),
      onWorkspace:body=>{
        calls.push(body)
        return calls.length===1 ? {status:409,json:{ok:false,message:'conflict'}} : {ok:true}
      }
    })
    for(const name of ['a','b']){
      const box=[...walk(browser.tree)].find(n=>n.props['aria-label']==='选择 '+name)
      box.props.onChange({target:{checked:true}})
      await browser.flush()
    }
    buttonByText(browser.tree,'复制到').props.onClick()
    await browser.flush()
    const form=[...walk(browser.tree)].find(n=>n.props.role==='group' && textOf(n).includes('复制到目录'))
    ;[...walk(form)].find(n=>n.type==='input').props.onChange({target:{value:'/dest'}})
    await browser.flush()
    assert.equal(calls.length,0)
    await buttonByText(browser.tree,'确认').props.onClick()
    await browser.flush()
    assert.deepEqual(calls.map(c=>[c.action,c.destination,c.confirm]),[['copy','/dest/a',true],['copy','/dest/b',true]])
    assert.match(textOf(browser.tree),/完成 1\/2/)
    buttonByText(browser.tree,'重试此项').props.onClick()
    await browser.flush()
    assert.deepEqual(calls.map(c=>c.path),['/a','/b','/a'])
    assert.equal(buttonByText(browser.tree,'重试此项'),undefined)
  })
  test('批量停止等待当前项，不执行后续写入',async()=>{
    const gate=Promise.withResolvers(),calls=[]
    const browser=await mountBrowser(undefined,{
      onList:()=>({ok:true,path:'/',entries:['a','b','c'].map(name=>({name,type:'file',size:3}))}),
      onWorkspace:body=>{calls.push(body.path);return gate.promise}
    })
    for(const name of ['a','b','c']){
      const box=[...walk(browser.tree)].find(n=>n.props['aria-label']==='选择 '+name)
      box.props.onChange({target:{checked:true}})
      await browser.flush()
    }
    buttonByText(browser.tree,'移入回收区').props.onClick()
    await browser.flush()
    const result=buttonByText(browser.tree,'确认').props.onClick()
    await browser.flush()
    buttonByText(browser.tree,'完成当前项后停止').props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree),/正在停止/)
    gate.resolve({ok:true,destination:'/.dsh-trash-a'})
    await result
    await browser.flush()
    assert.deepEqual(calls,['/a'])
    assert.match(textOf(browser.tree),/未执行 2/)
  })
  test('同帧入队去重，超过二十项提示，等待期间允许调速',async()=>{
    const browser=await mountBrowser(undefined,{
      onList:({path})=>({ok:true,path,entries:[{name:'folder',type:'dir'},...Array.from({length:12},(_,i)=>({name:'item'+i,type:'file',size:1}))]})
    })
    buttonByText(browser.tree,'暂停队列').props.onClick()
    await browser.flush()
    const controls=buttons(browser.tree).filter(n=>n.props.title==='下载')
    for(const control of controls)control.props.onClick()
    controls[0].props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree),/重复 1/)
    const select=[...walk(browser.tree)].find(n=>n.props['aria-label']==='单任务限速')
    assert.ok(!select.props.disabled)
    select.props.onChange({target:{value:'512'}})
    await browser.flush()
    assert.match(textOf(browser.tree),/传输设置 · 512 KiB/)
    assert.equal([...walk(browser.tree)].filter(n=>n.props.className==='dsh-fs-transfer-name').length,12)
    ;[...walk(browser.tree)].find(n=>n.props.className==='dsh-fs-label').props.onClick()
    await browser.flush()
    for(const box of [...walk(browser.tree)].filter(n=>n.props['aria-label']?.startsWith('选择 item'))){
      const live=[...walk(browser.tree)].find(n=>n.props['aria-label']===box.props['aria-label'])
      live.props.onChange({target:{checked:true}})
      await browser.flush()
    }
    buttonByText(browser.tree,'下载').props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree),/已加入 8 .*未加入 4/)
    assert.equal([...walk(browser.tree)].filter(n=>n.props.className==='dsh-fs-transfer-name').length,20)
    browser.unmount()
  })
  test('磁盘分块失败后从校验处继续，完成时释放暂存文件',async()=>{
    const MiB=1048576, writes=[],offsets=[],saved=[]
    let removed=0
    const handle={createWritable:async()=>({write:async data=>writes.push(data.length),close:async()=>{},abort:async()=>{}}),
      getFile:async()=>new Blob([new Uint8Array(MiB+12)])}
    const root={getFileHandle:async()=>handle,removeEntry:async()=>removed++}
    const browser=await mountBrowser(undefined,{
      caps:{part:MiB,download:256*MiB,upload:256*MiB},
      onList:()=>({ok:true,path:'/',entries:[{name:'data.bin',type:'file',size:MiB+12}]}),
      onPart:({offset})=>{
        offsets.push(offset)
        if(offsets.length===2)return {status:500,json:{message:'failure'}}
        const bytes=new Uint8Array(offset?12:MiB)
        const hash=createHash('sha256').update(bytes).digest('hex')
        return {ok:true,blob:()=>{},arrayBuffer:async()=>bytes.buffer,headers:{get:k=>({
          'x-dsh-size':String(MiB+12),'x-dsh-stamp':'a'.repeat(64),'x-dsh-hash':hash
        })[k]}}
      },
      dom:{crypto:globalThis.crypto,navigator:{storage:{getDirectory:async()=>({getDirectoryHandle:async()=>root})}},
        document:{baseURI:'http://127.0.0.1/',head:{appendChild(){}},body:{appendChild(){},removeChild(){}},
          createElement:()=>({setAttribute(){},click(){saved.push(this.download)}})},
        setTimeout:(fn,ms)=>setTimeout(fn,ms===60000?1:ms).unref(),clearTimeout}
    })
    buttons(browser.tree).find(n=>n.props.title==='下载').props.onClick()
    for(let i=0;i<50&&!buttonByText(browser.tree,'重试');i++){
      await new Promise(r=>setTimeout(r,5));await browser.flush()
    }
    assert.deepEqual(writes,[MiB])
    buttonByText(browser.tree,'重试').props.onClick()
    for(let i=0;i<50&&!removed;i++){await new Promise(r=>setTimeout(r,5));await browser.flush()}
    assert.deepEqual(offsets,[0,MiB,MiB])
    assert.deepEqual(writes,[MiB,12])
    assert.deepEqual(saved,['data.bin'])
    assert.equal(removed,1)
    browser.unmount()
  })
  test('分块损坏会丢弃暂存，重试不拼接旧文件',async()=>{
    let writes=0,aborts=0,removed=0
    const MiB=1048576
    const root={getFileHandle:async()=>({createWritable:async()=>({
      write:async()=>writes++,abort:async()=>aborts++})}),removeEntry:async()=>removed++}
    const options={
      caps:{part:MiB,download:256*MiB,upload:256*MiB},
      onList:()=>({ok:true,path:'/',entries:[{name:'bad.bin',type:'file',size:MiB}]}),
      onPart:()=>({ok:true,blob:()=>{},arrayBuffer:async()=>new ArrayBuffer(MiB),
        headers:{get:k=>k==='x-dsh-size'?String(MiB):'0'.repeat(64)}}),
      dom:{crypto:globalThis.crypto,navigator:{storage:{getDirectory:async()=>({getDirectoryHandle:async()=>root})}}}
    }
    const browser=await mountBrowser(undefined,options)
    buttons(browser.tree).find(n=>n.props.title==='下载').props.onClick()
    for(let i=0;i<50&&!removed;i++){await new Promise(r=>setTimeout(r,5));await browser.flush()}
    assert.equal(writes,0)
    assert.equal(aborts,1)
    assert.equal(removed,1)
    assert.match(textOf(browser.tree),/分块校验失败/)
    browser.unmount()
  })
  test('旧后端拒绝超限文件，新后端允许 256 MiB 并拦截额外字节',async()=>{
    const MiB=1048576
    for(const modern of [false,true]){
      const checks=[]
      const browser=await mountBrowser(undefined,{
        caps:modern?{part:MiB,download:256*MiB,upload:256*MiB}:null,
        onCheck:body=>{checks.push(body);return {ok:true,exists:false}}
      })
      const upload=async size=>{
        const area=[...walk(browser.tree)].find(n=>n.props.onDrop)
        area.props.onDrop({preventDefault(){},dataTransfer:{files:[{name:'example',size}]}})
        await browser.flush()
      }
      const limit=modern?256:32
      await upload(limit*MiB+1)
      assert.equal(checks.length,0)
      assert.ok(textOf(browser.tree).includes(limit+' MiB'))
      await upload(limit*MiB)
      assert.equal(checks.length,1)
      browser.unmount()
    }
  })
  test('目录切换与失败重试稳定性', async () => {
    const duration=Number(process.env.DSH_SOAK_MS||0)
    const begin=Date.now()
    const heaps=[]
    let reads=0, failures=0, cycles=0
    const browser=await mountBrowser(undefined,{
      onList:()=>({ok:true,path:++reads%2?'/':'/next',entries:[
        {name:'next',type:'dir'},...Array.from({length:500},(_,i)=>({name:'file'+i,type:'file',size:1}))]}),
      onDownload:()=>{failures++;return {status:500,json:{message:'failure'}}}
    })
    do{
      for(let i=0;i<10;i++){
        ;[...walk(browser.tree)].find(n=>n.props.className==='dsh-fs-label').props.onClick()
        await browser.flush()
      }
      if(!failures){
        buttons(browser.tree).find(n=>n.props.title==='下载').props.onClick()
        await browser.flush()
      }
      for(let i=0;i<5;i++){
        buttonByText(browser.tree,'重试').props.onClick()
        await browser.flush()
      }
      assert.equal(buttons(browser.tree).filter(b=>textOf(b)==='重试').length,1)
      cycles++
      if(duration){
        global.gc?.()
        heaps.push(process.memoryUsage().heapUsed)
        if(cycles%10===1)console.log({cycles,reads,failures,heapMiB:(heaps.at(-1)/1048576).toFixed(2)})
        await new Promise(resolve=>setTimeout(resolve,Math.min(15000,Math.max(0,duration-(Date.now()-begin)))))
      }
    }while(cycles<10 || Date.now()-begin<duration)
    browser.unmount()
    assert.ok(reads>=101&&failures>=51)
    if(duration) {
      console.log({elapsed:Date.now()-begin,reads,failures,heapDelta:heaps.at(-1)-heaps[0]})
      assert.ok(heaps.at(-1)-heaps[0]<16*1024*1024)
    }
  })

  async function mountBrowser(previewHandler, options) {
    const { routes } = baseRoutes({
      'fs-list': options?.onList ?? (() => ({
        ok: true, path: '/', parent: null,
        entries: [{ name: 'a.txt', type: 'file', size: 3, mtimeMs: 0, mode: '644' }],
      })),
      'fs-preview': previewHandler,
      'fs-upload/check': options?.onCheck ?? (() => ({ ok: true, exists: false })),
      'fs-download-raw': options?.onDownload,
      workspace: options?.onWorkspace,
      version:()=>({ok:true,version:'2.6.1',transfers:options?.caps}),
      'fs-download-part':options?.onPart,
    })
    const panel = loadPanel(routes, options)
    await connectFirst(panel)
    assert.equal(findComponent(panel.view.tree, 'FileBrowserSection'), undefined)
    buttons(panel.view.tree).find(button => button.props['aria-expanded'] === false && button.props.className === 'dsh-ssh-fs-toggle').props.onClick()
    await panel.view.flush()
    const element = findComponent(panel.view.tree, 'FileBrowserSection')
    assert.ok(element, '手动展开后应渲染文件浏览区块')
    if (options?.lastDirectory) panel.storage.set(`dsh.ssh-servers.last-directory.v1:${element.props.bindingKey}`, options.lastDirectory)
    const browser = panel.runtime.mount(element.type, element.props)
    await browser.flush()
    return browser
  }

  test('大目录只挂载可视行和缓冲行，右键与多选提供操作', async () => {
    const browser = await mountBrowser(undefined,{onList:()=>({ok:true,path:'/',entries:
      Array.from({length:500},(_,i)=>({name:'file'+i,type:'file'}))})})
    const rows = () => [...walk(browser.tree)].filter(n=>n.props.className==='dsh-fs-row')
    assert.equal(rows().length,13)
    rows()[0].props.onContextMenu({preventDefault(){}})
    await browser.flush()
    assert.ok(buttons(browser.tree).some(b=>textOf(b)==='实时日志'))
    assert.ok(buttons(browser.tree).some(b=>textOf(b)==='重命名'))
    for (const index of [0,1]) {
      ;[...walk(rows()[index])].find(n=>n.props.type==='checkbox').props.onChange({target:{checked:true}})
      await browser.flush()
    }
    assert.ok(buttons(browser.tree).some(b=>textOf(b)==='取消选择 2'))
    buttons(browser.tree).find(b=>textOf(b)==='移入回收区').props.onClick()
    await browser.flush()
    assert.ok(buttons(browser.tree).some(b=>textOf(b)==='确认'))
  })

  test('只看目录可叠加名称筛选，关闭后恢复匹配文件', async () => {
    let requests = 0
    const browser = await mountBrowser(undefined, { onList: () => {
      requests++
      return { ok: true, path: '/', entries: [
        { name: 'project', type: 'dir' }, { name: 'project.txt', type: 'file' }, { name: 'other', type: 'dir' },
      ] }
    } })
    const names = () => [...walk(browser.tree)].filter(node => node.props.className?.startsWith('dsh-fs-label')).map(textOf)
    const toggle = checked => [...walk(browser.tree)].find(node => node.type === 'label' && textOf(node) === '只看目录')
      .children[0].props.onChange({ target: { checked } })
    toggle(true)
    await browser.flush()
    assert.deepEqual(names(), ['other', 'project'])
    const input = [...walk(browser.tree)].find(node => node.props.className === 'dsh-fs-filter')
    input.props.onChange({ target: { value: 'PROJ' } })
    await browser.flush()
    assert.deepEqual(names(), ['project'])
    toggle(false)
    await browser.flush()
    assert.deepEqual(names(), ['project', 'project.txt'])
    assert.equal(requests, 1)
  })

  test('部分目录条目可继续加载', async () => {
    const limits = []
    const browser = await mountBrowser(undefined, { onList: ({ path, limit }) => {
      limits.push(limit)
      return { ok: true, path, parent: null, entries: [], hasMore: limit === 500 }
    } })
    assert.match(textOf(browser.tree), /仅显示部分文件/u)
    buttonByText(browser.tree, '加载更多').props.onClick()
    await browser.flush()
    assert.deepEqual(limits, [500, 1000])
    assert.equal(buttonByText(browser.tree, '加载更多'), undefined)
  })

  test('恢复上次目录，目录失效时回到根目录', async () => {
    const requested = []
    await mountBrowser(undefined, { lastDirectory: '/old', onList: ({ path }) => {
      requested.push(path)
      if (path === '/old') return { status: 404, json: { ok: false, code: 'dir-unreadable' } }
      return { ok: true, path, parent: null, entries: [] }
    } })
    assert.deepEqual(requested, ['/old', '/'])
  })

  test('文本预览比较同一服务器内的第二份文件', async () => {
    const paths = []
    const browser = await mountBrowser(({ path }) => {
      paths.push(path)
      const contents = path === '/a.txt' ? 'same\nold\nkeep' : 'same\nnew\nkeep'
      return { ok: true, name: path.slice(1), path, size: contents.length, kind: 'text', text: contents }
    })
    const label = [...walk(browser.tree)].find(node => node.type === 'span' && textOf(node) === 'a.txt' && node.props.onClick)
    label.props.onClick()
    await browser.flush()
    const input = [...walk(browser.tree)].find(node => node.props['aria-label'] === '远程对比文件路径')
    input.props.onChange({ target: { value: '/backup.txt' } })
    await browser.flush()
    buttonByText(browser.tree, '对比远程文件').props.onClick()
    await browser.flush()
    assert.deepEqual(paths, ['/a.txt', '/backup.txt'])
    assert.match(textOf(browser.tree), /- 2  old/u)
    assert.match(textOf(browser.tree), /\+ 2  new/u)
  })

  test('#8 回归：加载中关闭预览，响应到达后不会重新打开', async () => {
    let release
    const browser = await mountBrowser(() => new Promise((resolve) => {
      release = () => resolve({ ok: true, name: 'a.txt', path: '/a.txt', size: 3, mode: '644', kind: 'text', text: 'abc', truncated: false })
    }))
    const label = [...walk(browser.tree)].find((n) => n.type === 'span' && textOf(n) === 'a.txt' && typeof n.props.onClick === 'function')
    label.props.onClick()
    await browser.flush()
    assert.ok([...walk(browser.tree)].some((n) => n.props?.className === 'dsh-fs-preview'), '点击后应显示加载中的预览')

    buttons(browser.tree).find((b) => textOf(b) === '关闭').props.onClick()
    await browser.flush()
    assert.equal([...walk(browser.tree)].some((n) => n.props?.className === 'dsh-fs-preview'), false)

    release()
    await browser.flush()
    assert.equal([...walk(browser.tree)].some((n) => n.props?.className === 'dsh-fs-preview'), false, '已关闭的预览不应被旧响应重新打开')
  })

  test('预览正常完成时仍能显示内容', async () => {
    const browser = await mountBrowser(() => ({ ok: true, name: 'a.txt', path: '/a.txt', size: 3, mode: '644', kind: 'text', text: 'abc', truncated: false }))
    const label = [...walk(browser.tree)].find((n) => n.type === 'span' && textOf(n) === 'a.txt' && typeof n.props.onClick === 'function')
    label.props.onClick()
    await browser.flush()
    const pre = [...walk(browser.tree)].find((n) => n.type === 'pre')
    assert.equal(textOf(pre), 'abc')
  })

  test('同名文件在传输前检查，取消后没有上传，确认后只传一次', async () => {
    const uploads = []
    const browser = await mountBrowser(undefined, { onCheck: () => ({ ok: true, exists: true, size: 456 }), onUpload(meta) {
      uploads.push(meta)
      return { status: 200, body: { ok: true, path: '/sample.txt' } }
    } })
    const drop = [...walk(browser.tree)].find(node => typeof node.props.onDrop === 'function')
    const dropFile = () => drop.props.onDrop({ preventDefault() {}, dataTransfer: { files: [{ name: 'sample.txt', size: 5 }] } })
    dropFile()
    await browser.flush()
    assert.equal(uploads.length, 0)
    assert.match(textOf(browser.tree), /456 B/u)
    buttonByText(browser.tree, '取消').props.onClick()
    await browser.flush()
    assert.equal(uploads.length, 0)
    dropFile()
    await browser.flush()
    buttonByText(browser.tree, '确认覆盖').props.onClick()
    await browser.flush()
    assert.deepEqual(uploads.map(meta => meta.overwrite), [true])
    assert.equal(uploads[0].directory, '/')
    assert.match(textOf(browser.tree), /写入完成 \/sample\.txt/u)
  })

  test('中断后的内容校验能识别同样大小的不同文件', async () => {
    const browser = await mountBrowser(undefined, {
      dom: { crypto: { subtle: { digest: async () => new Uint8Array(32).fill(1).buffer } } },
      onCheck: ({ hashSize }) => ({ ok: true, exists: hashSize !== undefined, size: 5, digest: '02'.repeat(32) }),
      onUpload: () => ({ status: 409, body: { ok: false, code: 'upload-result-unknown' } }),
    })
    const drop = [...walk(browser.tree)].find(node => typeof node.props.onDrop === 'function')
    drop.props.onDrop({ preventDefault() {}, dataTransfer: { files: [{
      name: 'sample.txt', size: 5, arrayBuffer: async () => new Uint8Array(5).buffer,
    }] } })
    await browser.flush()
    await buttonByText(browser.tree, '上传').props.onClick()
    await browser.flush()
    await buttonByText(browser.tree, '校验文件内容').props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree), /目标文件内容不同/u)
  })

  test('顺序上传保留失败文件，冲突暂停且重试重新确认覆盖', async () => {
    const uploads = []
    let failedChecks = 0
    const browser = await mountBrowser(undefined, {
      onCheck: ({ name }) => ({ ok: true, exists: name === 'collision.txt' || (name === 'failed.txt' && ++failedChecks > 1) }),
      onUpload(meta) {
        uploads.push([meta.name, meta.overwrite])
        if (meta.name === 'failed.txt' && !meta.overwrite) {
          return { status: 409, body: { ok: false, code: 'upload-failed' } }
        }
        return { status: 200, body: { ok: true, path: '/' + meta.name } }
      },
    })
    const drop = [...walk(browser.tree)].find(node => typeof node.props.onDrop === 'function')
    drop.props.onDrop({ preventDefault() {}, dataTransfer: {
      files: ['first.txt', 'failed.txt', 'collision.txt'].map(name => ({ name, size: 5 })),
    } })
    await browser.flush()
    buttonByText(browser.tree, '依次上传无冲突文件').props.onClick()
    await browser.flush()
    assert.deepEqual(uploads, [['first.txt', false], ['failed.txt', false]])
    assert.ok(buttonByText(browser.tree, '重试').props.disabled)
    buttonByText(browser.tree, '确认覆盖').props.onClick()
    await browser.flush()
    buttonByText(browser.tree, '重试').props.onClick()
    await browser.flush()
    assert.deepEqual(uploads, [['first.txt', false], ['failed.txt', false], ['collision.txt', true]])
    buttonByText(browser.tree, '确认覆盖').props.onClick()
    await browser.flush()
    assert.deepEqual(uploads.at(-1), ['failed.txt', true])
  })

  test('下载逐项运行并保留失败项供重试', async () => {
    const starts = []
    const saved = []
    const first = Promise.withResolvers()
    const browser = await mountBrowser(undefined, {
      onList: () => ({ ok: true, path: '/', entries: ['a.txt', 'b.txt'].map(name => ({ name, type: 'file', size: 3 })) }),
      async onDownload({ path }) {
        starts.push(path)
        if (starts.length === 1) return first.promise
        return { ok: true, headers: { get: () => null }, blob: async () => new Blob(['abc']) }
      },
      dom: { document: {
        baseURI: 'http://127.0.0.1/',
        head: { appendChild() {} },
        body: { appendChild() {}, removeChild() {} },
        createElement: () => ({ setAttribute() {}, click() { saved.push(this.download) } }),
      } },
    })
    const [downloadA, downloadB] = buttons(browser.tree).filter(node => node.props.title === '下载')
    downloadA.props.onClick()
    downloadB.props.onClick()
    await browser.flush()
    assert.deepEqual(starts, ['/a.txt'])
    buttonByText(browser.tree, '暂停队列').props.onClick()
    await browser.flush()
    first.resolve({ status: 404, json: { ok: false, code: 'not-found' } })
    await browser.flush()
    assert.deepEqual(starts, ['/a.txt'])
    buttonByText(browser.tree, '继续队列').props.onClick()
    await browser.flush()
    assert.deepEqual(starts, ['/a.txt', '/b.txt'])
    assert.deepEqual(saved, ['b.txt'])
    buttonByText(browser.tree, '重试').props.onClick()
    await browser.flush()
    assert.deepEqual(starts, ['/a.txt', '/b.txt', '/a.txt'])
    assert.deepEqual(saved, ['b.txt', 'a.txt'])
  })

  test('上传结果未知时需检查目标目录再操作', async () => {
    const uploads = []
    const browser = await mountBrowser(undefined, { onUpload(meta) {
      uploads.push(meta)
      return uploads.length === 1 ? { status: 502, body: null } : { status: 200, body: { ok: true, path: '/sample.txt' } }
    } })
    const drop = [...walk(browser.tree)].find(node => typeof node.props.onDrop === 'function')
    drop.props.onDrop({ preventDefault() {}, dataTransfer: { files: [{ name: 'sample.txt', size: 5 }] } })
    await browser.flush()
    buttonByText(browser.tree, '上传').props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree), /上传结果待确认/u)
    assert.ok(buttonByText(browser.tree, '选择或拖入文件').props.disabled)
    assert.equal(buttonByText(browser.tree, '重试'), undefined)
    await buttonByText(browser.tree, '核对目标文件').props.onClick()
    await browser.flush()
    assert.match(textOf(browser.tree), /目标文件未找到/u)
    assert.ok(!buttonByText(browser.tree, '选择或拖入文件').props.disabled)
    buttonByText(browser.tree, '重试').props.onClick()
    await browser.flush()
    assert.equal(uploads.length, 1)
    buttonByText(browser.tree, '上传').props.onClick()
    await browser.flush()
    assert.deepEqual(uploads.map(meta => meta.overwrite), [false, false])
    assert.match(textOf(browser.tree), /写入完成/u)
  })
})

test('连接诊断复制固定字段，剪贴板不含服务器地址、路径、用户名或指纹', async () => {
  const clipboard = []
  const fingerprint = 'SHA256:' + 'A'.repeat(43)
  const { routes } = baseRoutes({
    version: () => ({ ok: true, version: '2.6.1', openSsh: 'OpenSSH_for_Windows_9.5p1,' }),
    connect: () => ({ status: 409, json: {
      ok: false, code: 'host-key-changed', message: 'admin@203.0.113.10 C:/secret/key',
      fingerprints: { presented: fingerprint }, openSsh: 'OpenSSH_9.5p1 secret.example',
    } }),
  })
  const panel = loadPanel(routes, { clipboard: value => clipboard.push(value) })
  await connectFirst(panel)
  assert.match(textOf(panel.view.tree), /SHA256:/u)
  await buttonByText(panel.view.tree, '复制脱敏诊断报告').props.onClick()
  await panel.view.flush()
  const { durationMs, ...report } = JSON.parse(clipboard[0])
  assert.ok(Number.isInteger(durationMs) && durationMs >= 0)
  assert.deepEqual(report, {
    panelVersion: '2.6.1', backendVersion: '2.6.1', openSsh: 'OpenSSH_for_Windows_9.5p1',
    phase: 'ssh-connect', code: 'host-key-changed',
  })
})

test('同一会话只在选中至少两台主机时出现在顶部，减少选择时隐藏', async () => {
  const other = { ...PROFILE, id: 'h-test2', name: '数据库', host: 'db.example.com' }
  const panel = loadPanel(baseRoutes().routes, { profiles: [PROFILE, other] })
  await panel.view.flush()
  const shared = tree => [...walk(tree)].find(node => node.props['aria-label']?.startsWith('在同一会话中打开'))
  const select = async (index, checked) => {
    const boxes = [...walk(panel.view.tree)].filter(node => node.props['aria-label']?.startsWith('选入共享聊天'))
    boxes[index].props.onChange({ target: { checked } })
    await panel.view.flush()
  }
  assert.equal(shared(panel.view.tree), undefined)
  await select(0, true)
  assert.equal(shared(panel.view.tree), undefined)
  await select(1, true)
  const header = [...walk(panel.view.tree)].find(node => node.type === 'header')
  assert.equal(shared(header).props['aria-label'], '在同一会话中打开 (2)')
  await select(0, false)
  assert.equal(shared(panel.view.tree), undefined)
})

test('四个卡片工具互斥，切换时保留文件浏览器并清除展开记录', async () => {
  const panel = loadPanel(baseRoutes().routes)
  await connectFirst(panel)
  const click = async label => {
    buttonByText(panel.view.tree, label).props.onClick()
    await panel.view.flush()
  }
  const isExpanded = label => buttonByText(panel.view.tree, label).props['aria-expanded']
  assert.equal(isExpanded('巡检快照'), false)
  assert.equal(buttonByText(panel.view.tree, '编辑'), undefined)
  await click('远程文件')
  await click('巡检快照')
  assert.equal(isExpanded('远程文件'), false)
  assert.ok(findComponent(panel.view.tree, 'FileBrowserSection'))
  assert.equal(panel.storage.get('dsh.ssh-servers.expanded-files.v1'), '[]')
  assert.equal(findComponent(panel.view.tree, 'SnapshotPanel').props.active, true)
  await click('主机管理')
  assert.equal(findComponent(panel.view.tree, 'SnapshotPanel').props.active, false)
  assert.ok(buttonByText(panel.view.tree, '编辑'))
  await click('操作记录')
  assert.equal(buttonByText(panel.view.tree, '编辑'), undefined)
  assert.ok(buttonByText(panel.view.tree, '清空操作记录'))
  await click('操作记录')
  assert.equal(isExpanded('操作记录'), false)
  assert.equal(isExpanded('远程文件'), false)
  await click('主机管理')
  await click('远程文件')
  assert.equal(isExpanded('主机管理'), false)
  assert.equal(isExpanded('远程文件'), true)
})

test('最近访问重新打开文件，预览搜索在多处匹配间前进', async () => {
  const { routes } = baseRoutes({ 'fs-preview': ({ path }) => ({
    ok: true, name: 'config.txt', path, kind: 'text', size: 18, text: 'one\nmatch\nmatch', truncated: false,
  }) })
  const panel = loadPanel(routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree, '远程文件').props.onClick()
  await panel.view.flush()
  const element = findComponent(panel.view.tree, 'FileBrowserSection')
  panel.storage.set('dsh.ssh-servers.recent-files.v1:' + element.props.bindingKey,
    JSON.stringify([{ kind: 'file', path: '/etc/config.txt' }]))
  element.props.onRecentChange()
  await panel.view.flush()
  buttonByText(panel.view.tree, '/etc/config.txt').props.onClick()
  await panel.view.flush()
  const opened = findComponent(panel.view.tree, 'FileBrowserSection')
  const file = panel.runtime.mount(opened.type, opened.props)
  await file.flush()
  assert.ok(panel.calls.some(call => call.name === 'fs-preview' && call.body.path === '/etc/config.txt'))
  buttonByText(file.tree, '搜索预览').props.onClick()
  await file.flush()
  const finder = findComponent(file.tree, 'PreviewText')
  const preview = panel.runtime.mount(finder.type, finder.props)
  const search = [...walk(preview.tree)].find(node => node.props.type === 'search')
  search.props.onChange({ target: { value: 'match' } })
  await preview.flush()
  assert.match(textOf(preview.tree), /第 1\/2 处 · 第 2 行/u)
  buttons(preview.tree).find(node => node.props['aria-label'] === '下一处匹配').props.onClick()
  await preview.flush()
  assert.match(textOf(preview.tree), /第 2\/2 处 · 第 3 行/u)
  assert.equal(textOf([...walk(preview.tree)].find(node => node.type === 'mark')), 'match')
})

test('巡检阈值触发主机卡片提醒，后续正常快照清除提醒', async () => {
  let disk = 90
  const { routes } = baseRoutes({ snapshot: () => ({ ok: true, snapshot: {
    capturedAt: Date.now(), diskUsedPercent: disk, memoryTotalKiB: 1024, memoryAvailableKiB: 512,
    load: [0.2, 0.3, 0.4], services: [],
  } }) })
  const panel = loadPanel(routes)
  await connectFirst(panel)
  const element = findComponent(panel.view.tree, 'SnapshotPanel')
  panel.storage.set(element.props.storageKey, JSON.stringify({ thresholds: { healthDisk: '80' } }))
  const section = panel.runtime.mount(element.type, element.props)
  await buttonByText(section.tree, '采集快照').props.onClick()
  await section.flush()
  await panel.view.flush()
  assert.match(textOf(panel.view.tree), /磁盘使用率 90\.0%/u)
  disk = 50
  await buttonByText(section.tree, '采集快照').props.onClick()
  await section.flush()
  await panel.view.flush()
  assert.doesNotMatch(textOf(panel.view.tree), /磁盘使用率 90\.0%/u)
})

test('连接自检从主机管理运行并显示中止阶段', async () => {
  const { routes } = baseRoutes({ 'connection-probe': () => ({ ok: true, code: 'host-key-unknown', stages: {
    dns: 'pass', handshake: 'pass', fingerprint: 'fail', authentication: 'skip',
  } }) })
  const panel = loadPanel(routes)
  await panel.view.flush()
  buttonByText(panel.view.tree, '主机管理').props.onClick()
  await panel.view.flush()
  const element = findComponent(panel.view.tree, 'ConnectionProbe')
  const probe = panel.runtime.mount(element.type, element.props)
  await buttonByText(probe.tree, '运行连接自检').props.onClick()
  await probe.flush()
  assert.match(textOf(probe.tree), /SSH 握手通过主机指纹失败认证未检查/u)
  const request = panel.calls.find(call => call.name === 'connection-probe')
  assert.equal(request.body.hostId, PROFILE.id)
  assert.deepEqual({ ...request.body, lang: undefined }, { hostId: PROFILE.id, measureTcp: true, lang: undefined })
})

test('连续采集巡检快照后显示指标变化', async () => {
  let disk = 20
  const { routes } = baseRoutes({ snapshot: () => ({ ok: true, snapshot: {
    capturedAt: Date.now(), diskUsedPercent: disk += 10,
    memoryTotalKiB: 1024, memoryAvailableKiB: 512, load: [0.2, 0.3, 0.4], services: [],
  } }) })
  const panel = loadPanel(routes)
  await connectFirst(panel)
  const element = findComponent(panel.view.tree, 'SnapshotPanel')
  const section = panel.runtime.mount(element.type, element.props)
  for (let i = 0; i < 2; i++) {
    buttonByText(section.tree, '采集快照').props.onClick()
    await section.flush()
  }
  assert.match(textOf(section.tree), /30% → 40%/u)
})

test('启用 24 小时趋势时每次仅请求资源并从相邻快照计算 CPU 百分比', async () => {
  let samples = 0
  const { routes } = baseRoutes({ snapshot: () => {
    const index = samples++
    return { ok: true, snapshot: {
      capturedAt: Date.now() - (1 - index) * 300_000, diskUsedPercent: 20,
      memoryTotalKiB: 1024, memoryAvailableKiB: 512, load: [0.2, 0.3, 0.4],
      cpu: [1000 + index * 100, 800 + index * 75], services: [],
    } }
  } })
  const panel = loadPanel(routes)
  await connectFirst(panel)
  const element = findComponent(panel.view.tree, 'SnapshotPanel')
  const section = panel.runtime.mount(element.type, { ...element.props, active: true })
  buttonByText(section.tree, '资源趋势').props.onClick()
  await section.flush()
  const checkbox = [...walk(section.tree)].find(node => node.props.type === 'checkbox')
  assert.equal(checkbox.props.checked, false)
  assert.equal(findComponent(section.tree, 'ResourceTrend'), undefined)
  assert.equal(panel.calls.some(call => call.name === 'snapshot'), false)
  checkbox.props.onChange({ target: { checked: true } })
  await section.flush()
  const sampler = [...panel.intervals.values()].find(timer => timer.delay === 300_000)
  assert.ok(sampler)
  await sampler.fn()
  await section.flush()
  const trend = findComponent(section.tree, 'ResourceTrend')
  assert.equal(trend.props.samples.at(-1).usage, 25)
  assert.equal(trend.props.samples.at(-1).memory, 50)
  assert.equal(panel.storage.get(element.props.storageKey), undefined, '采样不立即写入历史')
  const persist = [...panel.intervals.values()].find(timer => timer.delay === 60_000)
  assert.ok(persist)
  persist.fn()
  await section.flush()
  assert.equal(JSON.parse(panel.storage.get(element.props.storageKey)).samples.length, 2)
  const charts = panel.runtime.mount(trend.type, trend.props)
  const series = [...walk(charts.tree)].filter(node => node.type === 'path' && node.props.fill === 'none')
  assert.match(series[1].props.d, /^M3\.00,.* L297\.00,/u, '两条有效样本应横跨绘图区并以折线连接')
  assert.equal([...walk(charts.tree)].filter(node => node.type === 'time').length, 2)
  assert.ok(panel.calls.filter(call => call.name === 'snapshot').every(call => !('services' in call.body)))
  for (const [label, delay] of [['5 秒', 5000], ['10 秒', 10000], ['30 秒', 30000], ['1 分钟', 60000], ['5 分钟', 300000]]) {
    buttonByText(section.tree, label).props.onClick()
    await section.flush()
    assert.equal(buttonByText(section.tree, label).props['aria-pressed'], true)
    assert.ok([...panel.intervals.values()].some(timer => timer.delay === delay))
  }
  buttonByText(section.tree, '巡检设置').props.onClick()
  await section.flush()
  assert.equal(findComponent(section.tree, 'ResourceTrend'), undefined)
  assert.equal(buttonByText(section.tree, '资源趋势').props['aria-expanded'], false)
  buttonByText(section.tree, '资源趋势').props.onClick()
  await section.flush()
  checkbox.props.onChange({ target: { checked: false } })
  await section.flush()
  assert.equal(findComponent(section.tree, 'ResourceTrend'), undefined)
  assert.equal(buttonByText(section.tree, '5 分钟'), undefined)
  assert.equal([...panel.intervals.values()].some(timer => timer.delay === 300000), false)
})

test('文件浏览器从已加载目录开始聊天并保存重连上下文', async () => {
  const opened = []
  const { routes } = baseRoutes({ 'fs-list': () => ({ ok: true, path: '/srv/demo', parent: '/srv', entries: [] }) })
  const panel = loadPanel(routes, { openSession: id => { opened.push(id) } })
  await connectFirst(panel)
  buttonByText(panel.view.tree, '远程文件').props.onClick()
  await panel.view.flush()
  const file = findComponent(panel.view.tree, 'FileBrowserSection')
  const browser = panel.runtime.mount(file.type, file.props)
  await browser.flush()
  buttonByText(browser.tree, '在此目录开始聊天').props.onClick()
  await panel.view.flush()
  const request = panel.calls.filter(row => row.name === 'connect').at(-1).body
  assert.equal(request.projectPath, '/srv/demo')
  assert.equal(opened.at(-1), request.sessionId)
  assert.equal(JSON.parse(panel.storage.get('dsh.ssh-servers.chat-context:' + request.sessionId)).projectPath, '/srv/demo')
  buttonByText(panel.view.tree, '继续上次聊天').props.onClick()
  await panel.view.flush()
  assert.equal(opened.at(-1), request.sessionId)
  buttonByText(panel.view.tree, '在此新建聊天').props.onClick()
  await panel.view.flush()
  assert.equal(panel.calls.filter(row => row.name === 'connect').at(-1).body.projectPath, '/srv/demo')
})

test('连接默认保留剪贴板，手动复制和启用自动复制均可用', async () => {
  const values = []
  const { routes } = baseRoutes()
  const panel = loadPanel(routes, { clipboard: text => values.push(text) })
  await connectFirst(panel)
  assert.equal(values.length, 0)
  buttonByText(panel.view.tree, '复制巡检提示词').props.onClick()
  await panel.view.flush()
  assert.equal(values.length, 1)
  const another = loadPanel(baseRoutes().routes, { clipboard: text => values.push(text) })
  const setting = [...walk(another.view.tree)].find(node => node.type === 'label' && textOf(node).includes('连接后自动复制巡检提示词'))
  setting.children[0].props.onChange({ target: { checked: true } })
  await connectFirst(another)
  assert.equal(values.length, 2)
})

test('快域名先显示，主机卡片与文件区共享地址隐藏开关', async () => {
  const profile = { ...PROFILE, host: '203.0.113.42' }
  const slow = { ...PROFILE, id: 'h-slow', host: 'slow.example' }
  const fast = { ...PROFILE, id: 'h-fast', host: 'fast.example' }
  const { routes } = baseRoutes({
    resolve: ({ host }) => host === slow.host ? new Promise(() => {}) : { ok: true, ipv4: ['198.51.100.15'], ipv6: [] },
  })
  const panel = loadPanel(routes, { profile, profiles: [profile, slow, fast] })
  await connectFirst(panel)
  assert.match(textOf(panel.view.tree), /198\.\*\*\*\.\*\*\*\.\*\*\*/u)
  buttonByText(panel.view.tree, '远程文件').props.onClick()
  await panel.view.flush()
  let file = findComponent(panel.view.tree, 'FileBrowserSection')
  assert.equal(file.props.hostAddr, '203.***.***.***')
  file.props.addressToggle.props.onClick()
  await panel.view.flush()
  file = findComponent(panel.view.tree, 'FileBrowserSection')
  assert.equal(file.props.hostAddr, profile.host)
  file.props.addressToggle.props.onClick()
  await panel.view.flush()
  assert.equal(findComponent(panel.view.tree, 'FileBrowserSection').props.hostAddr, '203.***.***.***')
})

test('导入具名单跳配置并保留密钥路径，未解析的跳板禁止勾选', async () => {
  const proxyJump = { host: '203.0.113.75', port: 22, username: 'jump', keyPath: '', hostKeyPolicy: 'strict' }
  const row = { name: 'work', username: 'dev', host: '198.51.100.35', port: 2222, keyPath: '/keys/dev', hostKeyPolicy: 'strict', skipped: [], proxyJump }
  const { routes } = baseRoutes({
    'ssh-config': () => ({ ok: true, rows: [row, { ...row, host: undefined, name: 'jump', skipped: ['HostName/User/Port'] }] }),
    credentials: () => STATUS_OK,
  })
  const panel = loadPanel(routes, { profiles: [] })
  await panel.view.flush()
  buttonByText(panel.view.tree, '从 ~/.ssh/config 导入').props.onClick()
  await panel.view.flush()
  const checks = [...walk(panel.view.tree)].filter(node => node.props.type === 'checkbox' && node.props.disabled !== undefined)
  assert.equal(checks.length, 2)
  assert.equal(checks[1].props.disabled, true)
  assert.doesNotMatch(textOf(panel.view.tree), /198\.51\.100\.35|203\.0\.113\.75/u)
  const eye = [...walk(panel.view.tree)].find(node => node.props.title === '显示完整 IP')
  eye.props.onClick()
  await panel.view.flush()
  assert.match(textOf(panel.view.tree), /198\.51\.100\.35/u)
  assert.match(textOf(panel.view.tree), /203\.0\.113\.75/u)
  checks[0].props.onChange({ target: { checked: true } })
  await panel.view.flush()
  buttonByText(panel.view.tree, '导入选中主机').props.onClick()
  await panel.view.flush()
  const saved = JSON.parse(panel.storage.get('dsh.ssh-servers.v1'))
  assert.equal(saved.length, 1)
  assert.equal(saved[0].keyPath, row.keyPath)
  assert.deepEqual(saved[0].proxyJump, proxyJump)
  assert.deepEqual(panel.calls.find(call => call.name === 'credentials').body.proxyJump, proxyJump)
  assert.equal(panel.calls.find(call => call.name === 'credentials').body.hostKeyPolicy, 'strict')
})

test('工作台详情、默认页和导航隐藏可恢复',async()=>{
  const panel=loadPanel(baseRoutes().routes)
  await connectFirst(panel)
  const click=async title=>{buttonByText(panel.view.tree,title).props.onClick();await panel.view.flush()}
  await click('主机管理')
  assert.equal(panel.view.tree.props['data-detail'],true)
  const links=findComponent(panel.view.tree,'QuickLinks')
  const view=panel.runtime.mount(links.type,links.props)
  assert.match(textOf(view.tree),/服务监控/)
  const toggles=[...walk(panel.view.tree)].filter(n=>n.type==='label'&&textOf(n)==='远程文件')
  toggles[0].children[0].props.onChange({target:{checked:false}})
  await panel.view.flush()
  assert.equal(buttonByText(panel.view.tree,'远程文件'),undefined)
  await click('恢复导航')
  assert.ok(buttonByText(panel.view.tree,'远程文件'))
  await click('‹ 返回主机列表')
  assert.equal(panel.view.tree.props['data-detail'],false)
})
test('传输中心同步上传下载进度，退出队列移除任务',async()=>{
  const panel=loadPanel(baseRoutes().routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  const file=findComponent(panel.view.tree,'FileBrowserSection')
  file.props.onTransfers(PROFILE.id,[{name:'a.txt',status:'30%',action:'Download'}])
  await panel.view.flush()
  const el=findComponent(panel.view.tree,'Center')
  const center=panel.runtime.mount(el.type,el.props)
  buttonByText(center.tree,'传输中心 · 1').props.onClick()
  await center.flush()
  assert.match(textOf(center.tree),/a.txt · 下载 · 30%/)
  file.props.onTransfers(PROFILE.id,[])
  await panel.view.flush()
  assert.equal(Object.keys(findComponent(panel.view.tree,'Center').props.jobs).length,0)
})
test('系统信息、进程和 AI 草稿遮蔽地址及敏感行',async()=>{
  const panel=loadPanel(baseRoutes({workspace:()=>({ok:true,output:'Linux\nPRETTY_NAME="Demo"\nup 1 day\n- docker\nnginx active\nPID\npassword=abc\n192.0.2.1'})}).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'巡检快照').props.onClick()
  await panel.view.flush()
  const el=findComponent(panel.view.tree,'Operations')
  const ops=panel.runtime.mount(el.type,el.props)
  buttonByText(ops.tree,'系统与服务').props.onClick()
  await ops.flush()
  const info=findComponent(ops.tree,'Environment')
  const env=panel.runtime.mount(info.type,info.props)
  await env.flush()
  assert.match(textOf(env.tree),/docker · 未找到/)
  const ai=findComponent(env.tree,'AssistantDraft')
  const draft=panel.runtime.mount(ai.type,ai.props)
  buttons(draft.tree)[0].props.onClick()
  await draft.flush()
  const content=[...walk(draft.tree)].find(n=>n.type==='textarea').props.value
  assert.doesNotMatch(content,/password|abc|192\.0\.2\.1/)
  assert.match(content,/nginx active/)
})
test('文件工具新建需确认，非法名称禁用',async()=>{
  const panel=loadPanel(baseRoutes({workspace:()=>({ok:true})}).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  const el=findComponent(panel.view.tree,'FileBrowserSection')
  const files=panel.runtime.mount(el.type,el.props)
  await files.flush()
  const desk=findComponent(files.tree,'FileDesk')
  const view=panel.runtime.mount(desk.type,desk.props)
  const input=async value=>{[...walk(view.tree)].find(n=>n.type==='input').props.onChange({target:{value}});await view.flush()}
  await input('../x')
  assert.equal(buttonByText(view.tree,'新建文件').props.disabled,true)
  await input('demo.txt')
  buttonByText(view.tree,'新建文件').props.onClick()
  await view.flush()
  assert.equal(panel.calls.some(c=>c.body?.action==='create'),false)
  await buttonByText(view.tree,'确认操作').props.onClick()
  await view.flush()
  assert.ok(panel.calls.some(c=>c.body?.action==='create'&&c.body.path==='/demo.txt'&&c.body.confirm))
})

async function previewInDesk(kind){
  const panel=loadPanel(baseRoutes({
    'fs-list':()=>({ok:true,path:'/',entries:[{type:'file',name:'sample',size:15}]}),
    'fs-preview':()=>({ok:true,kind,name:'sample',path:'/sample',size:15,...(kind==='text'?{text:'const x = x',digest:'ab'.repeat(32)}:{mime:'image/png',base64:''})})
  }).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  const file=findComponent(panel.view.tree,'FileBrowserSection')
  const browser=panel.runtime.mount(file.type,file.props)
  await browser.flush()
  ;[...walk(browser.tree)].find(n=>n.props.className?.startsWith('dsh-fs-label')).props.onClick()
  await browser.flush()
  return {panel,browser}
}
test('图片预览缩放旋转并重置，不读取本地图片',async()=>{
  const {panel,browser}=await previewInDesk('image')
  const element=findComponent(browser.tree,'ImageViewer')
  const viewer=panel.runtime.mount(element.type,element.props)
  const click=async title=>{buttonByText(viewer.tree,title).props.onClick();await viewer.flush()}
  const style=()=>[...walk(viewer.tree)].find(n=>n.type==='img').props.style
  await click('+')
  await click('旋转')
  assert.equal(style().width,'125%')
  assert.equal(style().transform,'rotate(90deg)')
  await click('125%')
  assert.equal(style().width,'100%')
  assert.equal(style().transform,'rotate(0deg)')
})
test('编辑器高亮当前行，替换只写草稿，不自动保存远端',async()=>{
  const {panel,browser}=await previewInDesk('text')
  buttonByText(browser.tree,'编辑远程文本').props.onClick()
  await browser.flush()
  const code=findComponent(browser.tree,'CodeField')
  const editor=panel.runtime.mount(code.type,code.props)
  const inputs=[...walk(editor.tree)].filter(n=>n.type==='input')
  inputs[0].props.onChange({target:{value:'x'}})
  inputs[1].props.onChange({target:{value:'y'}})
  await editor.flush()
  assert.ok([...walk(editor.tree)].some(n=>n.type==='mark'&&textOf(n)==='const'))
  assert.ok(buttonByText(editor.tree,'下一处 2'))
  buttonByText(editor.tree,'全部替换').props.onClick()
  await browser.flush()
  assert.equal(findComponent(browser.tree,'CodeField').props.value,'const y = y')
  assert.equal(panel.calls.some(c=>c.name.startsWith('fs-upload')),false)
})

test('巡检页收起后仍检查已配置的证书，隐私模式停止检查',async()=>{
  const panel=loadPanel(baseRoutes({workspace:()=>({ok:true,output:'notAfter=Jan 01 00:00:00 2020 GMT'})}).routes)
  await connectFirst(panel)
  const el=findComponent(panel.view.tree,'Operations')
  panel.storage.set('dsh.site:'+el.props.binding,JSON.stringify('demo.example'))
  const view=panel.runtime.mount(el.type,{...el.props,active:false})
  await view.flush()
  view.unmount()
  assert.match(textOf(view.tree),/证书已到期/)
  const hidden=panel.runtime.mount(el.type,{...el.props,active:false,privacy:true})
  await hidden.flush()
  assert.equal(textOf(hidden.tree),'')
  assert.equal(panel.calls.filter(c=>c.body?.action==='certificate').length,1)
})

test('目录收藏、文件对比、编辑器和悬浮提示同步隐藏 IP，原路径仍能读取',async()=>{
  const ip='192.0.2.18'
  const other='2001:db8::abcd'
  const path='/'+ip+'/config'
  const panel=loadPanel(baseRoutes({
    'fs-list':()=>({ok:true,path:'/',entries:[{name:'config',type:'file',size:64}]}),
    'fs-preview':body=>({ok:true,kind:'text',name:body.path,path:body.path,size:64,text:body.path===path?other:ip,digest:'aa'.repeat(32)})
  }).routes)
  await connectFirst(panel)
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  const file=findComponent(panel.view.tree,'FileBrowserSection')
  panel.storage.set('dsh.ssh-servers.favorite-directories.v1:'+file.props.bindingKey,JSON.stringify([{path,label:other}]))
  for(const revealAddress of [false,true]){
    const browser=panel.runtime.mount(file.type,{...file.props,revealAddress})
    await browser.flush()
    buttonByText(browser.tree,'管理目录收藏').props.onClick()
    ;[...walk(browser.tree)].find(n=>n.props.className?.startsWith('dsh-fs-label')).props.onClick()
    await browser.flush()
    ;[...walk(browser.tree)].find(n=>n.props.placeholder==='/etc/example.conf').props.onChange({target:{value:path}})
    await browser.flush()
    buttonByText(browser.tree,'对比远程文件').props.onClick()
    await browser.flush()
    assert.ok(panel.calls.some(c=>c.name==='fs-preview'&&c.body.path===path))
    assert.ok(findComponent(browser.tree,'AssistantDraft'))
    const visible=textOf(browser.tree)+[...walk(browser.tree)].map(n=>n.props.title||((n.type==='input')?n.props.value:'')).join(' ')
    for(const value of [ip,other])assert.equal(visible.includes(value),revealAddress)
    buttonByText(browser.tree,'编辑远程文本').props.onClick()
    await browser.flush()
    assert.equal(!!findComponent(browser.tree,'CodeField'),revealAddress)
    browser.unmount()
  }
})
test('心跳发现主机断开后自动重新遮挡 IP',async()=>{
  const state=baseRoutes()
  const panel=loadPanel(state.routes,{profile:{...PROFILE,host:'192.0.2.20'}})
  await connectFirst(panel)
  const eye=[...walk(panel.view.tree)].find(n=>n.props.title==='显示完整 IP')
  eye.props.onClick()
  await panel.view.flush()
  assert.match(textOf(panel.view.tree),/192\.0\.2\.20/)
  state.setState(NOT_CONNECTED)
  await panel.poll()
  assert.doesNotMatch(textOf(panel.view.tree),/192\.0\.2\.20/)
})
test('编辑主机时隐藏元数据中的地址并保留原始输入', async () => {
  const value = 'dev-192.0.2.21'
  const profile = { ...PROFILE, group: value, note: value, tags: value, keyPath: value, username: value, name: value }
  const panel = loadPanel(baseRoutes().routes, { profile })
  await connectFirst(panel)
  for (const action of ['主机管理', '编辑']) {
    buttonByText(panel.view.tree, action).props.onClick()
    await panel.view.flush()
  }
  const fields = () => [...walk(panel.view.tree)].filter(n => n.type === 'input' && n.props.value === value)
  assert.equal(fields().length, 6)
  assert.ok(fields().every(n => n.props.type === 'password'))
  ;[...walk(panel.view.tree)].find(n => n.props.title === '显示完整 IP').props.onClick()
  await panel.view.flush()
  assert.equal(fields().length, 6)
  assert.ok(fields().every(n => n.props.type === 'text'))
})
test('主机历史仅回填当前主机，不写凭据，过滤重复版本',async()=>{
  const panel=loadPanel(baseRoutes().routes)
  await connectFirst(panel)
  const rows=[{...PROFILE,id:'other',name:'other'}, {...PROFILE,name:'旧名称',host:'192.0.2.9'}]
  panel.storage.set('dsh.ssh-servers.profile-history.v1',JSON.stringify([{at:12345,rows},{at:12344,rows}]))
  buttonByText(panel.view.tree,'主机管理').props.onClick()
  await panel.view.flush()
  const revisions=buttons(panel.view.tree).filter(n=>textOf(n).includes('旧名称'))
  assert.equal(revisions.length,1)
  assert.ok(!textOf(revisions[0]).includes('192.0.2.9'))
  revisions[0].props.onClick()
  await panel.view.flush()
  assert.equal([...walk(panel.view.tree)].find(n=>n.props.id==='dsh-ssh-name').props.value,'旧名称')
  assert.equal(panel.calls.filter(c=>c.name==='credentials').length,0)
})
test('CPU 告警使用连续采样，负载恢复后清除',async()=>{
  let t=1000
  const samples=[[100,10],[200,15],[300,100]]
  const panel=loadPanel(baseRoutes({snapshot:()=>({ok:true,snapshot:{
    capturedAt:t+=1000,cpu:samples.shift(),diskUsedPercent:30,memoryTotalKiB:1024,memoryAvailableKiB:512,
    load:[0.2,0.3,0.4],services:[]
  }})}).routes)
  await connectFirst(panel)
  const element=findComponent(panel.view.tree,'SnapshotPanel')
  panel.storage.set(element.props.storageKey,JSON.stringify({thresholds:{CPU:'90'}}))
  const section=panel.runtime.mount(element.type,element.props)
  for(const expected of [false,true,false]){
    await buttonByText(section.tree,'采集快照').props.onClick()
    await section.flush()
    await panel.view.flush()
    assert.equal(textOf(panel.view.tree).includes('CPU 95.0%'),expected)
  }
})
test('窄面板收纳视图按钮，快捷键更新和卸载时移除旧监听', async () => {
  const handlers = new Set()
  let resize, focused=0, disconnected=false
  const root={closest:()=>null, ownerDocument:{
    addEventListener:(type,fn)=>{if(type==='keydown')handlers.add(fn)},
    removeEventListener:(type,fn)=>{if(type==='keydown')handlers.delete(fn)}
  }}
  const panel=loadPanel(baseRoutes().routes,{
    beforeEffects:tree=>{
      tree.props.ref.current=root
      const search=[...walk(tree)].find(n=>n.props.type==='search')
      if(search)search.props.ref.current={focus:()=>focused++}
    },
    dom:{ResizeObserver:class{
      constructor(fn){resize=width=>fn([{contentRect:{width}}])}
      observe(el){assert.equal(el,root)}
      disconnect(){disconnected=true}
    }}
  })
  for(const width of [580,329,190,330,900]){
    resize(width)
    await panel.view.flush()
    assert.equal(textOf(panel.view.tree).includes('视图选项'),width<330)
    assert.ok(buttonByText(panel.view.tree,'隐私模式'))
  }
  const key=k=>handlers.forEach(fn=>fn({key:k,shiftKey:true,ctrlKey:true,preventDefault(){}}))
  const change=async value=>{
    const select=[...walk(panel.view.tree)].find(n=>n.type==='select'&&textOf(n).includes('Ctrl+Shift+F'))
    select.props.onChange({target:{value}})
    await panel.view.flush()
    assert.equal(handlers.size,1)
  }
  key('f')
  assert.equal(focused,1)
  await change('H')
  key('f')
  assert.equal(focused,1)
  key('h')
  assert.equal(focused,2)
  await change('')
  key('h')
  assert.equal(focused,2)
  panel.view.unmount()
  assert.equal(handlers.size,0)
  assert.ok(disconnected)
})
test('配置历史独立保留二十次，另一台沿用旧备份，过滤密码和私钥字段',async()=>{
  const other={...PROFILE,id:'h-second',name:'other',host:'other.example'}
  const panel=loadPanel(baseRoutes({credentials:()=>({...STATUS_OK,invalidated:0})}).routes,{profiles:[PROFILE,other]})
  panel.storage.set('dsh.ssh-servers.profile-history.v1',JSON.stringify([{at:123,
    rows:[{...other,name:'backup',password:'fake-password',passphrase:'fake-phrase'}]}]))
  await connectFirst(panel)
  for(let i=0;i<23;i++){
    if(!buttonByText(panel.view.tree,'编辑')){
      buttonByText(panel.view.tree,'主机管理').props.onClick()
      await panel.view.flush()
    }
    buttonByText(panel.view.tree,'编辑').props.onClick()
    await panel.view.flush()
    const field=[...walk(panel.view.tree)].find(n=>n.props.id==='dsh-ssh-name')
    field.props.onChange({target:{value:'version'+i}})
    await panel.view.flush()
    buttonByText(panel.view.tree,'保存主机').props.onClick()
    await panel.view.flush()
  }
  const read=id=>JSON.parse(panel.storage.get('dsh.ssh-servers.revisions.v2:'+id))
  const history=read(PROFILE.id)
  assert.equal(history.length,20)
  assert.equal(history[0].profile.name,'version21')
  assert.equal(history.at(-1).profile.name,'version2')
  assert.deepEqual(read(other.id).map(item=>item.profile.name),['backup'])
  assert.doesNotMatch(JSON.stringify([...history,...read(other.id)]),/password|passphrase|keyPath|fake-/)
  assert.equal(JSON.parse(panel.storage.get('dsh.ssh-servers.profile-history.v1')).length,5)
})
test('释放目录缓存同步刷新正在展示的搜索结果',async()=>{
  const panel=loadPanel(baseRoutes().routes,{dom:{setTimeout:(fn,delay)=>setTimeout(fn,delay===160?1:delay).unref()}})
  await connectFirst(panel)
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  const file=findComponent(panel.view.tree,'FileBrowserSection')
  buttonByText(panel.view.tree,'远程文件').props.onClick()
  await panel.view.flush()
  file.props.onListing('/demo',[{name:'qa-test-data',type:'file'}])
  ;[...walk(panel.view.tree)].find(n=>n.props.type==='search').props.onChange({target:{value:'qa-test-data'}})
  for (let i = 0; i < 50 && !textOf(panel.view.tree).includes('demo/qa-test-data'); i++) {
    await panel.view.flush()
    await new Promise(resolve => setTimeout(resolve, 5))
  }
  assert.match(textOf(panel.view.tree),/demo\/qa-test-data/)
  const el=findComponent(panel.view.tree,'Center')
  const center=panel.runtime.mount(el.type,el.props)
  buttonByText(center.tree,'存储').props.onClick()
  await center.flush()
  buttonByText(center.tree,'释放目录缓存').props.onClick()
  await panel.view.flush()
  assert.doesNotMatch(textOf(panel.view.tree),/demo\/qa-test-data/)
})
