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
import { fileURLToPath } from 'node:url'

const HERE = path.dirname(fileURLToPath(import.meta.url))
const source = fs.readFileSync(path.join(HERE, '..', 'client.js'), 'utf8')

// ---------------- 最小 hooks 运行时 ----------------

function depsChanged(a, b) {
  if (a === undefined || b === undefined) return true
  if (a.length !== b.length) return true
  return a.some((value, i) => !Object.is(value, b[i]))
}

function createRuntime() {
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
function loadPanel(routes, { sessionId = 'sess-panel01', lastSession, onUpload, dom, clipboard, openSession = () => {}, profile = PROFILE, profiles = [profile] } = {}) {
  const runtime = createRuntime()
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
  assert.match(textOf(panel.view.tree), /面板 2\.3\.0 · 后端 2\.1\.0/u)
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

describe('FileBrowserSection（真实 client.js）', () => {
  async function mountBrowser(previewHandler, options) {
    const { routes } = baseRoutes({
      'fs-list': options?.onList ?? (() => ({
        ok: true, path: '/', parent: null,
        entries: [{ name: 'a.txt', type: 'file', size: 3, mtimeMs: 0, mode: '644' }],
      })),
      'fs-preview': previewHandler,
      'fs-upload/check': options?.onCheck ?? (() => ({ ok: true, exists: false })),
      'fs-download-raw': options?.onDownload,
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
    version: () => ({ ok: true, version: '2.3.0', openSsh: 'OpenSSH_for_Windows_9.5p1,' }),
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
    panelVersion: '2.3.0', backendVersion: '2.3.0', openSsh: 'OpenSSH_for_Windows_9.5p1',
    phase: 'ssh-connect', code: 'host-key-changed',
  })
})

test('卡片工具只展开所选内容，远程文件可独立展开', async () => {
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
  assert.equal(findComponent(panel.view.tree, 'SnapshotPanel').props.active, true)
  await click('主机管理')
  assert.equal(findComponent(panel.view.tree, 'SnapshotPanel').props.active, false)
  assert.ok(buttonByText(panel.view.tree, '编辑'))
  await click('操作记录')
  assert.equal(buttonByText(panel.view.tree, '编辑'), undefined)
  assert.ok(buttonByText(panel.view.tree, '清空操作记录'))
  await click('操作记录')
  assert.equal(isExpanded('操作记录'), false)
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
  assert.equal(Object.keys(request.body).filter(key => key !== 'lang').join(), 'hostId')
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
