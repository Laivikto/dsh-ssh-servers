    function HostsPanel(props) {
          const {
            sessionId, useWorkspaces, t: panelT,
          } = props
          const tt = typeof panelT === 'function' ? panelT : t
          const useWorkspacesHook = typeof useWorkspaces === 'function' ? useWorkspaces : () => undefined
          const workspaceId = useWorkspacesHook((snapshot) => {
            if (!snapshot || !Array.isArray(snapshot.items)) return undefined
            for (const item of snapshot.items) {
              if (Array.isArray(item.sessionIds) && item.sessionIds.includes(sessionId)) return item.workspaceId
            }
            return undefined
          })
          const [profiles, setProfiles] = useState(() => loadProfiles())
          const [profileStorageFailed, setProfileStorageFailed] = useState(false)
          const [commands, setCommands] = useState(() => readLocalList(COMMANDS_KEY)
            .filter(row => typeof row?.name === 'string' && typeof row.command === 'string').slice(0, 20))
          const commitProfiles = next => {
            const saved = saveProfiles(next)
            setProfileStorageFailed(!saved)
            setProfiles([...next])
            return saved
          }
          const updateCommands = next => {
            try {
              localStorage.setItem(COMMANDS_KEY, JSON.stringify(next))
              setCommands(next)
              return true
            } catch {
              setProfileStorageFailed(true)
              return false
            }
          }
          const draggedProfile = useRef(null)
          const reorderProfile = (from, to) => {
            if (from === to || (profiles[from]?.pinned === true) !== (profiles[to]?.pinned === true)) return
            const next = [...profiles]
            next.splice(to, 0, next.splice(from, 1)[0])
            commitProfiles(next)
          }
          const moveProfile = (id, offset) => {
            const from = profiles.findIndex(profile => profile.id === id)
            if (from < 0) return
            const pinned = profiles[from].pinned === true
            let to = from + offset
            while (profiles[to] && (profiles[to].pinned === true) !== pinned) to += offset
            if (!profiles[to]) return
            reorderProfile(from, to)
          }
          const [selectedHosts, setSelectedHosts] = useState([])
          const [hostSets, setHostSets] = useState(loadHostSets)
          const [setName, setSetName] = useState('')
          const [comparison, setComparison] = useState(null)
          const [serverVersion, setServerVersion] = useState(undefined)
          const [localOpenSsh, setLocalOpenSsh] = useState(null)
          const comparisonRequest = useRef(null)
          const [sharedChatLink, setSharedChatLink] = useState(undefined)
          const batchRunning = useRef(false)
          const [diagnosis, setDiagnosis] = useState(null)
          const [jobs,updateJobs]=useState({})
          const transferChange=useCallback((id,rows)=>updateJobs(prev=>{
            if(!rows.length&&!prev[id])return prev
            const next={...prev}
            if(rows.length)next[id]=rows
            else delete next[id]
            return next
          }),[])
          const [systemLink,openSystem]=useState('')
          const [focusHost,focus]=useState('')
          const [layout,arrange]=useSetting('dsh.layout.v2',{})
          const [defaults,defaultTo]=useSetting('dsh.defaults',{})
          const [activeCardTools, setActiveCardTools] = useState({})
          const [recentTargets, setRecentTargets] = useState({})
          const [recentRevision, refreshRecentFiles] = useState(0)
          const [warnings, setWarnings] = useState({})
          const [, refreshActivity] = useState(0)
          const [importPreview, setImportPreview] = useState(null)
          const [restoreRows, setRestoreRows] = useState(null)
          const [configRows, setConfigRows] = useState(null)
          const loadConfig = async () => {
            setBusy('ssh-config')
            setError('')
            setConfigRows(null)
            setImportPreview(null)
            try {
              const { rows } = await api('ssh-config', {})
              setConfigRows(rows.map(row => ({ ...row, selected: false, authMode: 'key' })))
            } catch (failure) { setError(formatError(failure)) }
            finally { setBusy(null) }
          }
          const importConfig = async () => {
            setBusy('ssh-config')
            setError('')
            const next = [...profiles]
            const failed = new Set()
            let imported = 0
            try {
              for (const row of configRows) {
                if (!row.selected || row.skipped.length || next.length >= MAX_PROFILES || next.some(p => importTarget(p) === importTarget(row))) continue
                const settings = backupProfile(row)
                if (!settings) continue
                const profile = { ...settings, id: newId(), keyPath: row.keyPath, updatedAt: Date.now() }
                try {
                  if (row.keyPath) await api('credentials', { hostId: profile.id, ...bindingOfProfile(profile),
                    keyPath: row.keyPath, hostKeyPolicy: profile.hostKeyPolicy, name: profile.name })
                  next.push(profile)
                  imported++
                } catch {
                  failed.add(row)
                }
              }
              if (imported > 0) commitProfiles(next)
              setConfigRows(failed.size ? configRows.filter(row => failed.has(row)) : null)
              setNotice(failed.size ? label('hostImportPartial').replace('{done}', imported).replace('{failed}', failed.size)
                : label('backupSaved'))
            } catch (failure) { setError(formatError(failure)) }
            finally { setBusy(null) }
          }
          const backupInput = useRef(null)
          const exportProfiles = () => {
            const servers = profiles.map(profile => {
              const settings = backupProfile(profile)
              return settings && { ...settings, favorites: readFavorites(favoriteKey(profileKey([profile]))) }
            }).filter(Boolean)
            const blob = new Blob([JSON.stringify({ version: 1, servers }, null, 2)], { type: 'application/json' })
            const url = URL.createObjectURL(blob)
            const link = document.createElement('a')
            link.href = url
            link.download = 'dsh-ssh-servers.json'
            link.click()
            setTimeout(() => URL.revokeObjectURL(url), 1000)
          }
          const previewImport = async file => {
            setConfigRows(null)
            setImportPreview(null)
            setRestoreRows(null)
            setError('')
            if (!file) return
            try {
              if (file.size > 16 * 1024 * 1024) throw Error()
              const data = JSON.parse(await file.text())
              if (data.version !== 1 || !Array.isArray(data.servers) || data.servers.length > MAX_PROFILES) throw Error()
              const rows = data.servers.map(row => {
                const profile = backupProfile(row)
                if (!profile) throw Error()
                return { profile, favorites: normalizeFavorites(row.favorites) }
              })
              setImportPreview(rows)
            } catch { setError(text(tt, 'backupInvalid', zh.backupInvalid)) }
          }
          const importTarget = row => JSON.stringify([(row.host ?? '').toLowerCase().replace(/^\[(.*)\]$/u, '$1'), Number(row.port), row.username, row.authMode, row.proxyJump ?? null])
          const profileTargets = new Set(profiles.map(importTarget))
          const selectedConfig = (configRows ?? []).filter(row => row.selected)
          const selectedTargets = new Set(selectedConfig.map(importTarget))
          const currentChatBinding = chatContext(sessionId)?.binding
          const knownTargets = new Set(profileTargets)
          const additions = (importPreview ?? []).filter(({ profile }) => {
            const target = importTarget(profile)
            if (knownTargets.has(target)) return false
            knownTargets.add(target)
            return true
          })
          const accepted = additions.slice(0, Math.max(0, MAX_PROFILES - profiles.length))
          const restoredSettings = restoreRows ? new Map(restoreRows.map(profile => [importTarget(profile), profile])) : null
          const restoredCount = restoredSettings ? profiles.filter(profile => restoredSettings.has(importTarget(profile))).length : 0
          const applyImport = () => {
            const next = profiles.map(profile => {
              const backup = restoredSettings?.get(importTarget(profile))
              if (!backup) return profile
              const { name, group, note, tags, addressMode, pinned, autoReconnect } = backup
              return { ...profile, name, group, note, tags, addressMode, pinned, autoReconnect }
            })
            for (const { profile, favorites } of accepted) {
              const saved = { ...profile, id: newId(), keyPath: '', updatedAt: Date.now() }
              next.push(saved)
              if (favorites.length) {
                try { localStorage.setItem(favoriteKey(profileKey([saved])), JSON.stringify(favorites)) }
                catch { /* 主机配置仍可导入。 */ }
              }
            }
            commitProfiles(next)
            setImportPreview(null)
            setRestoreRows(null)
            setNotice(text(tt, 'backupSaved', zh.backupSaved))
          }
          const [hostQuery, setHostQuery] = useState('')
          const [hostGroup, setHostGroup] = useState('')
          const groups = useMemo(() => {
            const names = profiles.map(profile => profile.group)
            return [...new Set(names.filter(group => typeof group === 'string' && group))]
          }, [profiles])
          const [overview, setOverview] = useState(null)
          const [loadingOverview, setLoadingOverview] = useState(false)
          const overviewRequest = useRef(null)
          useEffect(() => () => overviewRequest.current?.abort(), [])
          const selectedGroup = groups.includes(hostGroup) ? hostGroup : ''
          const query = useDelayed(hostQuery.trim().toLowerCase())
          const [compact, density] = useSetting('dsh.compact',false)
          const [privacy, protect] = useSetting('dsh.private',false)
          useEffect(() => {
            if (typeof CustomEvent !== 'undefined') window.dispatchEvent(new CustomEvent('dsh-private-view'))
          },[privacy])
          const [expiry, renew] = useSetting('dsh.expiry',{})
          const [folded, fold] = useSetting('dsh.folded',[])
          const [grouped, groupBy] = useSetting('dsh.grouped',true)
          const searchBox = useRef(null)
          const [caps,setCaps]=useState(null)
          const [,refreshListings]=useState(0)
          useEffect(()=>{
            const redraw=()=>refreshListings(n=>n+1)
            listingListeners.add(redraw)
            return ()=>listingListeners.delete(redraw)
          },[])
          const [viewModes, setViewModes] = useSetting('dsh.view-modes',{})
          const [searchKey, changeKey] = useSetting('dsh.searchKey','F')
          const shortcut = ['F','J','K','H',''].includes(searchKey) ? searchKey : 'F'
          const [narrow, resize] = useState(false)
          useEffect(() => {
            const root = panelRoot.current
            if (!root || typeof ResizeObserver === 'undefined') return
            const observer = new ResizeObserver(([entry]) => resize(entry.contentRect.width < 330))
            observer.observe(root)
            return () => observer.disconnect()
          }, [])
          useEffect(() => {
            const focusSearch = e => {
              const input = searchBox.current
              if (!shortcut || !input || privacy || focusHost || e.defaultPrevented || e.repeat || e.altKey || e.isComposing) return
              if ((e.ctrlKey || e.metaKey) && e.shiftKey && e.key.toUpperCase() === shortcut) {
                e.preventDefault()
                input.focus()
              }
            }
            const owner = panelRoot.current?.ownerDocument
            owner?.addEventListener('keydown',focusSearch)
            return () => owner?.removeEventListener('keydown',focusSearch)
          },[privacy,shortcut,focusHost])
          const recentByProfile = useMemo(() => new Map(profiles.map(profile => [
            profile.id, readRecentFiles(profileKey([profile])),
          ])), [profiles, recentRevision])
          const recentSearch = useMemo(() => query ? new Map([...recentByProfile].map(([id, items]) => [
            id, items.filter(item => item.path.toLowerCase().includes(query)),
          ])) : new Map(), [query, recentByProfile])
          const visibleProfiles = useMemo(() => profiles.filter(profile => {
            const group = typeof profile.group === 'string' ? profile.group : ''
            return (!selectedGroup || group === selectedGroup)
              && ([profile.name, group, profile.note, profile.tags].some(value => value?.toLowerCase().includes(query)) || recentSearch.get(profile.id)?.length)
          }).sort((a, b) => Number(b.pinned === true) - Number(a.pinned === true)), [profiles, selectedGroup, query, recentSearch])
          const [form, setForm] = useState(null)
          const [busy, setBusy] = useState(null)
          const [error, setError] = useState('')
          const [notice, setNotice] = useState('')
          useNoticeTimeout(notice,setNotice)
          useFeedback(error,notice)
          const [addresses, setAddresses] = useState({})
          const [status, setStatus] = useState({})
          const [statusTick, setStatusTick] = useState(0)
          const [pendingDelete, setPendingDelete] = useState(null)
          const [keyPick, setKeyPick] = useState({ open: false, loading: false, dir: '', files: [] })
          const [liveConn, setLiveConn] = useState({})
          const [fsOpen, setFsOpen] = useState(() => {
            try { return new Map(JSON.parse(localStorage.getItem('dsh.ssh-servers.expanded-files.v1') ?? '[]').map(id => [id, true])) }
            catch { return new Map() }
          })
          const selectCardTool = (hostId, tool) => {
            setPendingDelete(null)
            openSystem('')
            focus(tool?hostId:'')
            if(tool)panelRoot.current?.scrollTo?.({top:0})
            setActiveCardTools(previous => ({ ...previous, [hostId]: tool }))
            // 收起时保留已挂载的浏览器及传输队列，删除主机时再清除。
            const expanded = tool === 'fsTitle'
            if (tool !== null && (fsOpen.get(hostId) === true) === expanded) return
            const next = new Map(fsOpen)
            if (tool === null) next.delete(hostId)
            else next.set(hostId, expanded)
            setFsOpen(next)
            try { localStorage.setItem('dsh.ssh-servers.expanded-files.v1', JSON.stringify([...next].filter(([, open]) => open).map(([id]) => id))) }
            catch { /* 本地存储不可用时仍保留当前面板的选择。 */ }
          }
          // 每台主机的 IP 是否明文显示（默认打码）
          const [eyeOpen, setEyeOpen] = useState({})
          const lastOnline=useRef(new Set())
          useEffect(()=>{
            const online=new Set(Object.keys(liveConn).filter(id=>liveConn[id]?.state==='alive'))
            const dropped=[...lastOnline.current].filter(id=>!online.has(id))
            lastOnline.current=online
            if(!dropped.length)return
            setEyeOpen(prev=>Object.fromEntries(Object.entries(prev).filter(([id])=>!dropped.includes(id))))
            clearListingCaches()
          },[liveConn])
          const shownAddress = (id, value) => eyeOpen[id] ? value : maskIpText(value)
          const addressEye = id => h('button', {
            type: 'button', className: 'dsh-ssh-eye dsh-ssh-eye-inline',
            title: text(tt, eyeOpen[id] ? 'hideIp' : 'showIp', eyeOpen[id] ? '隐藏完整 IP' : '显示完整 IP'),
            'aria-pressed': eyeOpen[id] === true,
            onClick: () => setEyeOpen(previous => ({ ...previous, [id]: !previous[id] })),
          }, h(eyeOpen[id] ? EyeOpenIcon : EyeOffIcon))
          const [autoCopy, setAutoCopy] = useState(() => {
            try { return localStorage.getItem('dsh.ssh-servers.auto-copy') === '1' } catch { return false }
          })
          const [recentProjects, setRecentProjects] = useState(() => {
            try { return JSON.parse(localStorage.getItem('dsh.ssh-servers.recent-projects')) ?? {} } catch { return {} }
          })
          useEffect(() => {
            try { localStorage.setItem('dsh.ssh-servers.recent-projects', JSON.stringify(recentProjects)) }
            catch { /* Projects remain available in the current panel. */ }
          }, [recentProjects])
          const [chatReady, setChatReady] = useState({})
          // 每台主机最近一次「本面板改变连接状态」的时间：早于它发出的心跳结果已过时，不能覆盖新状态
          const [lostConnections, setLostConnections] = useState([])
          const connStamp = useRef({})
          const mounted = useRef(true)
          const panelRoot = useRef(null)
          useEffect(() => rememberDockWidth(ctx.layout, panelRoot.current), [])
          // 挂载时显式置 true：StrictMode 会「挂载→清理→再挂载」，
          // 只在清理里置 false 会让第二次挂载后一直认为已卸载，
          // 连接按钮会永远卡在「正在连接…」。
          useEffect(() => {
            mounted.current = true
            return () => {
              mounted.current = false
              comparisonRequest.current?.abort()
            }
          }, [])
          const [refreshReady, setRefreshReady] = useState(() => typeof window.requestIdleCallback !== 'function')
          useEffect(() => {
            if (typeof window.requestIdleCallback !== 'function') return
            const id = window.requestIdleCallback(() => setRefreshReady(true), { timeout: 1000 })
            return () => window.cancelIdleCallback(id)
          }, [])
          const keys = useMemo(() => profileKey(profiles), [profiles])

          useEffect(() => {
            if (!refreshReady) return
            const controller = new AbortController()
            api('version', {}, AbortSignal.any([controller.signal, AbortSignal.timeout(8000)]))
              .then(data => {
                if (!controller.signal.aborted) {
                  setServerVersion(typeof data.version === 'string' ? data.version : null)
                  setCaps(data.transfers?.part===MiB && data.transfers.download===256*MiB ? data.transfers : null)
                  setLocalOpenSsh(data.openSsh)
                }
              })
              .catch(() => {
                if (!controller.signal.aborted) setServerVersion(null)
              })
            return () => controller.abort()
          }, [refreshReady])

          useEffect(() => {
            if (!refreshReady) return
            const hostIds = profiles.map(profile => profile.id)
            if (hostIds.length === 0) return undefined
            let cancelled = false
            let inFlight = false
            const controller = new AbortController()
            const pollConnections = async () => {
              // 慢请求未完成时跳过本轮，避免心跳结果乱序覆盖。
              if (cancelled || inFlight || (typeof document !== 'undefined' && document.hidden === true)) return
              // 单请求批量取状态：以前是每台主机串行发一次请求，N 台就是 N 个往返
              inFlight = true
              let states = null
              const startedAt = Date.now()
              try {
                const data = await api('connection-state', { hostIds }, AbortSignal.any([controller.signal, AbortSignal.timeout(15_000)]))
                states = data?.states ?? null
              } catch {
                // 整个请求失败：保持原状态，不要误判成断线。
              } finally {
                inFlight = false
              }
              if (cancelled || states === null) return
              const updates = hostIds.filter(id => (connStamp.current[id] ?? 0) < startedAt)
                .map(id => {
                  const state = states[id]
                  const next = state?.alive === true
                    ? { state: 'alive', since:state.connectedAt, connected: true, userControl: state.control === 'user', sessionId: state.sessionId }
                    : { state: ['not-connected', 'terminal-exited'].includes(state?.reason) ? 'idle' : 'unresponsive', connected: false }
                  return { id, next, received: state !== undefined }
                })
              for (const { id, next } of updates) if (next.connected && next.userControl) reconnectTargets.delete(id)
              const lost = updates.filter(({ id }) => {
                const state = states[id]
                const target = reconnectTargets.get(id)
                return target && state?.reason === 'terminal-exited' && state.sessionId === target.sessionId
                  && target.sessionId === sessionId && !reconnectAttempted.has(id)
              }).map(({ id }) => id)
              if (lost.length) setLostConnections(previous => [...new Set([...previous, ...lost])])
              setLiveConn(previous => {
                let changed = previous
                for (const { id, next } of updates) {
                  if ((connStamp.current[id] ?? 0) >= startedAt) continue
                  const current = previous[id]
                  if (current?.state === next.state && Boolean(current.userControl) === Boolean(next.userControl)
                    && current.sessionId === next.sessionId) continue
                  if (changed === previous) changed = { ...previous }
                  changed[id] = next
                }
                return changed
              })
              setChatReady(previous => {
                let changed = previous
                for (const { id, next, received } of updates) {
                  if (!received || next.connected || !previous[id] || previous[id].pending
                    || (connStamp.current[id] ?? 0) >= startedAt) continue
                  if (changed === previous) changed = { ...previous }
                  delete changed[id]
                }
                return changed
              })
            }
            void pollConnections()
            // 每 30 秒后台探测一次（与主机卡片的心跳共用同一轮）
            const timer = setInterval(() => { void pollConnections() }, 30000)
            document.addEventListener?.('visibilitychange', pollConnections)
            return () => {
              cancelled = true
              controller.abort()
              clearInterval(timer)
              document.removeEventListener?.('visibilitychange', pollConnections)
            }
          }, [keys, refreshReady, sessionId])

          useEffect(() => {
            if (!refreshReady) return
            const controller = new AbortController()
            const loadStatuses = async () => {
              for (let first = 0; first < profiles.length && !controller.signal.aborted; first += 4) {
                const results = await Promise.all(profiles.slice(first, first + 4).map(async profile => {
                  const status = await api('credentials/status', {
                    hostId: profile.id,
                    ...bindingOfProfile(profile),
                  }, AbortSignal.any([controller.signal, AbortSignal.timeout(12_000)]))
                    .catch(() => ({ ok: false, failed: true, configured: false }))
                  return [profile.id, status]
                }))
                if (!controller.signal.aborted) setStatus(previous => ({ ...previous, ...Object.fromEntries(results) }))
              }
            }
            void loadStatuses()
            return () => controller.abort()
          }, [keys, statusTick, refreshReady])

          useEffect(() => {
            if (!refreshReady) return
            const controller = new AbortController()
            const loadAddresses = async () => {
              const byHost = new Map()
              await Promise.all(profiles.map(async ({ id, host }) => {
                const update = data => { if (!controller.signal.aborted) setAddresses(previous => ({ ...previous, [id]: data })) }
                if (/^(?:\d{1,3}\.){3}\d{1,3}$/u.test(host) && host.split('.').every(n => String(Number(n)) === n && Number(n) <= 255)) {
                  update({ ipv4: [host], ipv6: [] })
                  return
                }
                if (!byHost.has(host)) {
                  byHost.set(host, api('resolve', { host }, controller.signal).catch(() => ({ ok: false, ipv4: [], ipv6: [] })))
                }
                update(await byHost.get(host))
              }))
            }
            setAddresses({})
            if (profiles.length > 0) void loadAddresses()
            return () => controller.abort()
          }, [keys, refreshReady])

          /** 清掉某台主机与「当前连接」绑定的界面状态（连接目标变化、删除主机时使用）。 */
          const forgetConnection = (hostId) => {
            clearListingCaches()
            reconnectTargets.delete(hostId)
            reconnectAttempted.delete(hostId)
            connStamp.current[hostId] = Date.now()
            const without = previous => {
              if (previous[hostId] === undefined) return previous
              const next = { ...previous }
              delete next[hostId]
              return next
            }
            setChatReady(without)
            setLiveConn(without)
            setEyeOpen(without)
          }

          const setField = (name, value) => setForm(current => current === null ? current : ({ ...current, [name]: value }))

          const browseKeyDir = async () => {
            setKeyPick({ open: false, loading: true, dir: '', files: [] })
            const picked = await nativePickDirectory()
            if (!mounted.current) return
            if (!picked) {
              setKeyPick({ open: false, loading: false, dir: '', files: [] })
              setError(text(tt, 'keyPickUnsupported', '当前环境不支持原生文件选择，请手动填写私钥路径。'))
              return
            }
            try {
              const data = await listKeyFiles(picked)
              if (!mounted.current) return
              setKeyPick({ open: true, loading: false, dir: data.dir, files: data.files ?? [] })
            } catch (reason) {
              if (!mounted.current) return
              const message = reason instanceof ApiError ? reason.message : String(reason)
              setError(message)
              setKeyPick({ open: false, loading: false, dir: '', files: [] })
            }
          }

          const beginAdd = () => {
            setError('')
            setNotice('')
            const next = emptyForm()
            setEyeOpen(previous => ({ ...previous, [next.id]: true }))
            setForm(next)
          }

          const beginEdit = (profile) => {
            setError('')
            setNotice('')
            const current = status[profile.id]
            setForm({
              ...emptyForm(),
              ...profile,
              port: String(profile.port),
              password: '',
              passphrase: '',
              editing: true,
              hasPassword: current?.hasPassword === true,
              hasPassphrase: current?.hasPassphrase === true,
              configured: current?.configured === true,
            })
          }

          const renderRevisions = profile => {
            const current = backupProfile(profile)
            const revisions = []
            let last = JSON.stringify(current)
            for (const snapshot of hostRevisions(profile.id)) {
              const prior = backupProfile(snapshot.profile)
              if (!prior || JSON.stringify(prior) === last) continue
              last = JSON.stringify(prior)
              revisions.push({prior, at:snapshot.at})
            }
            return h('details',{className:'dsh-ssh-field'},
              h('summary',null,ui('配置历史','Configuration history')+' · '+revisions.length),
              h('small',null,revisions.length ? ui('回填后请核对连接和密钥，再保存。历史不含密码和主机私钥路径。','Review the connection before saving. Password and host key path are excluded.') : ui('暂无其他版本，每台主机保留 20 次变更。','No earlier versions. Keeps 20 per host.')),
              ...revisions.map(({prior,at},i)=>actionButton(formatTime(at)+' · '+shownAddress(profile.id,prior.name+' · '+prior.host+':'+prior.port),
                ()=>{beginEdit({...profile,...prior,proxyJump:prior.proxyJump,pinned:profile.pinned})
                  panelRoot.current?.scrollTo?.({top:0})},busy!==null,{key:i})))
          }

          const removeProfile = async (profile) => {
            if (pendingDelete !== profile.id) { setPendingDelete(profile.id); return }
            setBusy(profile.id)
            setError('')
            try {
              await api('credentials/delete', { hostId: profile.id })
              forgetConnection(profile.id)
              // 主机没了，它记住的会话入口也一并清掉，避免残留指向已删除主机的按钮
              forgetSession(profile.id)
              try { localStorage.removeItem(activityKey(profile.id)) } catch { /* 忽略 */ }
              selectCardTool(profile.id, null)
              const next = profiles.filter(item => item.id !== profile.id)
              if (commitProfiles(next)) { try { localStorage.removeItem(revisionKey(profile.id)) } catch {} }
              setRecentProjects(previous => {
                const next = { ...previous }
                delete next[profile.id]
                return next
              })
              setPendingDelete(null)
            } catch (failure) {
              setError(`${text(tt, 'deleteFailed', '删除失败')}：${formatError(failure)}`)
            } finally {
              setBusy(null)
            }
          }

          const save = async () => {
            if (form === null) return
            setError('')
            setNotice('')
            const name = form.name.trim()
            const host = form.host.trim()
            const port = Number(form.port)
            const username = form.username.trim()
            if (name === '' || host === '' || username === '' || !Number.isInteger(port)) {
              setError(text(tt, 'required', '请填写名称、地址、端口和用户名。'))
              return
            }
            if (port < 1 || port > 65535) {
              setError(text(tt, 'invalidPort', '端口需为 1–65535 的整数。'))
              return
            }
            if (form.authMode === 'key' && form.keyPath.trim() === '') {
              setError(text(tt, 'keyRequired', '请填写私钥路径。'))
              return
            }
            const original = profiles.find(item => item.id === form.id)
            const bindingChanged = original === undefined
              || original.host !== host
              || Number(original.port) !== port
              || original.username !== username
              || original.authMode !== form.authMode
            if (form.authMode === 'password' && form.password === '') {
              const currentStatus = status[form.id]
              const known = currentStatus !== undefined && currentStatus.failed !== true
              if (bindingChanged) {
                setError(text(tt, known && form.hasPassword ? 'targetChanged' : 'passwordRequired', '密码认证需要填写密码。'))
                return
              }
              if (known && !form.hasPassword) {
                setError(text(tt, 'passwordRequired', '密码认证需要填写密码。'))
                return
              }
            }
            if (profiles.length >= MAX_PROFILES && original === undefined) {
              setError(text(tt, 'maxProfiles', '最多保存 30 台主机。'))
              return
            }
            setBusy(form.id)
            try {
              const saved = await api('credentials', {
                hostId: form.id,
                name,
                host,
                port,
                username,
                authMode: form.authMode,
                proxyJump: form.proxyJump,
                keyPath: form.authMode === 'key' ? form.keyPath.trim() : '',
                hostKeyPolicy: form.hostKeyPolicy,
                readOnly: form.readOnly === true,
                // 只提交当前认证方式对应的密文：切换方式后另一侧残留的输入不应入库
                ...(form.authMode === 'password' && form.password !== '' ? { password: form.password } : {}),
                ...(form.authMode === 'key' && form.passphrase !== '' ? { passphrase: form.passphrase } : {}),
              })
              const profile = {
                id: form.id,
                name,
                host,
                port,
                username,
                authMode: form.authMode,
                proxyJump: form.proxyJump,
                keyPath: form.authMode === 'key' ? form.keyPath.trim() : '',
                hostKeyPolicy: form.hostKeyPolicy,
                readOnly: form.readOnly === true,
                addressMode: form.addressMode,
                autoReconnect: form.authMode === 'key' && form.autoReconnect === true,
                note: (form.note ?? '').trim().slice(0, 160),
                tags: (form.tags ?? '').trim().slice(0, 100),
                group: typeof form.group === 'string' ? form.group.trim().slice(0, 30) : '',
                updatedAt: Date.now(),
              }
              const next = original === undefined ? [...profiles, profile] : profiles.map(item => item.id === form.id ? { ...item, ...profile } : item)
              commitProfiles(next)
              setStatus(previous => ({ ...previous, [form.id]: saved }))
              setEyeOpen(previous => ({ ...previous, [form.id]: false }))
              setForm(null)
              // 连接目标（地址/端口/用户名/认证方式）变了：后端已撤销旧连接，
              // 这里同步清掉旧聊天入口与「已连接」状态，避免在新地址下继续操作旧服务器。
              const hadConnection = original !== undefined && bindingChanged
                && (chatReady[form.id] !== undefined || liveConn[form.id] !== undefined || (saved.invalidated ?? 0) > 0)
              if (original !== undefined && (bindingChanged || saved.invalidated > 0)) forgetConnection(form.id)
              setNotice(hadConnection
                ? text(tt, 'connectionReset', '连接目标已修改，旧连接已断开；请重新连接。')
                : (saved.hasPassword || form.authMode === 'key' ? text(tt, 'credentialSaved', '连接凭据已保存。') : ''))
            } catch (failure) {
              setError(`${text(tt, 'saveFailed', '保存失败')}：${formatError(failure)}`)
            } finally {
              setBusy(null)
            }
          }

          const connectionAttempt = useRef(null)
          const [connecting, setConnecting] = useState(null)
          const [cancelling, setCancelling] = useState(false)
          const cancelConnect = async () => {
            const attempt = connectionAttempt.current
            if (!attempt || attempt.cancelled) return
            attempt.cancelled = true
            setCancelling(true)
            if (!attempt.sent) return
            try {
              const request = { hostId: attempt.hostId, attemptId: attempt.id }
              let result = await api('connect/cancel', request)
              if (!result.cancelled && connectionAttempt.current === attempt) {
                await new Promise(resolve => setTimeout(resolve, 150))
                if (connectionAttempt.current === attempt) result = await api('connect/cancel', request)
              }
              if (!result.cancelled && connectionAttempt.current === attempt) {
                attempt.cancelled = false
                setCancelling(false)
              }
            } catch (failure) {
              if (connectionAttempt.current !== attempt || !mounted.current) return
              attempt.cancelled = false
              setCancelling(false)
              setError(formatError(failure))
            }
          }

          const openChat = async (target, announce) => {
            setError('')
            setNotice('')
            try {
              const result = await ctx.uiWorkspace.openSession(target)
              if (result === false || result?.ok === false) throw new Error()
              revealPanel()
              if (announce) setNotice(text(tt, 'promptNote', '已打开 SSH 聊天。'))
            } catch {
              setError(text(tt, 'chatOpenFailed', zh.chatOpenFailed))
            }
          }

          const connect = async (profile, reconnectSession, shared = false, offlineOnly = false, launch, automatic = false) => {
            if (connectionAttempt.current !== null) return
            const startedAt = Date.now()
            setDiagnosis(null)
            let result = 'Failed'
            const attempt = { id: newId(), hostId: profile.id, cancelled: false, sent: false }
            connectionAttempt.current = attempt
            setConnecting(profile.id)
            setBusy(profile.id)
            if (!shared) {
              setError('')
              setNotice('')
            }
            let createdSession
            let keepSession = false
            try {
              if (reconnectSession === undefined) {
                const created = await ctx.sessions.create(workspaceId === undefined ? {} : { workspaceId })
                createdSession = typeof created === 'string' ? created : created?.sessionId
              } else {
                createdSession = reconnectSession
              }
              if (typeof createdSession !== 'string') throw new Error(text(tt, 'noSessionId', '新聊天没有返回会话 ID。'))
              if (attempt.cancelled) throw new Error()
              const stored = reconnectSession && chatContext(reconnectSession)
              const mode = launch ?? (stored?.binding === profileKey([profile]) ? stored : {})
              try {
                attempt.sent = true
                await api('connect', {
                  ...(mode.tmux ? { tmux: true } : {}),
                  ...(mode.projectPath ? { projectPath: mode.projectPath } : {}),
                  attemptId: attempt.id,
                  hostId: profile.id,
                  name: profile.name,
                  ...bindingOfProfile(profile),
                  sessionId: createdSession,
                  shared: shared || isSharedSession(createdSession),
                  ...(offlineOnly ? { offlineOnly: true } : {}),
                })
              } catch (failure) {
                const apiFailure = failure instanceof ApiError ? failure : undefined
                const code = apiFailure?.data?.code
                if (!attempt.cancelled && mounted.current) setDiagnosis({
                  message: formatError(failure),
                  code,
                  durationMs: Math.max(0, Date.now() - startedAt),
                  openSsh: apiFailure?.data?.openSsh,
                  fingerprints: apiFailure?.data?.fingerprints,
                })
                const terminalOpened = typeof apiFailure?.data?.terminalId === 'string'
                  && apiFailure.data.terminalState !== 'exited'
                  && apiFailure.data.terminalState !== 'failed'
                if (terminalOpened) {
                  if (['password-required', 'passphrase-required'].includes(apiFailure?.data?.code)) result = 'Pending'
                  keepSession = true
                  // 终端还在 ≠ 已登录：例如缺少私钥口令时终端停在口令提示处。
                  // 标记为「认证未完成」，不显示已连接、不展开文件浏览，只保留进入该聊天手动处理的入口。
                  connStamp.current[profile.id] = Date.now()
                  setChatReady(previous => ({ ...previous, [profile.id]: { sessionId: createdSession, pending: true, terminalId: apiFailure.data.terminalId } }))
                  setLiveConn(previous => ({ ...previous, [profile.id]: { state: 'pending', connected: false } }))
                  if (shared) {
                    rememberSession(profile.id, createdSession)
                    return { retained: true, message: apiFailure.message }
                  }
                  revealPanel()
                  const hint = createdSession === sessionId
                    ? text(tt, 'retryTerminalKept', '终端已保留，可在当前聊天的终端手动处理。')
                    : text(tt, 'terminalKept', '终端已保留。点「打开新聊天」继续手动处理。')
                  setError(`${apiFailure.message}\n${hint}`)
                  return
                }
                throw failure
              }
              keepSession = true
              result = 'Ok'
              if (profile.authMode === 'key' && !shared && !isSharedSession(createdSession)) {
                reconnectTargets.set(profile.id, { sessionId: createdSession, binding: profileKey([profile]) })
                if (!automatic) reconnectAttempted.delete(profile.id)
              }
              // 连接成功后保留巡检提示词供手动复制。
              if (mode.projectPath || mode.tmux) {
                try { localStorage.setItem('dsh.ssh-servers.chat-context:' + createdSession, JSON.stringify({
                  binding: profileKey([profile]), name: profile.name, projectPath: mode.projectPath, tmux: mode.tmux,
                })) } catch { /* Connection remains usable. */ }
              }
              if (mode.projectPath) {
                const binding = profileKey([profile])
                const projectsKey = profile.id
                setRecentProjects(previous => ({
                  ...previous,
                  [projectsKey]: [{ path: mode.projectPath, sessionId: createdSession, binding },
                    ...(Array.isArray(previous[projectsKey]) ? previous[projectsKey] : []).filter(item => item?.binding === binding && item.path !== mode.projectPath)].slice(0, 5),
                }))
              }
              const prompt = shared || mode.tmux || mode.projectPath ? undefined : buildPrompt(profile, ctx.locale.getLocale()?.active ?? 'zh')
              connStamp.current[profile.id] = Date.now()
              rememberSession(profile.id, createdSession)
              const copied = autoCopy && reconnectSession === undefined && prompt !== undefined && await copyToClipboard(prompt)
              setChatReady(previous => ({ ...previous, [profile.id]: { sessionId: createdSession, prompt } }))
              setLiveConn(previous => ({ ...previous, [profile.id]: { state: 'alive', since:Date.now(), connected: true, sessionId: createdSession } }))
              if (shared) return { retained: true }
              if (automatic) return
              if (mode.projectPath || mode.tmux) { await openChat(createdSession, false); return }
              revealPanel()
              if(['fsTitle','snapshotTitle','hostSettings','activity'].includes(defaults[profile.id]))selectCardTool(profile.id,defaults[profile.id])
              setNotice(reconnectSession !== undefined
                ? `${text(tt, 'reconnected', '原聊天已重新连接，SSH 工具已恢复。')} · ${profile.name}`
                : copied
                ? text(tt, 'promptCopied', '连接已建立，巡检提示词已复制到剪贴板。可直接粘贴到任意聊天。')
                : autoCopy ? text(tt, 'promptCopyFailed', zh.promptCopyFailed) : text(tt, 'connected', zh.connected))
            } catch (failure) {
              if (reconnectSession === undefined && createdSession !== undefined && !keepSession) {
                try { await ctx.uiWorkspace.archiveSession(createdSession) } catch { /* 已打开或无法归档。 */ }
              }
              if (shared) return { cancelled: attempt.cancelled, message: formatError(failure) }
              if (mounted.current) {
                if (attempt.cancelled) setNotice(text(tt, 'connectionCancelled', zh.connectionCancelled))
                else setError(text(tt, 'connectFailed', '连接失败') + '：' + formatError(failure))
              }
            } finally {
              recordActivity(profile.id, 'Connect', attempt.cancelled ? 'Cancelled' : result)
              if (mounted.current) refreshActivity(value => value + 1)
              connectionAttempt.current = null
              if (mounted.current) {
                if (!shared) setBusy(null)
                setConnecting(null)
                setCancelling(false)
              }
            }
          }

          /**
           * 记住插件为某主机创建的会话 id（持久化到 localStorage）。
           * 宿主会把「一条消息都没发过」的会话标记为 blank：它并不删除聊天，
           * 只是在工作区列表里只显示当前选中的那一个空白会话，其余的被过滤掉，
           * 于是用户切走后看起来「聊天框消失了」。
           * 发消息能解除 blank，但会触发一轮模型对话、消耗 token。
           * 插件记住会话 id，让用户从其他聊天回到这个聊天，无需发消息。
           */
          useEffect(() => {
            if (busy !== null || lostConnections.length === 0 || document.hidden === true) return
            const [id, ...rest] = lostConnections
            setLostConnections(rest)
            const target = reconnectTargets.get(id)
            const profile = profiles.find(row => row.id === id)
            if (!target || target.sessionId !== sessionId || !profile?.autoReconnect || profile.authMode !== 'key'
              || target.binding !== profileKey([profile]) || reconnectAttempted.has(id)) return
            reconnectAttempted.add(id)
            void connect(profile, target.sessionId, false, true, undefined, true)
          }, [busy, lostConnections, profiles, sessionId])

          const rememberSession = (hostId, sessionId) => {
            if (typeof hostId !== 'string' || typeof sessionId !== 'string') return
            rememberedSessions.set(hostId, sessionId)
            try {
              const raw = localStorage.getItem(SESSION_MAP_KEY)
              const map = raw === null ? {} : (JSON.parse(raw) ?? {})
              if (typeof map !== 'object' || map === null) return
              map[hostId] = sessionId
              localStorage.setItem(SESSION_MAP_KEY, JSON.stringify(map))
            } catch { /* 存储不可用时只在内存里保留 */ }
          }

          /** 读回某主机上次创建的会话 id（刷新页面或重启后仍然可用）。 */
          let storedSessions
          try { storedSessions = JSON.parse(localStorage.getItem(SESSION_MAP_KEY)) } catch { /* Memory fallback. */ }
          const readRememberedSession = hostId => {
            const value = storedSessions?.[hostId]
            return typeof value === 'string' ? value : rememberedSessions.get(hostId)
          }

          /** 主机被删除时一并清掉它的会话记录，避免残留。 */
          const forgetSession = (hostId) => {
            rememberedSessions.delete(hostId)
            try {
              const raw = localStorage.getItem(SESSION_MAP_KEY)
              if (raw === null) return
              const map = JSON.parse(raw)
              if (typeof map !== 'object' || map === null) return
              delete map[hostId]
              localStorage.setItem(SESSION_MAP_KEY, JSON.stringify(map))
            } catch { /* 忽略 */ }
          }

          const sessionProfiles = typeof sessionId === 'string'
            ? profiles.filter(({ id }) => readRememberedSession(id) === sessionId
              || chatReady[id]?.sessionId === sessionId || liveConn[id]?.sessionId === sessionId)
            : []
          const selectedProfiles = profiles.filter(profile => selectedHosts.includes(profile.id))
          const isOnline = profile => liveConn[profile.id]?.state === 'alive'
            && liveConn[profile.id]?.sessionId === sessionId
          const onlineCount = sessionProfiles.filter(isOnline).length
          const offlineProfiles = sessionProfiles.filter(({ id }) => ['idle', 'unresponsive'].includes(liveConn[id]?.state)
            && chatReady[id]?.pending !== true)
          const comparableHosts = sessionProfiles.filter(profile => isOnline(profile) && profile.authMode === 'key')
          const label = key => text(tt, key, zh[key])
          const sessionStatus = profile => {
            const state = liveConn[profile.id]?.state
            if (isOnline(profile)) return label('connected')
            if (state === 'alive') return label('hostElsewhere')
            if (chatReady[profile.id]?.pending) return label('sessionPending')
            return label(state === undefined ? 'sessionChecking' : 'sessionOffline')
          }

          const updateHostSets = next => {
            setHostSets(next)
            try { localStorage.setItem(SETS_KEY, JSON.stringify(next)) } catch { /* 保留当前面板中的组合。 */ }
          }

          const saveSelectedSet = event => {
            event.preventDefault()
            const name = setName.trim()
            if (name === '' || selectedProfiles.length < 2) return
            const existing = hostSets.find(set => set.name === name)
            if (!existing && hostSets.length >= MAX_PROFILES) return
            const set = { id: existing?.id ?? newId(), name, hostIds: selectedProfiles.map(profile => profile.id) }
            updateHostSets(existing ? hostSets.map(item => item === existing ? set : item) : [...hostSets, set])
            setSetName('')
          }

          const compareSessionHosts = async () => {
            if (comparisonRequest.current || busy !== null || !comparableHosts.length) return
            const controller = new AbortController()
            const target = sessionId
            comparisonRequest.current = controller
            setComparison({ sessionId: target, rows: [] })
            setBusy('comparison')
            try {
              for (const profile of sessionProfiles) {
                if (controller.signal.aborted) break
                const row = { id: profile.id, name: profile.name }
                if (!comparableHosts.includes(profile)) {
                  row.error = label('snapshotUnavailable')
                } else {
                  try {
                    const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(35_000)])
                    const data = await api('snapshot', { hostId: profile.id, sessionId: target, services: snapshotServices(profile) }, signal)
                    row.snapshot = data.snapshot
                  } catch (failure) {
                    row.error = formatError(failure)
                  }
                }
                if (!controller.signal.aborted) {
                  setComparison(previous => ({ sessionId: target, rows: [...previous.rows, row] }))
                }
              }
            } finally {
              comparisonRequest.current = null
              if (!controller.signal.aborted) setBusy(null)
            }
          }
          const isSharedSession = target => {
            try { return localStorage.getItem(SHARED_SESSION_PREFIX + target) === '1' } catch { return false }
          }

          const connectSelection = async (joinCurrent, targets = selectedProfiles, { savedSet, offlineOnly = false } = {}) => {
            if (!targets.length || batchRunning.current || connectionAttempt.current !== null || busy !== null) return
            batchRunning.current = true
            setBusy('batch')
            setError('')
            setNotice('')
            let target = joinCurrent ? sessionId : undefined
            let retained = false
            const issues = []
            const completed = new Set()
            try {
              if (!joinCurrent) {
                const created = await ctx.sessions.create(workspaceId === undefined ? {} : { workspaceId })
                target = typeof created === 'string' ? created : created?.sessionId
              }
              if (typeof target !== 'string') throw new Error(text(tt, 'noSessionId', zh.noSessionId))
              for (const profile of targets) {
                if (!mounted.current) break
                if (liveConn[profile.id]?.sessionId === target && liveConn[profile.id]?.userControl !== true) continue
                const outcome = await connect(profile, target, true, offlineOnly)
                retained ||= outcome?.retained === true
                if (outcome?.retained) {
                  try { localStorage.setItem(SHARED_SESSION_PREFIX + target, '1') } catch { /* 当前连接仍要求明确主机。 */ }
                }
                if (outcome?.message) issues.push(`${profile.name} · ${outcome.message}`)
                else if (outcome?.retained) completed.add(profile.id)
                if (outcome?.cancelled) break
              }
              if (mounted.current) {
                setSelectedHosts(previous => previous.filter(id => !completed.has(id)))
                if (retained) {
                  if (savedSet) updateHostSets(hostSets.map(set => set.id === savedSet.id ? { ...set, lastSession: target } : set))
                  if (!joinCurrent) setSharedChatLink(target)
                  if (!joinCurrent && !issues.length) {
                    await openChat(target, false)
                  } else {
                    revealPanel()
                  }
                  if (!issues.length) setNotice(label('sharedReady'))
                }
                if (issues.length) setError(issues.join('\n'))
              }
            } catch (failure) {
              if (mounted.current) setError(formatError(failure))
            } finally {
              if (!joinCurrent && typeof target === 'string' && !retained) {
                try { await ctx.uiWorkspace.archiveSession(target) } catch { /* 会话可能已被打开。 */ }
              }
              batchRunning.current = false
              if (mounted.current) {
                setBusy(null)
              }
            }
          }

          /**
           * 主动断开通到该主机的 SSH 连接并关闭插件打开的终端。
           * 后端按「会话」定位连接；当前聊天可能属于另一台主机。
           */
          const disconnect = async (profile, targetSession, removeFromChat = false) => {
            if (typeof targetSession !== 'string' || targetSession === '') {
              setError(text(tt, 'disconnectNoSession', '找不到该主机的会话，无法断开。请关闭右侧终端标签。'))
              return
            }
            setBusy(profile.id)
            setError('')
            setNotice('')
            try {
              await api('disconnect', { sessionId: targetSession, hostId: profile.id })
              recordActivity(profile.id, 'Disconnect', 'Ok')
              if (mounted.current) refreshActivity(value => value + 1)
              forgetConnection(profile.id)
              if (removeFromChat) forgetSession(profile.id)
              setNotice(text(tt, 'disconnected', '已断开连接，终端已关闭。'))
            } catch (failure) {
              recordActivity(profile.id, 'Disconnect', 'Failed')
              if (mounted.current) refreshActivity(value => value + 1)
              // 后端可能因为「用户已接管终端」而拒绝；这种情况下连接其实也已撤销，
              // 前端状态需要同步清掉，避免卡片一直显示「已连接」。
              const apiFailure = failure instanceof ApiError ? failure : undefined
              if (['user-control', 'not-connected', 'cleanup-failed'].includes(apiFailure?.data?.code)) {
                forgetConnection(profile.id)
                if (removeFromChat) forgetSession(profile.id)
              }
              if (mounted.current) {
                setError(`${text(tt, 'disconnectFailed', '断开失败')}：${formatError(failure)}`)
              }
            } finally {
              if (mounted.current) setBusy(null)
            }
          }

          const removeFromSession = async profile => {
            if (liveConn[profile.id]?.sessionId === sessionId) {
              await disconnect(profile, sessionId, true)
              return
            }
            const chat = chatReady[profile.id]
            if (chat?.pending && chat.sessionId === sessionId) {
              setBusy(profile.id)
              try {
                await api('close-terminal', { sessionId, terminalId: chat.terminalId })
              } catch (failure) {
                setError(formatError(failure))
                return
              } finally {
                setBusy(null)
              }
            }
            forgetSession(profile.id)
            forgetConnection(profile.id)
          }

          const statusLine = (profile) => {
            const current = status[profile.id]
            if (current === undefined) return text(tt, 'statusUnknown', '凭据状态未知')
            if (current.failed === true) return text(tt, 'statusUnavailable', '无法读取凭据状态，请重试')
            if (!current.configured) return text(tt, 'needResave', '目标已变化，需重新保存连接凭据')
            if (profile.authMode === 'password') {
              return current.hasPassword ? text(tt, 'credentialSaved', '连接凭据已保存') : text(tt, 'passwordMissing', '缺少密码')
            }
            return current.hasPassphrase ? text(tt, 'passphraseSaved', '私钥口令已保存') : text(tt, 'passphraseOptional', '无口令密钥或手动输入')
          }

          const renderForm = () => {
            if (form === null) return null
            const fieldType = (value = '') => shownAddress(form.id, value) === value ? 'text' : 'password'
            return h('div', { className: 'dsh-ssh-form' },
              h('h3', { className: 'dsh-ssh-form-title' }, label(form.editing ? 'editHostTitle' : 'add')),
              h('div', { className: 'dsh-ssh-field' },
                h('label', { htmlFor: 'dsh-ssh-name' }, text(tt, 'name', '名称')),
                h('input', {
                  id: 'dsh-ssh-name', type: fieldType(form.name), value: form.name, maxLength: 40, autoFocus: true,
                  placeholder: text(tt, 'namePlaceholder', '生产主机'), onChange: event => setField('name', event.target.value),
                }),
              ),
              h('div', { className: 'dsh-ssh-grid2 dsh-ssh-host-port' },
                h('div', { className: 'dsh-ssh-field' },
                  h('div', { className: 'dsh-ssh-field-heading' },
                    h('label', { htmlFor: 'dsh-ssh-host' }, text(tt, 'host', '地址（域名、IPv4 或 IPv6）')),
                    addressEye(form.id),
                  ),
                  h('input', {
                    id: 'dsh-ssh-host', type: eyeOpen[form.id] ? 'text' : 'password', value: form.host, autoComplete: 'off', spellCheck: false, autoCapitalize: 'none',
                    placeholder: 'server.example.com / 203.0.113.10 / 2001:db8::10',
                    onChange: event => setField('host', event.target.value),
                  }),
                ),
                h('div', { className: 'dsh-ssh-field' },
                  h('label', { htmlFor: 'dsh-ssh-port' }, text(tt, 'port', '端口')),
                  h('input', {
                    id: 'dsh-ssh-port', value: form.port, inputMode: 'numeric', pattern: '[0-9]*',
                    onChange: event => setField('port', event.target.value.replace(/[^0-9]/gu, '')),
                  }),
                ),
              ),
              h('div', { className: 'dsh-ssh-field' },
                h('label', { htmlFor: 'dsh-ssh-group' }, text(tt, 'group', '分组')),
                h('input', {
                  id: 'dsh-ssh-group', type: fieldType(form.group), value: form.group ?? '', maxLength: 30,
                  onChange: event => setField('group', event.target.value),
                }),
              ),
              h('div', { className: 'dsh-ssh-field' },
                h('label', { htmlFor: 'dsh-ssh-user' }, text(tt, 'username', '用户名')),
                h('input', {
                  id: 'dsh-ssh-user', type: fieldType(form.username), value: form.username, spellCheck: false, autoCapitalize: 'none',
                  onChange: event => setField('username', event.target.value),
                }),
              ),
              h('div', { className: 'dsh-ssh-field' },
                h('label', { htmlFor: 'dsh-ssh-auth' }, text(tt, 'authMode', '认证方式')),
                h('select', {
                  id: 'dsh-ssh-auth', value: form.authMode,
                  onChange: event => setField('authMode', event.target.value),
                },
                  h('option', { value: 'key' }, text(tt, 'keyAuth', 'SSH 私钥')),
                  h('option', { value: 'password' }, text(tt, 'passwordAuth', '密码')),
                ),
              ),
              // 认证方式决定显示哪一组字段
              form.authMode === 'key'
                ? h(React.Fragment, null,
                  h('div', { className: 'dsh-ssh-field' },
                    h('label', { htmlFor: 'dsh-ssh-key' }, text(tt, 'keyPath', '私钥文件绝对路径')),
                    h('div', { className: 'dsh-ssh-keyrow' },
                      h('input', {
                        id: 'dsh-ssh-key', type: fieldType(form.keyPath), value: form.keyPath, spellCheck: false, autoCapitalize: 'none',
                        placeholder: text(tt, 'keyPathPlaceholder', 'C:\\Users\\你\\.ssh\\id_ed25519'),
                        onChange: event => setField('keyPath', event.target.value),
                      }),
                      h('button', {
                        type: 'button', className: 'dsh-ssh-btn dsh-ssh-browse',
                        title: text(tt, 'browseKey', '浏览…'), disabled: keyPick.loading,
                        onClick: () => { void browseKeyDir() },
                      }, keyPick.loading ? text(tt, 'browsing', '打开中…') : text(tt, 'browseKey', '浏览…')),
                    ),
                    keyPick.open
                      ? h('div', { className: 'dsh-ssh-keylist' },
                        h('div', { className: 'dsh-ssh-keyhead' },
                          h('span', null, text(tt, 'keyPickDir', '从该目录选择文件') + '：' + shownAddress(form.id, keyPick.dir)),
                          h('button', {
                            type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                            onClick: () => setKeyPick({ open: false, loading: false, dir: '', files: [] }),
                          }, text(tt, 'close', '关闭')),
                        ),
                        keyPick.files.length === 0
                          ? h('div', { className: 'dsh-ssh-keyempty' }, text(tt, 'keyPickEmpty', '该目录没有可选文件。'))
                          : h('ul', { className: 'dsh-ssh-keyitems' },
                            keyPick.files.map(file => h('li', { key: file.path },
                              h('button', {
                                type: 'button',
                                className: 'dsh-ssh-keyitem' + (file.likelyKey ? ' is-key' : ''),
                                title: shownAddress(form.id,file.path),
                                onClick: () => {
                                  setField('keyPath', file.path)
                                  setKeyPick({ open: false, loading: false, dir: '', files: [] })
                                },
                              },
                                h('span', { className: 'dsh-ssh-keyname' }, shownAddress(form.id,file.name)),
                                h('span', { className: 'dsh-ssh-keysize' }, formatBytes(file.size)),
                              ),
                            )),
                          ),
                      )
                      : null,
                  ),
                  h('div', { className: 'dsh-ssh-field' },
                    h('label', { htmlFor: 'dsh-ssh-passphrase' }, text(tt, 'passphrase', '私钥口令（没有口令可留空）')),
                    h('input', {
                      id: 'dsh-ssh-passphrase', type: 'password', value: form.passphrase, autoComplete: 'new-password',
                      placeholder: form.hasPassphrase ? text(tt, 'passphraseHint', '已保存，留空可保留原值') : text(tt, 'leaveEmpty', '可留空'),
                      onChange: event => setField('passphrase', event.target.value),
                    }),
                  ),
                )
                : h('div', { className: 'dsh-ssh-field' },
                  h('label', { htmlFor: 'dsh-ssh-password' }, text(tt, 'password', '密码')),
                  h('input', {
                    id: 'dsh-ssh-password', type: 'password', value: form.password, autoComplete: 'new-password',
                    placeholder: form.hasPassword ? text(tt, 'passwordHint', '已保存，留空可保留原值') : text(tt, 'passwordPlaceholder', '主机登录密码'),
                    onChange: event => setField('password', event.target.value),
                  }),
                ),
              h('details', { className: 'dsh-ssh-form-options' },
                h('summary', null, label('hostAdvanced')),
                h('div', { className: 'dsh-ssh-form-option-body' },
                  h('div', { className: 'dsh-ssh-field' },
                    form.authMode === 'key' ? h('label', { className: 'dsh-ssh-tracking' }, h('input', { type: 'checkbox', checked: form.autoReconnect === true,
                      onChange: event => setField('autoReconnect', event.target.checked) }), ' ', label('autoReconnect')) : null,
                    ...[['note', 'hostNote', 160], ['tags', 'hostTags', 100]].map(([key, title, maxLength]) =>
                      h('label', { key }, label(title), h('input', {
                        type: fieldType(form[key]), value: form[key] ?? '', maxLength, onChange: event => setField(key, event.target.value),
                      }))),
                    h('label', { className: 'dsh-ssh-tracking' }, h('input', { type: 'checkbox', checked: form.readOnly === true,
                      onChange: event => setField('readOnly', event.target.checked) }), ' ', text(tt, 'readOnly', zh.readOnly)),
                  ),
                  form.proxyJump ? h('p', { className: 'dsh-ssh-note' }, label('viaJump'), ' ', shownAddress(form.id, form.proxyJump.host)) : null,
                  h('fieldset', { className: 'dsh-ssh-field dsh-ssh-hostkey', 'aria-describedby': 'dsh-ssh-hostkey-note' },
                    h('legend', { className: 'dsh-ssh-legend' }, text(tt, 'hostKey', '主机密钥校验')),
                    [
                      ['accept-new', text(tt, 'acceptNew', '首次自动信任')],
                      ['strict', text(tt, 'strict', '严格校验（仅信任已记录的主机）')],
                    ].map(([value, label]) => h('label', { key: value },
                      h('input', {
                        type: 'radio', name: 'dsh-ssh-hostkey', value,
                        checked: form.hostKeyPolicy === value,
                        onChange: () => setField('hostKeyPolicy', value),
                      }),
                      label,
                    )),
                    h('div', { id: 'dsh-ssh-hostkey-note', className: 'dsh-ssh-note' }, text(tt, 'hostKeyNote', '首次自动信任会记录第一次连接时收到的主机密钥。严格校验要求主机密钥与本机的信任记录一致。')),
                  ),
                ),
              ),
              h('div', { className: 'dsh-ssh-note' }, text(tt, 'commandApprovalNote', 'AI 发出的 SSH 命令需要逐条确认。')),
              h('div', { className: 'dsh-ssh-note' }, text(tt, 'securityNote', '密码和私钥口令只写入本机 DSH 凭据库，不会发送给模型，也不会写入聊天记录。插件不复制私钥文件。')),
              h('div', { className: 'dsh-ssh-actions dsh-ssh-form-actions' },
                h('button', {
                  type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-primary', disabled: busy !== null,
                  onClick: () => void save(),
                }, busy === form.id ? text(tt, 'saving', '正在保存…') : text(tt, 'save', '保存主机')),
                h('button', {
                  type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                  onClick: () => { setForm(null); setError('') },
                }, text(tt, 'cancel', '取消')),
              ),
            )
          }

          /** 连接状态徽章：一次算出 className/label/title，替代原先三段重复的 IIFE。 */
          const chipInfo = (profile, ready, description) => {
            const st = liveConn[profile.id]?.state
            if (st === 'alive' && liveConn[profile.id]?.userControl === true) {
              return { className: 'dsh-ssh-chip-warn', label: text(tt, 'userControl', '已手动接管'), title: text(tt, 'userControlHint', '该终端已改由你控制，插件无法再写入命令。') }
            }
            if (st === 'alive') return { className: 'dsh-ssh-chip-ok', label: text(tt, 'connected', '已连接'), title: text(tt, 'connected', '已连接') }
            if (st === 'pending') return { className: 'dsh-ssh-chip-warn', label: text(tt, 'authPending', '认证未完成'), title: text(tt, 'authPendingHint', '终端已打开但尚未登录成功。') }
            if (st === 'unresponsive') return { className: 'dsh-ssh-chip-error', label: text(tt, 'unresponsive', '未响应'), title: text(tt, 'unresponsive', '未响应') }
            return {
              className: ready ? 'dsh-ssh-chip-idle' : 'dsh-ssh-chip-warn',
              label: ready ? text(tt, 'credentialReady', '凭据就绪') : text(tt, 'needConfig', '待配置'),
              title: description,
            }
          }

          const focused=form===null&&!privacy&&visibleProfiles.some(p=>p.id===focusHost)&&focusHost
          const navKeys=['fsTitle','snapshotTitle','hostSettings','activity']
          const renderCard = (profile) => {
            const activeTool = activeCardTools[profile.id]
            const activityRows = activeTool === 'activity' ? readActivity(profile.id) : []
            const isBusy = busy === profile.id
            const currentStatus = status[profile.id]
            const ready = currentStatus !== undefined
              && currentStatus.configured === true
              && !(profile.authMode === 'password' && currentStatus.hasPassword !== true)
            const connectable = currentStatus === undefined || currentStatus.failed === true || ready
            const description = statusLine(profile)
            const chip = chipInfo(profile, ready, description)
            const isAlive = liveConn[profile.id]?.state === 'alive'
            const chat = chatReady[profile.id]
            const rememberedSession = readRememberedSession(profile.id)
            const connectedSession = isAlive
              ? (liveConn[profile.id]?.sessionId ?? (chat?.pending === true ? rememberedSession : (chat?.sessionId ?? rememberedSession)))
              : undefined
            const openChatSession = chat?.pending === true ? chat.sessionId : connectedSession
            const showOpenChat = openChatSession !== undefined && openChatSession !== sessionId
            const showReopenChat = chat === undefined && !isAlive
              && rememberedSession !== undefined && rememberedSession !== sessionId
            const binding = profileKey([profile])
            const projectRows = Array.isArray(recentProjects[profile.id]) ? recentProjects[profile.id] : []
            const projects = projectRows.filter(item => item?.binding === binding && typeof item.path === 'string' && typeof item.sessionId === 'string').slice(0, 5)
            const inProjectChat = projects.some(item => item.sessionId === sessionId) || currentChatBinding === binding
            const reconnectSession = typeof sessionId === 'string' && (openChatSession === sessionId || rememberedSession === sessionId || inProjectChat)
              ? sessionId
              : undefined
            const showConnect = !isAlive || liveConn[profile.id]?.userControl === true || (inProjectChat && connectedSession !== sessionId)
            const expanded = isAlive && fsOpen.get(profile.id) === true
            const allRecent = isAlive && profile.authMode === 'key' ? recentByProfile.get(profile.id) ?? [] : []
            const recentFiles = !allRecent.length ? [] : recentSearch.get(profile.id)?.length ? recentSearch.get(profile.id) : allRecent
            // 已连接时渲染文件浏览区块；未连接不渲染任何占位
            const fileToggle = isAlive ? h('button', {
              type: 'button',
              className: 'dsh-ssh-fs-toggle',key:'fsTitle','aria-label':label('fsTitle'),
              'aria-expanded': expanded,
              title: expanded ? label('fsCollapse') : label('fsExpand'),
              onClick: () => selectCardTool(profile.id, expanded ? undefined : 'fsTitle'),
            }, h(PanelIcon,{name:'folder'}),h('span',null,label('fsTitle'))) : null
            const mode = viewModes[binding] ?? compact
            const shown = (!focused||focused===profile.id)&&visibleProfiles.includes(profile) && !(grouped && !query && folded.includes(profile.group || ''))
            const days = Math.ceil((Date.parse(expiry[binding] + 'T23:59:59') - Date.now()) / 86400000)
            const fileBlock = isAlive && fsOpen.has(profile.id)
              ? h('div', { className: 'dsh-ssh-file-content', hidden: !expanded }, section(FileBrowserSection, {
                key: binding, onTransfers:transferChange,active:expanded && !privacy && shown,
                caps,
                onListing:(path, entries) => cacheResult(searchListings,binding,{path,entries:entries.map(({name,type})=>({name,type}))},60000,12),
                hostId: profile.id,
                hostName: shownAddress(profile.id, profile.name),
                hostUser: shownAddress(profile.id, profile.username),
                hostAddr: shownAddress(profile.id, profile.host),
                addressToggle: addressEye(profile.id),
                revealAddress: eyeOpen[profile.id] === true,
                projectBusy: busy !== null,
                onProject: path => connect(profile, undefined, false, false, { projectPath: path }),
                canUpload: profile.authMode === 'key' && profile.readOnly !== true,
                bindingKey: binding,
                recentTarget: recentTargets[binding],
                onRecentChange: () => { if (mounted.current) refreshRecentFiles(value => value + 1) },
                onRecentHandled: target => setRecentTargets(previous => previous[binding] === target
                  ? { ...previous, [binding]: undefined } : previous),
                onActivity: () => { if (mounted.current) refreshActivity(value => value + 1) },
                tt,
              })) : null
            const moreActions = showReopenChat || connectedSession !== undefined ? h('details', {
              className: 'dsh-ssh-more',
              onClick: event => {
                if (event.target.closest('button')) event.currentTarget.open = false
              },
              onBlur: event => {
                if (event.relatedTarget && !event.currentTarget.contains(event.relatedTarget)) event.currentTarget.open = false
              },
              onKeyDown: event => {
                if (event.key !== 'Escape' || !event.currentTarget.open) return
                event.stopPropagation()
                event.currentTarget.open = false
                event.currentTarget.querySelector('summary')?.focus()
              },
            },
              h('summary', { className: 'dsh-ssh-icon-control', 'aria-label': label('hostMoreActions'), title: label('hostMoreActions') },
                h(PanelIcon, { name: 'more' })),
              h('div', { className: 'dsh-ssh-more-actions' },
                // 刷新/重启后找回上次的聊天（入口级，不代表连接有效）
                 showReopenChat
                  ? h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                    title: text(tt, 'reopenHint', '回到上次为这台主机打开的聊天（内容与草稿都还在）'),
                    onClick: () => void openChat(rememberedSession, false),
                  }, text(tt, 'reopenChat', '回到上次聊天'))
                  : null,
                 connectedSession !== undefined
                  ? h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                    title: text(tt, 'copyPromptHint', '将 SSH 巡检提示词复制到剪贴板'),
                    onClick: () => {
                       const prompt = chat?.prompt ?? buildPrompt(profile, ctx.locale.getLocale()?.active ?? 'zh')
                      void (async () => {
                        const copied = await copyToClipboard(prompt)
                        if (copied) {
                          setNotice(text(tt, 'promptCopiedShort', '巡检提示词已复制到剪贴板。'))
                        } else {
                          setError(text(tt, 'promptCopyFailed', '复制失败，请检查浏览器剪贴板权限。'))
                        }
                      })()
                    },
                  }, text(tt, 'copyPrompt', '复制巡检提示词'))
                  : null,
                 connectedSession !== undefined
                  ? h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost dsh-ssh-btn-danger', disabled: busy !== null,
                    title: text(tt, 'disconnectHint', '断开该主机的 SSH 连接并关闭插件打开的终端'),
                     onClick: () => void disconnect(profile, connectedSession),
                  }, busy === profile.id ? text(tt, 'disconnecting', '正在断开…') : text(tt, 'disconnect', '断开连接'))
                  : null,
              ),
            ) : null
            return h('div', {
              className: 'dsh-ssh-card', key: profile.id, id:'dsh-host-' + profile.id, hidden:!shown, 'data-dense':mode,'data-connected': String(isAlive),
              onDragOver: event => { if (draggedProfile.current && busy === null) event.preventDefault() },
              onDrop: event => {
                if (!draggedProfile.current || busy !== null) return
                event.preventDefault()
                event.stopPropagation()
                const from = profiles.findIndex(row => row.id === draggedProfile.current)
                draggedProfile.current = null
                if (from >= 0) reorderProfile(from, profiles.indexOf(profile))
              },
            },
              focused===profile.id&&actionButton(ui('‹ 返回主机列表','‹ All hosts'),()=>selectCardTool(profile.id,undefined),false,{className:'dsh-ssh-btn dsh-back'}),
              h('div', { className: 'dsh-ssh-card-top' },
                h('div', { style: { minWidth: 0 } },
                  h('div', { className: 'dsh-ssh-name', draggable: busy === null,
                    onDragStart: event => {
                      draggedProfile.current = profile.id
                      event.dataTransfer.effectAllowed = 'move'
                      event.dataTransfer.setData('application/x-dsh-ssh-host', profile.id)
                    },
                    onDragEnd: () => { draggedProfile.current = null },
                  },
                    h('input', {
                      type: 'checkbox', checked: selectedHosts.includes(profile.id),
                      disabled: busy !== null || !connectable,
                      'aria-label': `${text(tt, 'selectForChat', zh.selectForChat)} · ${shownAddress(profile.id, profile.name)}`,
                      onChange: event => {
                        const checked = event.target.checked
                        setSelectedHosts(previous => checked ? [...previous, profile.id] : previous.filter(id => id !== profile.id))
                      },
                    }),
                    shownAddress(profile.id, profile.name),
                  ),
                  Number.isFinite(days) && days <= 14 ? h('small',{className:'dsh-expiry'}, days < 0 ? ui('已到期','Expired') : days === 0 ? ui('今天到期','Due today') : days + ui(' 天后到期',' days left')) : null,
                  profile.readOnly === true ? h('span', { className: 'dsh-ssh-note' }, text(tt, 'readOnly', zh.readOnly)) : null,
                  ...[profile.group, profile.note, profile.tags].filter(Boolean).map((value, i) =>
                    h('div', { className: 'dsh-ssh-note', key: i }, shownAddress(profile.id, value))),

                ),
                h('div', { className: 'dsh-ssh-card-status' },
                  h('span', {
                    className: `dsh-ssh-chip ${chip.className}`,
                    title: shownAddress(profile.id, chip.title),
                  },
                    chip.label,
                  ),
                  !showConnect && !showOpenChat ? moreActions : null,
                ),
              ),
              h('div', { className: 'dsh-ssh-target-row' },
                h('button', {
                  type: 'button',
                  className: 'dsh-ssh-eye dsh-ssh-eye-inline',
                  title: eyeOpen[profile.id] === true
                    ? text(tt, 'hideIp', '隐藏完整 IP')
                    : text(tt, 'showIp', '显示完整 IP'),
                  'aria-pressed': eyeOpen[profile.id] === true,
                  onClick: () => setEyeOpen((prev) => ({ ...prev, [profile.id]: prev[profile.id] !== true })),
                }, h(eyeOpen[profile.id] === true ? EyeOpenIcon : EyeOffIcon)),
                h('div', { className: 'dsh-ssh-target' }, function () {
                  const addr = addresses[profile.id]
                  const mode = profile.addressMode ?? 'both'
                  const v4 = (addr?.ipv4 ?? [])[0]
                  const v6 = (addr?.ipv6 ?? [])[0]
                  const pick = mode === 'ipv4' ? v4 : mode === 'ipv6' ? v6 : (v4 ?? v6)
                  if (pick === undefined) {
                    // 解析完成前/失败时，若 host 是 IP 字面量，同样要遵守眼睛状态
                    const isV4 = /^\d{1,3}(?:\.\d{1,3}){3}$/.test(profile.host)
                    const isV6 = profile.host.includes(':')
                    const shownHost = (isV4 || isV6) && eyeOpen[profile.id] !== true
                      ? maskAddress(profile.host)
                      : profile.host
                    return `${shownHost}:${profile.port}`
                  }
                  const shown = eyeOpen[profile.id] === true ? pick : maskAddress(pick)
                  const label = pick.includes(':') ? 'IPv6' : 'IPv4'
                  return `${label} ${shown}:${profile.port}`
                }()),
              ),
              !isAlive && !ready ? h('div', { className: 'dsh-ssh-note' }, shownAddress(profile.id, description)) : null,
              isAlive && warnings[binding] ? h('p', { className: 'dsh-ssh-note dsh-ssh-health-warning', role: 'status' },
                shownAddress(profile.id, warnings[binding])) : null,
              showConnect || showOpenChat || currentStatus?.failed === true
                ? h('div', { className: 'dsh-ssh-actions dsh-ssh-connect-actions' },
                // 「打开新聊天」只对仍然有效的连接（或认证未完成、终端保留待手动处理的聊天）显示；
                // 未连接、已断开或终端已被手动接管时显示「连接」，保证总有重新连接的入口。
                showConnect
                  ? h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-primary', disabled: busy !== null || !connectable,
                    title: connectable ? text(tt, 'connectHint', '将建立 SSH 连接并准备新聊天；已有终端会被替换。') : shownAddress(profile.id, description),
                    onClick: () => void connect(profile, reconnectSession),
                  }, isBusy ? text(tt, 'connecting', '正在连接…') : reconnectSession === undefined
                    ? text(tt, 'connect', '连接') : text(tt, 'reconnect', '在原聊天中重连'))
                  : null,
                connecting === profile.id ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: cancelling, onClick: () => void cancelConnect() },
                  cancelling ? text(tt, 'cancellingConnect', zh.cancellingConnect) : text(tt, 'cancelConnect', zh.cancelConnect)) : null,
                showOpenChat
                  ? h('button', {
                    type: 'button', className: `dsh-ssh-btn${showConnect ? '' : ' dsh-ssh-btn-primary'}`, disabled: busy !== null,
                    title: text(tt, 'openChatHint', '打开这个聊天（未发送过消息的聊天会被列表过滤，但内容和草稿都还在）'),
                    onClick: () => void openChat(openChatSession, chat?.pending !== true),
                  }, text(tt, 'openChat', '打开新聊天'))
                  : null,
                currentStatus?.failed === true
                  ? h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                    onClick: () => setStatusTick(value => value + 1),
                  }, text(tt, 'retry', '重试'))
                  : null,
                showConnect || showOpenChat ? moreActions : null,
              ) : null,
              isAlive&&profile.authMode==='key'&&section(HostPulse,{hostId:profile.id,key:'pulse'+binding,binding,active:shown&&!privacy&&!focused,display:v=>shownAddress(profile.id,v)}),
              h('div', { className: 'dsh-ssh-card-tools dsh-ssh-card-nav' },
                ...navKeys.filter(k=>(!layout[k]?.hide||k==='hostSettings'||k===activeTool)&&
                  (k!=='fsTitle'||isAlive)&&(k!=='snapshotTitle'||(isAlive&&profile.authMode==='key')))
                  .sort((a,b)=>(layout[a]?.rank??navKeys.indexOf(a))-(layout[b]?.rank??navKeys.indexOf(b)))
                  .map(tool=>tool==='fsTitle'?fileToggle:h('button',{key:tool,type:'button',className:'dsh-ssh-btn dsh-ssh-btn-ghost',
                    'aria-expanded':activeTool===tool,'aria-label':label(tool),title:label(tool),
                    onClick:()=>selectCardTool(profile.id,activeTool===tool?undefined:tool)},
                    h(PanelIcon,{name:({snapshotTitle:'monitor',hostSettings:'sliders',activity:'history'})[tool]}),h('span',null,label(tool))))),
              fileBlock,
              recentFiles.length ? h('details', { className: 'dsh-ssh-section' },
                h('summary', null, label('recentFiles')),
                ...recentFiles.map(item => h('div', { className: 'dsh-ssh-project-row', key: item.kind + item.path },
                  h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                    onClick: () => {
                      setRecentTargets(previous => ({ ...previous, [binding]: { ...item } }))
                      selectCardTool(profile.id, 'fsTitle')
                    },
                  }, shownAddress(profile.id, item.path)),
                  h('span', { className: 'dsh-ssh-note' }, label(item.kind === 'dir' ? 'kindDir' : 'recentFile')),
                )),
              ) : null,
              h('div', { className: 'dsh-ssh-section' },
                projects.length > 0
                  ? h('details', null, h('summary', null, label('recentProjects')),
                    ...projects.map(item =>
                      h('div', { key: item.path, className: 'dsh-ssh-project-row' },
                        h('span', null, shownAddress(profile.id, item.path)),
                        h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                          onClick: () => void openChat(item.sessionId, false),
                        }, label('resumeProject')),
                        h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || !connectable,
                          onClick: () => void connect(profile, undefined, false, false, { projectPath: item.path }),
                        }, label('newProject')),
                      ))) : null,
                profile.authMode === 'key' ? section(Operations,{key:'ops'+binding,binding,hostId:profile.id,openSystem:systemLink===profile.id,online:isAlive,privacy,since:liveConn[profile.id]?.since,
                  active:activeTool==='snapshotTitle' && shown,services:snapshotServices(profile),display:v=>shownAddress(profile.id,v)}) : null,
                isAlive && profile.authMode === 'key' ? section(SnapshotPanel, {
                  key: binding, hostId: profile.id, active: activeTool === 'snapshotTitle' && shown && !privacy, tt,
                  addressToggle: addressEye(profile.id), revealAddress: eyeOpen[profile.id] === true,
                  storageKey: snapshotStorageKey(profile),
                  onWarnings: message => setWarnings(previous => previous[binding] === message ? previous : { ...previous, [binding]: message }),
                }) : null,
                activeTool === 'hostSettings' ? h('div', { className: 'dsh-ssh-card-content dsh-ssh-field' },
                renderRevisions(profile),
                h('details',{className:'dsh-ssh-field'},h('summary',null,ui('快捷工作台与导航','Shortcuts & navigation')),
                  h('label',null,ui('连接后打开','After connecting'),h('select',{value:defaults[profile.id]||'',onChange:e=>defaultTo({...defaults,[profile.id]:e.target.value})},
                    h('option',{value:''},ui('主机列表','Hosts')),...navKeys.map(k=>h('option',{key:k,value:k},label(k))))),
                  ...navKeys.map((k,i)=>h('div',{key:k,className:'dsh-ssh-actions'},h('label',null,h('input',{type:'checkbox',disabled:k==='hostSettings',checked:!layout[k]?.hide,
                    onChange:e=>arrange({...layout,[k]:{...layout[k],hide:!e.target.checked}})}),label(k)),
                    actionButton(ui('排到首位','Move first'),()=>arrange({...layout,[k]:{...layout[k],rank:Math.min(0,...navKeys.map(x=>layout[x]?.rank??0))-1}})))),
                  actionButton(ui('恢复导航','Reset navigation'),()=>arrange({})),
                  isAlive&&shown&&!privacy&&profile.authMode==='key'&&section(QuickLinks,{key:binding,hostId:profile.id,binding,services:snapshotServices(profile),display:v=>shownAddress(profile.id,v),
                    navigate:item=>{setRecentTargets(prev=>({...prev,[binding]:item}));selectCardTool(profile.id,'fsTitle')},
                    monitor:()=>{selectCardTool(profile.id,'snapshotTitle');openSystem(profile.id)}}),
                  ...commands.map((c,i)=>actionButton(shownAddress(profile.id,c.name),async()=>{if(await copyToClipboard(c.command))setNotice(label('commandCopied'))},false,{key:i}))),
                actionButton(mode ? ui('本机使用标准视图','Standard for this host') : ui('本机使用紧凑视图','Compact for this host'),
                  ()=>setViewModes({...viewModes,[binding]:!mode})),
                h('label',null,ui('到期提醒 · 提前 14 天','Expiry · 14 day reminder'),h('input',{ type:'date', value:expiry[binding] || '',
                  onChange:e=>renew({...expiry,[binding]:e.target.value}) })),
                h(ConnectionProbe, { key: binding, hostId: profile.id, binding, tt }),
                h('div', { className: 'dsh-ssh-manage' },
                  h('button', {
                    type: 'button', className: 'dsh-ssh-btn dsh-ssh-manage-terminal', disabled: busy !== null || !connectable,
                    title: label('newTerminalHint'), onClick: () => void connect(profile, undefined, false, false, { tmux: true }),
                  }, h(PanelIcon, { name: 'terminal' }), label('tmuxOpen'), h(PanelIcon, { name: 'launch' })),
                  h('button', {
                    type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                    onClick: () => beginEdit(profile),
                  }, h(PanelIcon, { name: 'edit' }), text(tt, 'edit', '编辑')),
                  h('button', {
                    type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                    'aria-pressed': profile.pinned === true,
                    onClick: () => {
                      const next = profiles.map(item => item.id === profile.id ? { ...item, pinned: item.pinned !== true } : item)
                      commitProfiles(next)
                    },
                  }, h(PanelIcon, { name: 'pin' }), profile.pinned === true ? text(tt, 'unpinHost', '取消置顶') : text(tt, 'pinHost', '置顶')),
                  ...[[-1, 'hostMoveUp', 'up'], [1, 'hostMoveDown', 'down']].map(([offset, title, icon]) =>
                    h('button', { type: 'button', key: title, className: 'dsh-ssh-btn', disabled: busy !== null,
                      onClick: () => moveProfile(profile.id, offset) }, h(PanelIcon, { name: icon }), label(title))),
                  h('div', { className: 'dsh-ssh-manage-footer' },
                    pendingDelete === profile.id ? h('button', {
                      type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                      onClick: () => setPendingDelete(null),
                    }, text(tt, 'cancel', '取消')) : null,
                    h('button', {
                      type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-danger', disabled: busy !== null,
                      onClick: () => void removeProfile(profile),
                    }, h(PanelIcon, { name: 'trash' }), pendingDelete === profile.id ? text(tt, 'confirmDelete', '确认删除') : text(tt, 'delete', '删除')),
                  ),
                ),
                ) : null,
                activeTool === 'activity' ? h('div', { className: 'dsh-ssh-card-content' }, activityRows.length
                  ? h(React.Fragment, null,
                    h('button', { type: 'button', className: 'dsh-ssh-btn',
                      onClick: () => {
                        try {
                          localStorage.removeItem(activityKey(profile.id))
                          refreshActivity(value => value + 1)
                        } catch { /* 存储未修改。 */ }
                      },
                    }, text(tt, 'clearActivity', '清空操作记录')),
                    h('ul', null, activityRows.map((row, i) => h('li', { key: i },
                      `${formatTime(row.time)} · ${text(tt, 'activity' + row.action, zh['activity' + row.action])} · ${text(tt, 'activity' + row.result, zh['activity' + row.result])}`))),
                  ) : h('p', { className: 'dsh-ssh-note' }, text(tt, 'emptyActivity', '还没有操作记录')),
                ) : null,
              ),
            )
          }

          const refreshOverview = async () => {
            if (loadingOverview) return
            const controller = new AbortController()
            overviewRequest.current = controller
            setLoadingOverview(true)
            try {
              const rows = profiles.filter(profile => profile.authMode === 'key' && liveConn[profile.id]?.state === 'alive')
              const next = {}
              for (let first = 0; first < rows.length && !controller.signal.aborted; first += 3) {
                await Promise.all(rows.slice(first, first + 3).map(async profile => {
                  const data = await api('snapshot', { hostId: profile.id, metricsOnly: true },
                    AbortSignal.any([controller.signal, AbortSignal.timeout(35_000)])).catch(() => null)
                  next[profile.id] = { binding: profileKey([profile]), snapshot: data?.snapshot ?? null }
                }))
              }
              if (!controller.signal.aborted) setOverview(next)
            } finally {
              if (!controller.signal.aborted) setLoadingOverview(false)
            }
          }
          const renderAllHostsOverview = () => profiles.length ? h('details', { className: 'dsh-ssh-utilities' },
            h('summary', null, label('allHostsOverview')),
            h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: loadingOverview,
              onClick: () => void refreshOverview() }, label('refreshOverview')),
            ...profiles.map(profile => {
              const entry = overview?.[profile.id]
              const active = liveConn[profile.id]?.state === 'alive'
              const snapshot = active && entry?.binding === profileKey([profile]) ? entry.snapshot : undefined
              const mem = snapshot?.memoryTotalKiB > 0 ? 100 * (1 - snapshot.memoryAvailableKiB / snapshot.memoryTotalKiB) : undefined
              return h('div', { key: profile.id, className: 'dsh-ssh-project-row' },
                h('span', null, shownAddress(profile.id, profile.name), ' · ', active ? label('connected') : label('disconnected')),
                snapshot ? h('span', null, label('healthDisk'), ' ', Number.isFinite(snapshot.diskUsedPercent) ? snapshot.diskUsedPercent + '%' : '—',
                  ' · ', label('healthMemory'), ' ', Number.isFinite(mem) ? mem.toFixed(1) + '%' : '—')
                  : snapshot === null ? h('span', null, label('diagnosticUnknown')) : null)
            })) : null

          const renderSessionOverview = () => sessionProfiles.length ? h('details', { className: 'dsh-ssh-session' },
            h('summary', null,
              h('strong', null, label('sessionHosts')),
              h('span', { className: 'dsh-ssh-note' },
                label('sessionCount').replace('{online}', onlineCount).replace('{total}', sessionProfiles.length)),
            ),
            h('div', { className: 'dsh-ssh-session-body' },
              ...sessionProfiles.map(profile => h('div', { key: profile.id, className: 'dsh-ssh-actions' },
                h('span', { className: 'dsh-ssh-overview-name' }, shownAddress(profile.id, profile.name)),
                maskIpText(profile.name) !== profile.name ? addressEye(profile.id) : null,
                h('span', { className: 'dsh-ssh-note' }, sessionStatus(profile)),
                h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                  onClick: () => void removeFromSession(profile),
                }, label('removeFromChat')),
              )),
              h('div', { className: 'dsh-ssh-actions' },
                h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || !offlineProfiles.length,
                  onClick: () => void connectSelection(true, offlineProfiles, { offlineOnly: true }),
                }, label('retryOffline')),
                h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || !comparableHosts.length,
                  title: comparableHosts.length ? undefined : label('noComparableHosts'),
                  onClick: () => void compareSessionHosts(),
                }, label('compareHosts')),
              ),
              busy === 'comparison' ? h('p', { className: 'dsh-ssh-note', role: 'status' }, label('compareWorking')) : null,
              comparison?.sessionId === sessionId && comparison.rows.length ? h('div', { className: 'dsh-ssh-compare' },
                h('table', null,
                  h('caption', null, label('compareTitle')),
                  h('thead', null, h('tr', null,
                    ...['compareHost', 'snapshotDisk', 'snapshotMemory', 'snapshotServicesShort', 'compareTime'].map(key =>
                      h('th', { key, scope: 'col' }, label(key))),
                  )),
                  h('tbody', null, ...comparison.rows.filter(row => sessionProfiles.some(profile => profile.id === row.id))
                    .map(({ id, name, snapshot, error }) => h('tr', { key: id },
                      h('th', { scope: 'row' }, shownAddress(id, name)),
                      ...(snapshot ? [
                        h('td', { key: 'disk' }, `${snapshot.diskUsedPercent}%`),
                        h('td', { key: 'memory' }, formatBytes((snapshot.memoryTotalKiB - snapshot.memoryAvailableKiB) * 1024),
                          ' / ', formatBytes(snapshot.memoryTotalKiB * 1024)),
                        h('td', { key: 'services' }, snapshot.services.map(service => `${service.name} · ${service.state}`).join(', ') || '—'),
                        h('td', { key: 'time' }, formatTime(snapshot.capturedAt)),
                      ] : [h('td', { key: 'error', colSpan: 4 }, error ? shownAddress(id, error) : label('snapshotUnavailable'))]),
                    ))),
                ),
              ) : null,
            ),
          ) : null

          const renderSavedSets = () => form === null && (hostSets.length || selectedProfiles.length > 1)
            ? h('details', { className: 'dsh-ssh-section dsh-ssh-sets' },
              h('summary', null, label('savedSets') + ' · ' + hostSets.length),
              ...hostSets.map(set => {
                const hosts = profiles.filter(profile => set.hostIds.includes(profile.id))
                const lastSession = typeof set.lastSession === 'string'
                  && hosts.some(profile => readRememberedSession(profile.id) === set.lastSession)
                  ? set.lastSession : undefined
                return h('div', { key: set.id, className: 'dsh-ssh-field' },
                  h('strong', null, set.name),
                  h('span', { className: 'dsh-ssh-note' }, hosts.map(profile => shownAddress(profile.id, profile.name)).join(' · ') || '—'),
                  h('div', { className: 'dsh-ssh-actions' },
                    lastSession && lastSession !== sessionId ? h('button', {
                      type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                      onClick: () => void openChat(lastSession, false),
                    }, label('resumeSet')) : null,
                    h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || hosts.length < 2,
                      onClick: () => void connectSelection(false, hosts, { savedSet: set }),
                    }, label('newSetChat')),
                    h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: busy !== null,
                      onClick: () => updateHostSets(hostSets.filter(item => item.id !== set.id)),
                    }, label('deleteSet')),
                  ),
                )
              }),
              selectedProfiles.length > 1 ? h('form', { className: 'dsh-ssh-field', onSubmit: saveSelectedSet },
                h('label', null, label('setName'), h('input', { value: setName, maxLength: 40, disabled: busy !== null,
                  onChange: event => setSetName(event.target.value),
                })),
                h('div', { className: 'dsh-ssh-actions' },
                  h('button', { type: 'submit', className: 'dsh-ssh-btn', disabled: busy !== null || setName.trim() === ''
                    || (hostSets.length >= MAX_PROFILES && !hostSets.some(set => set.name === setName.trim())),
                  }, label('saveSet')),
                ),
              ) : null,
            ) : null

          const jump = (profile,item) => {
            setHostQuery('')
            setHostGroup('')
            fold(folded.filter(g=>g!==(profile.group || '')))
            if (item) {
              setRecentTargets(prev=>({...prev,[profileKey([profile])]:{...item}}))
              selectCardTool(profile.id,'fsTitle')
            }
            requestAnimationFrame(()=>document.getElementById('dsh-host-' + profile.id)?.scrollIntoView({block:'center'}))
          }
          const fileMatches = p => {
            const list = searchListings.get(profileKey([p]))?.data
            if (!list) return []
            const prefix = list.path === '/' ? '' : list.path
            return list.entries.filter(e=>e.name.toLowerCase().includes(query) && !/^\.dsh-(trash|edit-backup)-/.test(e.name))
              .slice(0,6).map(e=>({path:prefix+'/'+e.name,kind:e.type==='dir'?'dir':'file'}))
          }
          const matchingPaths = p => {
            if (liveConn[p.id]?.state !== 'alive') return []
            const favorites = readFavorites(favoriteKey(profileKey([p])))
              .filter(d=>d.path.toLowerCase().includes(query)).map(d=>({...d,kind:'dir'}))
            const items = [...(recentSearch.get(p.id) || []),...fileMatches(p), ...favorites]
            return [...new Map(items.map(item=>[item.path,item])).values()]
          }
          const results = !query || privacy ? [] : [
            ...commands.filter(c=>c.name.toLowerCase().includes(query) || c.command.toLowerCase().includes(query)).map((c,i)=>
              actionButton(ui('复制命令 · ','Copy command · ') + maskIpText(c.name), async()=>{
                if (await copyToClipboard(c.command)) setNotice(label('commandCopied'))
                else setError(label('diagCopyFailed'))
              },false,{key:'cmd'+i})),
            ...profiles.flatMap(p=>matchingPaths(p)
              .map((item,i)=>actionButton(shownAddress(p.id,p.name+' · '+item.path),()=>jump(p,item),false,{key:p.id+':'+i}))),
            ...visibleProfiles.map(p=>actionButton(shownAddress(p.id,p.name),()=>jump(p),false,{key:p.id})),
          ].slice(0,12)
          const hostList = () => {
            const all = [...profiles].sort((a,b)=>Number(b.pinned===true)-Number(a.pinned===true))
            if (!grouped || !groups.length) return all.map(renderCard)
            return [...new Set(all.map(p=>p.group || ''))].map(group=>{
              const members = all.filter(p=>(p.group || '')===group)
              const count = members.filter(p=>visibleProfiles.includes(p)).length
              const closed = !query && folded.includes(group)
              return h('div',{key:group,hidden:!count||!!focused&&!members.some(p=>p.id===focused),className:'dsh-ssh-host-list'},
                !focused&&actionButton((closed?'▸ ':'▾ ') + shownAddress('group-filter',group || ui('未分组','Ungrouped')) + ' · ' + members.filter(p=>visibleProfiles.includes(p)&&isOnline(p)).length+'/'+count,
                  ()=>fold(closed?folded.filter(g=>g!==group):[...folded,group]),!!query,{'aria-expanded':!closed}),
                h('div',{className:'dsh-ssh-host-list',hidden:closed},members.map(renderCard)))
            })
          }
          const viewOptions = [
            actionButton(compact ? ui('标准视图','Standard') : ui('紧凑视图','Compact'),()=>{density(!compact);setViewModes({})},false,{key:'compact'}),
            groups.length > 0 && actionButton(ui('分组','Groups'),()=>groupBy(!grouped),false,{key:'groups','aria-pressed':grouped})
          ]
          return h('div', { className: 'dsh-ssh-root', ref: panelRoot, 'data-detail':!!focused, 'data-compact':compact, 'data-private':privacy },
            h('header', { className: 'dsh-ssh-topbar' },
              h('div', { className: 'dsh-ssh-head' },
                h('div', null,
                  h('h2', { className: 'dsh-ssh-title' }, label('title')),
                  profiles.length ? h('p', { className: 'dsh-ssh-sub' },
                    label('sessionCount')
                      .replace('{online}', profiles.filter(profile => liveConn[profile.id]?.state === 'alive').length)
                      .replace('{total}', profiles.length),
                  ) : null,
                ),
                selectedProfiles.length >= 2 && form === null ? h('button', {
                  type: 'button', className: 'dsh-ssh-btn dsh-ssh-share', disabled: busy !== null,
                  title: label('openSharedChat'),
                  'aria-label': `${label('openSharedChat')} (${selectedProfiles.length})`,
                  onClick: () => void connectSelection(false),
                }, h(PanelIcon, { name: 'chat' }), label('sharedChatShort'),
                h('span', { className: 'dsh-ssh-share-count' }, selectedProfiles.length)) : null,
                h('button', {
                  type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-primary', disabled: form !== null || busy !== null,
                  onClick: beginAdd,
                }, h(PanelIcon, { name: 'plus' }), label('add')),
              ),
              profiles.length > 0 && form === null ? h('div', { className: 'dsh-ssh-field dsh-ssh-tools' },
                h('div', { className: 'dsh-ssh-search' }, h(PanelIcon, { name: 'search' }), h('input', {
                  type: 'search', ref:searchBox, title:shortcut?'Ctrl+Shift+'+shortcut:undefined, value: hostQuery, onChange: event => setHostQuery(event.target.value),
                  'aria-label': ui('搜索主机、路径或常用命令','Hosts, paths or commands'), placeholder: ui('搜索主机、路径或常用命令','Hosts, paths or commands'),
                })),
                groups.length ? h('select', {
                  value: selectedGroup, 'aria-label': label('group'),
                  onChange: event => setHostGroup(event.target.value),
                }, h('option', { value: '' }, label('allGroups')),
                ...groups.map(group => h('option', { key: group, value: group }, shownAddress('group-filter', group)))) : null,
                groups.some(group => maskIpText(group) !== group) ? addressEye('group-filter') : null,
              ) : null,
            ),
            (privacy || (form === null && profiles.length > 0)) && h('div',{className:'dsh-view-bar'},
              !privacy && (narrow ? h('details',{className:'dsh-view-menu'},
                h('summary',null,ui('视图选项','View options')),h('div',{className:'dsh-ssh-actions'},...viewOptions)) : viewOptions),
              actionButton(privacy ? ui('退出隐私模式','Exit privacy') : ui('隐私模式','Privacy'),()=>{setEyeOpen({});protect(!privacy)},false,{'aria-pressed':privacy})),
            privacy && h('div',{className:'dsh-safe-list'},...profiles.map((p,i)=>h('div',{key:p.id},ui('主机 ','Host ')+(i+1)+' · '+label(liveConn[p.id]?.state==='alive'?'connected':'disconnected')))),
            results.length>0 && h('div',{className:'dsh-report-list dsh-ssh-field'},...results),
            profileStorageFailed ? h('p', { className: 'dsh-ssh-banner', role: 'alert' }, label('profileStorageIssue')) : null,
            renderSessionOverview(),
            selectedProfiles.length > 0 && form === null && sessionProfiles.length > 0
              ? h('button', { type: 'button', className: 'dsh-ssh-btn',
                disabled: busy !== null,
                onClick: () => void connectSelection(true),
              }, text(tt, 'addToChat', zh.addToChat)) : null,
            renderSavedSets(),
            sharedChatLink !== undefined && sharedChatLink !== sessionId ? h('button', {
              type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
              onClick: () => void openChat(sharedChatLink, false),
            }, text(tt, 'openChat', zh.openChat)) : null,
            error !== '' ? h('div', { className: 'dsh-ssh-banner', role: 'alert' },
              maskIpText(error) !== error ? addressEye('feedback') : null,
              errorDetails(shownAddress('feedback', error)),
              h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', 'aria-label': label('closeNotice'), onClick: () => setError('') }, '×'),
            ) : null,
            notice !== '' ? h('div', { className: 'dsh-ssh-ok', role: 'status', 'aria-live': 'polite' }, maskIpText(notice) !== notice ? addressEye('feedback') : null, shownAddress('feedback', notice)) : null,
            diagnosis && error && (!diagnosis.message || error.includes(diagnosis.message)) ? h('div', { className: 'dsh-ssh-field' },
              diagnosis.code === 'host-key-changed' ? h('div', { className: 'dsh-ssh-note' },
                h('div', null, text(tt, 'receivedFingerprint', '本次收到的指纹'), ' · ', diagnosis.fingerprints?.presented ?? text(tt, 'fingerprintUnavailable', 'OpenSSH 未提供')),
                h('div', null, text(tt, 'trustedFingerprint', '原指纹'), ' · ', diagnosis.fingerprints?.previous ?? text(tt, 'fingerprintUnavailable', 'OpenSSH 未提供')),
              ) : null,
              h('button', { type: 'button', className: 'dsh-ssh-btn',
                onClick: async () => {
                  const copied = await copyToClipboard(connectionReport(diagnosis, serverVersion, localOpenSsh))
                  setNotice(copied ? text(tt, 'diagCopied', '连接诊断已复制。') : text(tt, 'diagCopyFailed', '复制诊断失败。'))
                },
              }, text(tt, 'copyDiagnostics', zh.copyDiagnostics)),
            ) : null,
            renderForm(),
            profiles.length === 0 && form === null
              ? h('div', { className: 'dsh-ssh-empty' },
                h('strong', null, text(tt, 'emptyTitle', '还没有主机')),
                h('span', null, text(tt, 'emptyBody', '添加一台SSH 服务。密码或密钥口令只保存在本机 DSH 凭据库。')),
              )
              : (form !== null
                ? null
                : h('div', { className: 'dsh-ssh-host-list' }, visibleProfiles.length === 0 && h('div', { className: 'dsh-ssh-empty', role: 'status' }, text(tt, 'noMatchingHosts', '没有匹配的主机')),hostList())),
            !privacy&&form===null&&section(Center,{profiles,label,jobs,display:shownAddress,open:selectCardTool}),
            form === null ? h('details', { className: 'dsh-ssh-workspace-tools' },
              h('summary', null, h(PanelIcon, { name: 'sliders' }), label('workspaceTools')),
              h('div', { className: 'dsh-ssh-workspace-body' },
              h('label',{className:'dsh-ssh-field'},ui('搜索主机快捷键','Host search shortcut'),
                h('select',{value:shortcut,onChange:e=>changeKey(e.target.value)},
                  ...['F','J','K','H',''].map(k=>h('option',{key:k,value:k},k?'Ctrl+Shift+'+k:ui('关闭','Off'))))),
              form === null ? renderAllHostsOverview() : null,
              profiles.length > 0 && form === null ? h(CommandFavorites, {
                commands, updateCommands, query, setNotice, setError, tt,
              }) : null,
              form === null ? h('details', { className: 'dsh-ssh-utilities' },
                h('summary', null, text(tt, 'backupTitle', zh.backupTitle)),
                h('details', null,
                  h('summary', null, label('hostBackupHistory')),
                  ...readLocalList(PROFILE_HISTORY_KEY).map((item, i) => h('button', { type: 'button', key: i,
                    className: 'dsh-ssh-btn', disabled: busy !== null || !Array.isArray(item?.rows),
                    onClick: () => {
                      const rows = item.rows.map(backupProfile).filter(Boolean)
                      setRestoreRows(rows)
                      setImportPreview(rows.map(profile => ({ profile, favorites: [] })))
                    },
                  }, label('hostBackupReview') + ' · ' + formatTime(item.at))),
                  readLocalList(PROFILE_HISTORY_KEY).length ? null : h('p', { className: 'dsh-ssh-note' }, label('hostBackupEmpty'))),

                h('input', { ref: backupInput, type: 'file', accept: '.json,application/json', hidden: true,
                  onChange: event => { const file = event.target.files[0]; event.target.value = ''; void previewImport(file) },
                }),
                h('div', { className: 'dsh-ssh-actions' },
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || !profiles.length,
                    onClick: exportProfiles }, text(tt, 'backupExport', zh.backupExport)),
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null,
                    onClick: () => backupInput.current?.click() }, text(tt, 'backupImport', zh.backupImport)),
                ),
                h('label', null, h('input', { type: 'checkbox', checked: autoCopy,
                  onChange: event => {
                    const enabled = event.target.checked
                    setAutoCopy(enabled)
                    try { localStorage.setItem('dsh.ssh-servers.auto-copy', enabled ? '1' : '0') } catch { /* Panel setting still applies. */ }
                  },
                }), ' ', label('autoCopyPrompt')),
                h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null, onClick: () => void loadConfig() }, label('sshConfig')),
                configRows !== null ? h('div', { className: 'dsh-ssh-field' },
                  configRows.length ? null : h('p', null, label('sshEmpty')),
                  ...configRows.map((row, i) => {
                    const target = importTarget(row)
                    const duplicate = profileTargets.has(target)
                    const sameTarget = !row.selected && selectedTargets.has(target)
                    return h('div', { key: row.name }, h('label', null,
                      h('input', { type: 'checkbox', checked: row.selected && !duplicate,
                        disabled: busy !== null || duplicate || sameTarget || row.skipped.length > 0 || (!row.selected && profiles.length + selectedConfig.length >= MAX_PROFILES),
                        onChange: e => setConfigRows(configRows.map((item, n) => n === i ? { ...item, selected: e.target.checked } : item)),
                      }), shownAddress('import:' + row.name, row.name), ' · ', shownAddress('import:' + row.name, row.username), '@', shownAddress('import:' + row.name, row.host), ':', row.port, ' · ', shownAddress('import:' + row.name, row.keyPath || label('sshNoKey')),
                      row.skipped.length ? ' · ' + label('sshBlocked') + ' (' + row.skipped.join(', ') + ')' : '',
                      duplicate ? ' · ' + label('sshExisting') : '',
                      row.proxyJump ? ' · ' + label('viaJump') + ' ' + shownAddress('import:' + row.name, row.proxyJump.host) : ''), addressEye('import:' + row.name))
                  }),
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || !configRows.some(row => row.selected),
                    onClick: () => void importConfig() }, label('sshApply')),
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null, onClick: () => setConfigRows(null) }, label('cancel')),
                ) : null,
                importPreview !== null ? h(React.Fragment, null,
                  restoredCount ? h('p', { role: 'status' }, label('hostBackupMatching').replace('{count}', restoredCount)) : null,
                  h('p', { role: 'status' }, text(tt, 'backupPreview', zh.backupPreview)
                    .replace('{add}', accepted.length).replace('{duplicates}', importPreview.length - additions.length - restoredCount)
                    .replace('{overflow}', additions.length - accepted.length)),
                  accepted.length ? h('ul', null, accepted.map(({profile}) => h('li', { key: importTarget(profile) }, shownAddress('backup:' + importTarget(profile), profile.name), addressEye('backup:' + importTarget(profile))))) : null,
                  h('div', { className: 'dsh-ssh-actions' },
                    h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy !== null || (!accepted.length && !restoredCount),
                      onClick: applyImport }, text(tt, 'backupConfirm', zh.backupConfirm)),
                    h('button', { type: 'button', className: 'dsh-ssh-btn', onClick: () => { setImportPreview(null); setRestoreRows(null) } }, text(tt, 'cancel', zh.cancel)),
                  ),
                ) : null,
              ) : null,
              ),
            ) : null,
            h('footer', { className: 'dsh-ssh-version dsh-ssh-note' },
              label('versionInfo').replace('{client}', CLIENT_VERSION).replace('{server}', serverVersion ?? (serverVersion === null ? label('versionUnknown') : '…')),
              serverVersion && serverVersion !== CLIENT_VERSION
                ? h('div', { role: 'status' }, label('versionMismatch'))
                : null,
            ),
          )
        }

        ctx.effect(() => ctx.sidebarRightTabs.register({
          id: PLUGIN_ID,
          kind: TAB_KIND,
          title: () => text(t, 'title', 'SSH 服务'),
          guide: [{
            id: 'ssh-servers',
            order: 24,
            title: () => text(t, 'title', 'SSH 服务'),
            description: () => text(t, 'description', '保存主机并建立 SSH 会话。'),
            icon: SshIcon,
          }],
        }), 'ssh-servers: tab type')

        // 文件浏览已并入 HostsPanel：在已连接主机的卡片内按需展开，
        // 不再注册独立的「SSH 服务文件」标签页，也不再有单独的 panel body。
        ctx.effect(() => ctx.slots.inject('sidebar.right.pane.tab', () => ctx.slots.register({
          name: 'sidebar.right.pane.tab',
          key: PLUGIN_ID,
          locale: NS,
          inject: (sessionId) => ({ sessionId }),
        }, HostsPanel)), 'ssh-servers: panel body')

        ctx.effect(() => ctx.slots.inject('conversation.session.header.utilities', () => ctx.slots.register({
          name: 'conversation.session.header.utilities',
          id: 'ssh-servers',
          order: 35,
          locale: NS,
          inject: sessionId => ({ sessionId }),
        }, HeaderButton)), 'ssh-servers: header button')


      },
    }
  },
})
