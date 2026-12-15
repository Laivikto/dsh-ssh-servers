    function FileBrowserSection(props) {
      const { hostId, hostName, hostUser, hostAddr, canUpload, bindingKey, onActivity, tt: sectionT, revealAddress } = props
      const displayError = value => revealAddress ? value : maskIpText(value)
      const privateInput = value => {
        const shown=displayError(value)
        return shown===value?{value}:{value:shown,readOnly:true,title:ui('请先显示 IP 再编辑','Reveal IP before editing')}
      }
      const directoryKey = `dsh.ssh-servers.last-directory.v1:${bindingKey ?? hostId}`
      const recoveryKey = `dsh.ssh-servers.pending-upload.v1:${bindingKey ?? hostId}`
      const tt = sectionT ?? ((k, d) => d ?? k)
      const favoritesKey = favoriteKey(bindingKey ?? hostId)
      const [favorites, setFavorites] = React.useState(() => readFavorites(favoritesKey))
      const [manageFavorites, setManageFavorites] = React.useState(false)
      const updateFavorites = next => {
        setFavorites(next)
        try { localStorage.setItem(favoritesKey, JSON.stringify(next)) } catch { /* 保留当前面板的收藏。 */ }
      }
      const [loadedPath, setLoadedPath] = React.useState(null)
      const [path, setPath] = React.useState('/')
      const [parent, setParent] = React.useState(null)
      const [hasMore, setHasMore] = React.useState(false)
      const [listLimit, setListLimit] = React.useState(500)
      const [entries, setEntries] = React.useState([])
      const [loading, setLoading] = React.useState(false)
      const [error, setError] = React.useState('')
      const [notice, setNotice] = React.useState('')
      const scope = bindingKey ?? hostId
      const [filter, setFilter] = useSetting('dsh.filter:' + scope, '')
      const delayed = useDelayed(filter)
      const keyword = entries.length > 100 ? delayed : filter
      const [versions, setVersions] = useSetting('dsh.versions:' + scope, [])
      const [nav, navigate] = useState({ paths: [], index: -1 })
      const dirty = useRef(false)
      const saving = useRef(false)
      useNoticeTimeout(notice, setNotice)
      useFeedback(error,notice)
      const [dirsOnly, setDirsOnly] = useSetting('dsh.dirs:' + scope, false)
      const mutating = useRef(false)
      const [editor, setEditor] = React.useState(null)
      const [previewFile, setPreviewFile] = React.useState(null)
      const draftKey = 'dsh.draft:' + scope + ':' + previewFile?.path
      dirty.current = !!editor && editor.value !== previewFile?.text
      saving.current = !!editor?.busy
      const canLeave = () => !saving.current && (!dirty.current || window.confirm(ui('有未保存的编辑，离开并保留本次会话的草稿？','Leave unsaved changes as a session draft?')))
      const draft = () => {
        try { return sessionStorage.getItem(draftKey) } catch { return null }
      }
      useEffect(() => {
        if (!dirty.current) return
        const warn = event => { event.preventDefault(); event.returnValue = '' }
        window.addEventListener?.('beforeunload', warn)
        return () => window.removeEventListener?.('beforeunload', warn)
      }, [dirty.current])
      const [findPreview, setFindPreview] = React.useState(false)
      const [comparison, setComparison] = React.useState(null)
      const [comparePath, setComparePath] = React.useState('')
      const compareInput = React.useRef(null)
      const [queuedUploads, setQueuedUploads] = React.useState([])
      const [finishedUploads, setFinishedUploads] = React.useState([])
      const [downloads, renderDownloads] = React.useState([])
      const queueRef=useRef([])
      const setDownloads=update=>{
        queueRef.current=update(queueRef.current)
        renderDownloads(queueRef.current)
      }
      const enhanced=props.caps?.part===MiB
      const maxUpload=enhanced?256*MiB:32*MiB
      const maxDownload=enhanced?256*MiB:8*MiB
      const [paused, setPaused] = React.useState(false)
      const [limit, setLimit] = useSetting('dsh.transfer.limit:' + hostId, 0)
      const limitKiB = [512,1024,2048].includes(limit) ? limit : 0
      const currentLimit=useRef(limitKiB)
      currentLimit.current=limitKiB
      const togglePause = () => {
        if (!paused && downloads.some(row => row.partial && row.result === 'Running')) activeDownload.current?.abort()
        setPaused(!paused)
      }
      const [selectedUpload, setSelectedUpload] = React.useState(null)
      const [uploadProgress, setUploadProgress] = React.useState(null)
      const [verifyingUpload, setVerifyingUpload] = React.useState(false)
      const [uncertainUpload, setUncertainUpload] = React.useState(() => {
        try {
          const record = JSON.parse(localStorage.getItem(recoveryKey))
          if (typeof record?.directory === 'string' && typeof record?.name === 'string') return record
        } catch { /* 浏览器限制本地存储。 */ }
        return null
      })
      const fileInput = React.useRef(null)
      const folderInput = React.useRef(null)
      const uploading = React.useRef(false)
      const autoUpload = React.useRef(false)
      const activeDownload = React.useRef(null)
      const [rate,speed]=useState('')
      useEffect(()=>{
        const jobs=downloads.filter(r=>['Waiting','Running'].includes(r.result)).map(r=>({name:r.name,action:'Download',status:r.rate||r.result}))
        if(selectedUpload)jobs.unshift({name:selectedUpload.name,action:'Upload',status:uploadProgress===null?'Waiting':uploadProgress+'% · '+rate})
        for(const row of queuedUploads)jobs.push({name:row.name,action:'Upload',status:'Waiting'})
        props.onTransfers?.(hostId,jobs)
      },[hostId,downloads,queuedUploads,selectedUpload,uploadProgress,rate])
      useEffect(()=>()=>props.onTransfers?.(hostId,[]),[hostId])
      const transferId = React.useRef(0)
      const uploadCheckSeq = React.useRef(0)
      // 预览请求序号：防止先发后到的响应覆盖当前选择
      const previewSeq = React.useRef(0)
      const listRequest = React.useRef(null)
      const previewRequest = React.useRef(null)
      React.useEffect(() => () => {
        listRequest.current?.abort()
        previewRequest.current?.abort()
      }, [hostId])
      // 目录请求序号：快速连续切换目录时，先发后到的旧响应不能覆盖当前目录
      const listSeq = React.useRef(0)
      const [sortBy, setSortBy] = useSetting('dsh.sort:' + scope, 'name')
      const [sortAsc, setSortAsc] = useSetting('dsh.asc:' + scope, true)
      const alive = React.useRef(true)
      // 挂载时显式置 true：StrictMode 会「挂载→清理→再挂载」，
      // 只在清理里置 false 会让第二次挂载后一直认为已卸载。
      React.useEffect(() => {
        alive.current = true
        return () => { alive.current = false }
      }, [])

      const rememberFile = (kind, path) => {
        if (!bindingKey || typeof path !== 'string') return
        const rows = readRecentFiles(bindingKey)
        if (rows[0]?.kind === kind && rows[0]?.path === path) return
        try {
          localStorage.setItem(recentFileKey(bindingKey), JSON.stringify([
            { kind, path }, ...rows.filter(row => row.kind !== kind || row.path !== path),
          ].slice(0, 8)))
          props.onRecentChange?.()
        } catch { /* 历史记录仅作快捷入口。 */ }
      }
      const rememberFileRef = React.useRef(rememberFile)
      rememberFileRef.current = rememberFile

      // 连接状态由 HostsPanel 的心跳统一提供。
      // 换主机时回到根目录并清掉上一台的预览与筛选。
      React.useEffect(() => {
        setPath('/')
        setParent(null)
        setEntries([])
        setPreviewFile(null)
        setError('')
        setNotice('')
        previewSeq.current++
      }, [hostId])

      const load = React.useCallback(async (targetPath, limit = 500, index) => {
        if (mutating.current || !canLeave()) return
        // 换目录后旧预览已失效，同时作废在途的预览请求
        previewSeq.current++
        const mine = ++listSeq.current
        previewRequest.current?.abort()
        listRequest.current?.abort()
        const controller = new AbortController()
        listRequest.current = controller
        setPreviewFile(null)
        setEditor(null)
        setComparison(null)
        setComparePath('')
        setLoading(true)
        setError('')
        setNotice('')
        try {
          const epoch=listingEpoch
          const cacheKey=JSON.stringify([scope,targetPath,limit])
          const cached=dirCache.get(cacheKey)
          const data = index!==undefined&&cached&&Date.now()-cached.at<5000?cached.data:
            await sharedRead('fs-list', { hostId, path: targetPath, limit }, AbortSignal.any([controller.signal, AbortSignal.timeout(25_000)]))
          if(epoch===listingEpoch&&!controller.signal.aborted&&data!==cached?.data){
            cacheResult(dirCache,cacheKey,data,5000,12)
          }
          if (!alive.current || mine !== listSeq.current) return
          setPath(data.path)
          navigate(prev => {
            if (index !== undefined) return { ...prev, index }
            if (prev.paths[prev.index] === data.path) return prev
            const paths = [...prev.paths.slice(0, prev.index + 1), data.path].slice(-50)
            return { paths, index: paths.length - 1 }
          })
          setLoadedPath(data.path)
          rememberFileRef.current('dir', data.path)
          try { localStorage.setItem(directoryKey, data.path) } catch { /* 本地存储不可用。 */ }
          setParent(data.parent ?? null)
          setHasMore(data.hasMore === true)
          setListLimit(limit)
          const items = Array.isArray(data.entries) ? data.entries : []
          if(epoch===listingEpoch)props.onListing?.(data.path,items)
          setEntries(items)
          return true
        } catch (reason) {
          if (!alive.current || mine !== listSeq.current) return
          setError(reason instanceof ApiError ? reason.message : String(reason))
          if (limit === 500) { setEntries([]); setHasMore(false) }
          if (reason instanceof ApiError && reason.data?.code === 'dir-unreadable') return 'unreadable'
        } finally {
          if (alive.current && mine === listSeq.current) setLoading(false)
        }
      }, [hostId, directoryKey])

      const checkUpload = async (item) => {
        const mine = ++uploadCheckSeq.current
        setSelectedUpload({ ...item, checking: true, remote: null })
        setError('')
        try {
          const remote = await api('fs-upload/check', { hostId, directory: item.directory, name: item.name, folderRoot: item.folderRoot }, AbortSignal.timeout(20_000))
          if (alive.current && mine === uploadCheckSeq.current) setSelectedUpload({ ...item, checking: false, remote })
        } catch (reason) {
          if (!alive.current || mine !== uploadCheckSeq.current) return
          autoUpload.current = false
          setSelectedUpload({ ...item, checking: false, remote: null })
          setError(formatError(reason))
        }
      }

      const nextUpload = () => {
        const [next, ...rest] = queuedUploads
        if (!next) autoUpload.current = false
        setQueuedUploads(rest)
        setSelectedUpload(null)
        if (next) void checkUpload(next)
      }

      const selectUpload = (files, fromFolder = false) => {
        if (!canUpload || loading || uploading.current || selectedUpload !== null || uncertainUpload !== null || files.length === 0) return
        uploadCheckSeq.current++
        setSelectedUpload(null)
        setError('')
        setNotice('')
        const failed = finishedUploads.filter(row => row.file)
        if (files.length + failed.length > 20 || Array.from(files).some(file => file.size > maxUpload)) {
          setError(text(tt, 'uploadQueueLimit', zh.uploadQueueLimit).replace(/(?:32 MB|256 MiB)/,maxUpload/MiB+' MiB'))
          return
        }
        const root = path === '/' ? '' : path
        const batch = []
        for (const file of files) {
          const parts = fromFolder ? String(file.webkitRelativePath ?? '').split('/').slice(0, -1) : []
          if (fromFolder && (!parts.length || parts.length > 12 || parts.some(part =>
            !part || part === '.' || part === '..' || /[\\\x00-\x1f\x7f]/u.test(part)))) {
            setError(text(tt, 'uploadQueueLimit', zh.uploadQueueLimit).replace(/(?:32 MB|256 MiB)/,maxUpload/MiB+' MiB'))
            return
          }
          batch.push({ id: ++transferId.current, file, name: file.name,
            directory: parts.length ? root + '/' + parts.join('/') : path,
            ...(parts.length ? { folderRoot: path } : {}),
          })
        }
        const [first, ...rest] = batch
        setQueuedUploads(rest)
        setFinishedUploads(failed)
        void checkUpload(first)
      }

      const settleUpload = (item, result, keepFile = false) => {
        const { id, name, directory, folderRoot } = item
        setFinishedUploads(rows => [...rows.filter(row => row.id !== id),
          { id, name, directory, folderRoot, result, ...(keepFile && item.file ? { file: item.file } : {}) }])
      }

      const retryUploads = (items, automatic = false) => {
        if (!canUpload || uploading.current || selectedUpload !== null || uncertainUpload !== null) return
        const [first, ...rest] = items
        if (!first) return
        const ids = new Set(items.map(item => item.id))
        setFinishedUploads(rows => rows.filter(row => !ids.has(row.id)))
        setQueuedUploads(rest)
        autoUpload.current = automatic
        void checkUpload(first)
      }

      const upload = async () => {
        if (paused || !canUpload || selectedUpload?.remote == null || uploading.current || uncertainUpload !== null) return
        const { file, directory, name, remote, folderRoot } = selectedUpload
        const requestedList = listSeq.current
        uploading.current = true
        setError('')
        setUploadProgress(0)
        const began=Date.now()
        speed('')
        const pending = { directory, name, size: file.size }
        try {
          if (file.size<=8*MiB && typeof globalThis.crypto?.subtle?.digest === 'function' && typeof file.arrayBuffer === 'function') {
            try {
              const bytes = new Uint8Array(await globalThis.crypto.subtle.digest('SHA-256', await file.arrayBuffer()))
              pending.digest = Array.from(bytes, byte => byte.toString(16).padStart(2, '0')).join('')
            } catch { /* 大小核对仍可用。 */ }
          }
          if (!alive.current) return
          storeUploadResult(recoveryKey, pending)
          const result = await uploadBinary({ hostId, directory, name, folderRoot, ...(limitKiB ? {limitKiB} : {}), overwrite: remote.exists === true }, file, progress => {
            if (alive.current) { setUploadProgress(progress);speed(transferRate(file.size*progress/100,file.size,began)) }
          })
          clearListingCaches()
          recordActivity(hostId, 'Upload', 'Ok')
          onActivity?.()
          storeUploadResult(recoveryKey, null)
          if (!alive.current) return
          settleUpload(selectedUpload, 'Ok')
          nextUpload()
          if (directory === loadedPath && requestedList === listSeq.current) await load(directory)
          if (alive.current) setNotice(`${text(tt, 'uploadDone', '写入完成')} ${result.path}` + (result.resumedAt ? ui(' · 续传校验通过，起点 ',' · Resume verified from ')+humanSize(result.resumedAt) : ''))
        } catch (reason) {
          const code = reason instanceof ApiError ? reason.data?.code : undefined
          const unknown = code === 'upload-interrupted' || code === 'upload-result-unknown'
          recordActivity(hostId, 'Upload', unknown ? 'Unknown' : 'Failed')
          onActivity?.()
          if (!unknown) storeUploadResult(recoveryKey, null)
          if (!alive.current) return
          if (code === 'upload-conflict') {
            autoUpload.current = false
            await checkUpload(selectedUpload)
          } else if (unknown) {
            autoUpload.current = false
            setUncertainUpload(pending)
          } else {
            settleUpload(selectedUpload, 'Failed', true)
            nextUpload()
            setError(formatError(reason))
          }
        } finally {
          uploading.current = false
          if (alive.current) setUploadProgress(null)
        }
      }

      React.useEffect(() => {
        if (autoUpload.current && selectedUpload?.remote?.exists === false && uploadProgress === null && uncertainUpload === null) void upload()
      }, [selectedUpload, uploadProgress, uncertainUpload, canUpload, paused])

      React.useEffect(() => {
        if (props.recentTarget) return
        let directory = '/'
        try { directory = localStorage.getItem(directoryKey) || '/' } catch { /* 本地存储不可用。 */ }
        let cancelled = false
        void load(directory).then(result => {
          if (!cancelled && directory !== '/' && result === 'unreadable') void load('/')
        })
        return () => { cancelled = true }
      }, [load, directoryKey])

      const openEntry = (entry) => {
        if (entry.type === 'dir') {
          const base = path === '/' ? '' : path
          void load(`${base}/${entry.name}`)
        }
      }

      const goUp = () => {
        if (parent !== null) void load(parent)
      }

      /** 点击文件：在面板内预览内容。 */
      const openPreview = async (entry, full = path === '/' ? `/${entry.name}` : `${path}/${entry.name}`) => {
        if (hostId === undefined) return
        if (mutating.current || !canLeave()) return
        const mine = ++previewSeq.current
        previewRequest.current?.abort()
        const controller = new AbortController()
        previewRequest.current = controller
        setEditor(null)
        setFindPreview(false)
        setComparison(null)
        setComparePath('')
        setPreviewFile({ loading: true, name: entry.name, path: full, size: entry.size })
        try {
          const data = await sharedRead('fs-preview', { hostId, path: full }, AbortSignal.any([controller.signal, AbortSignal.timeout(25_000)]))
          if (!alive.current || mine !== previewSeq.current) return
          rememberFile('file', data.path ?? full)
          setPreviewFile({
            loading: false,
            name: data.name,
            type: entry.type ?? 'file',
            path: data.path,
            size: data.size,
            mode: data.mode,
            kind: data.kind,
            text: data.text,
            digest: data.digest,
            hex: data.hex,
            mime: data.mime,
            base64: data.base64,
            truncated: data.truncated === true,
          })
        } catch (reason) {
          if (!alive.current || mine !== previewSeq.current) return
          setPreviewFile(null)
          setError(reason instanceof ApiError ? reason.message : String(reason))
        }
      }

      React.useEffect(() => {
        const target = props.recentTarget
        if (!target) return
        props.onRecentHandled?.(target)
        const slash = target.path.lastIndexOf('/')
        if (target.kind === 'dir') void load(target.path)
        else void load(target.path.slice(0, slash) || '/').then(result => {
          if (result === true && alive.current) void openPreview({ name: target.path.slice(slash + 1) }, target.path)
        })
      }, [props.recentTarget])

      const saveEdit = async () => {
        if (!editor?.reviewed || editor.busy || !canUpload || uploading.current) return
        const current = previewFile
        const previewAtStart = previewSeq.current
        const slash = current.path.lastIndexOf('/')
        const directory = current.path.slice(0, slash) || '/'
        const name = current.path.slice(slash + 1)
        const payload = new Blob([editor.value], { type: 'text/plain;charset=utf-8' })
        uploading.current = true
        setEditor(previous => ({ ...previous, busy: true }))
        try {
          const result = await uploadBinary({ hostId, directory, name, overwrite: true, baseDigest: current.digest }, payload, () => {})
          recordActivity(hostId, 'Upload', 'Ok')
          if (!alive.current) return
          onActivity?.()
          clearListingCaches()
          if (previewSeq.current === previewAtStart) {
            try { sessionStorage.removeItem(draftKey) } catch {}
            if (result.backup) setVersions(prev => [{ path:current.path, backup:result.backup, at:Date.now() }, ...prev].slice(0,100))
            dirty.current = false
            saving.current = false
            await openPreview(current, current.path)
            setNotice(text(tt, 'editRemoteSaved', zh.editRemoteSaved) + ' · ' + result.backup)
          }
        } catch (reason) {
          if (alive.current) {
            setError(formatError(reason))
            setEditor(previous => previous ? { ...previous, busy: false, reviewed: false } : previous)
          }
        } finally {
          uploading.current = false
        }
      }

      const compare = async (readText) => {
        const mine = ++previewSeq.current
        setComparison({ busy: true })
        try {
          const other = await readText()
          if (!alive.current || mine !== previewSeq.current) return
          const rows = diffText(previewFile.text, other.text)
          if (rows === null) throw new Error(text(tt, 'fileCompareComplex', zh.fileCompareComplex))
          setComparison({ name: other.name, rows })
        } catch (reason) {
          if (alive.current && mine === previewSeq.current) setComparison({ error: formatError(reason) })
        }
      }

      const enqueue = requests => {
        const pending = queueRef.current.filter(row=>row.result!=='Ok')
        const paths = new Set(pending.map(row=>row.path))
        const accepted=[]
        let duplicate=0, full=0, tooBig=0
        for(const {entry,path:target,folder} of requests){
          if(paths.has(target)){duplicate++;continue}
          if(!folder && entry.size>maxDownload){tooBig++;continue}
          if(pending.length+accepted.length>=20){full++;continue}
          paths.add(target)
          const regular=!folder&&entry.type==='file'&&entry.size>0
          const disk=regular&&enhanced&&(entry.size>=MiB||currentLimit.current>0)
          const partial=regular&&(disk||entry.size>=MiB||currentLimit.current>0)
          accepted.push({id:++transferId.current,name:entry.name,path:target,folder,regular,disk,
            partial:partial?{parts:[],offset:0}:null,result:'Waiting'})
        }
        if(accepted.length)setDownloads(rows=>[...rows.filter(r=>r.result==='Ok').slice(-19),...pending,...accepted])
        if(full||duplicate||tooBig)setQueueReport(ui('已加入 ','Queued ')+accepted.length+ui(' · 重复 ',' · duplicates ')+duplicate+
          ui(' · 队列已满，未加入 ',' · no slots ')+full+ui(' · 超限 ',' · oversized ')+tooBig)
        else setQueueReport('')
      }
      const [queueReport,setQueueReport]=useState('')
      const download = (entry, full = path === '/' ? '/'+entry.name : path+'/'+entry.name, folder = false) =>
        enqueue([{entry,path:full,folder}])

      const updateDownload = (id, result) => setDownloads(rows => rows.map(row => row.id === id ? { ...row, result } : row))

      const runDownload = async (entry, controller) => {
        setError('')
        setNotice('')
        try {
          // 走二进制接口：直接拿字节流，省掉 base64 的 33% 膨胀与大字符串解析。
          let blob,filename=entry.name
          if(entry.partial){
            const receive=entry.disk?readParts:resumeDownload
            blob=await receive(hostId,entry,controller.signal,rate=>setDownloads(rows=>rows.map(r=>r.id===entry.id?{...r,rate}:r)),currentLimit)
          }else{
          const response = await fetch(apiUrl('fs-download-raw'), {
            method: 'POST',
            credentials: 'same-origin',
            headers: { 'content-type': 'application/json' },
            body: JSON.stringify({ hostId, path: entry.path, lang: apiLang, ...(entry.folder ? { folder: true } : {}) }),
            signal: AbortSignal.any([controller.signal, AbortSignal.timeout(35_000)]),
          })
          const isJsonError = (response.headers.get('content-type') ?? '').includes('application/json')
          if (!response.ok || isJsonError) {
            let data = null
            try { data = await response.json() } catch { /* 非 JSON 响应 */ }
            throw new ApiError(data?.message ?? `HTTP ${response.status}`, data)
          }
          const encodedName = response.headers.get('x-dsh-ssh-filename')
          if (encodedName !== null) {
            try { filename = decodeURIComponent(encodedName) } catch { /* 保留原名 */ }
          }
          blob = await response.blob()
          }
          if (controller.signal.aborted || !alive.current) return
          const url = URL.createObjectURL(blob)
          const a = document.createElement('a')
          a.href = url
          a.download = filename
          document.body.appendChild(a)
          a.click()
          document.body.removeChild(a)
          setTimeout(() => {
            URL.revokeObjectURL(url)
            if(entry.disk)void discardPartial(entry.partial)
          },entry.disk?60000:5000)?.unref?.()
          recordActivity(hostId, 'Download', 'Ok')
          onActivity?.()
          if(entry.partial&&!entry.disk)void discardPartial(entry.partial)
          updateDownload(entry.id, 'Ok')
          setNotice(text(tt, 'fsDownloaded', '已下载 {name}（{size}）')
            .replace('{name}', filename)
            .replace('{size}', humanSize(blob.size)))
        } catch (reason) {
          if (controller.signal.aborted || !alive.current) return
          recordActivity(hostId, 'Download', 'Failed')
          onActivity?.()
          expirePartial(entry.partial)
          updateDownload(entry.id, 'Failed')
          setError(reason instanceof ApiError ? reason.message : String(reason))
        } finally {
          if (activeDownload.current === controller) activeDownload.current = null
          if (!alive.current) void discardPartial(entry.partial)
          else if (controller.signal.aborted && entry.partial) {
            if(entry.disk&&!entry.partial.sink)void discardPartial(entry.partial)
            updateDownload(entry.id, 'Waiting')
          }
        }
      }

      React.useEffect(() => {
        const next = downloads.find(row => row.result === 'Waiting')
        if (paused || !next || activeDownload.current || hostId === undefined) return
        const controller = new AbortController()
        if(next.regular && !next.partial && currentLimit.current){
          next.partial={parts:[],offset:0}
          next.disk=enhanced
        }
        activeDownload.current = controller
        updateDownload(next.id, 'Running')
        void runDownload(next, controller)
      }, [downloads, hostId, paused])
      React.useEffect(() => () => {
        activeDownload.current?.abort()
        for(const row of queueRef.current)if(row.result!=='Ok'&&row.result!=='Running')void discardPartial(row.partial)
      }, [])

      const finishUploadCheck = (result = 'Unknown') => {
        if (selectedUpload) settleUpload(selectedUpload, result, result === 'Failed')
        storeUploadResult(recoveryKey, null)
        setUncertainUpload(null)
        nextUpload()
      }
      const verifyUpload = async (compareContents) => {
        if (verifyingUpload || uncertainUpload === null) return
        setVerifyingUpload(true)
        try {
          const { directory, name, size, digest } = uncertainUpload
          const result = await api('fs-upload/check', { hostId, directory, name, verify: true,
            ...(compareContents ? { hashSize: size } : {}) }, AbortSignal.timeout(20_000))
          if (!alive.current) return
          let key = 'uploadMissing'
          if (result.exists) {
            if (!Number.isSafeInteger(result.size) || !Number.isSafeInteger(size)) key = 'uploadSizeUnknown'
            else if (result.size !== size) key = 'uploadSizeMismatch'
            else if (!compareContents) key = 'uploadSizeMatches'
            else if (!result.digest) key = 'uploadContentUnavailable'
            else key = result.digest === digest ? 'uploadContentMatches' : 'uploadContentMismatch'
          }
          setError('')
          setNotice(text(tt, key, zh[key]) + ' ' + name)
          if (key === 'uploadContentMatches') finishUploadCheck('Ok')
          if (['uploadMissing', 'uploadSizeMismatch', 'uploadContentMismatch'].includes(key)) finishUploadCheck('Failed')
        } catch (reason) {
          if (alive.current) setError(formatError(reason))
        } finally {
          if (alive.current) setVerifyingUpload(false)
        }
      }

      const sorted = React.useMemo(() => {
        const kw = keyword.trim().toLowerCase()
        let list = entries.filter(e => !/^\.dsh-(trash|edit-backup)-[a-f0-9-]{36}$/u.test(e.name) && (!dirsOnly || e.type === 'dir') && String(e.name).toLowerCase().includes(kw))
        list = [...list].sort((a, b) => {
          // 目录永远在前
          if (a.type === 'dir' && b.type !== 'dir') return -1
          if (a.type !== 'dir' && b.type === 'dir') return 1
          let cmp = 0
          if (sortBy === 'name') cmp = String(a.name).localeCompare(String(b.name))
          else if (sortBy === 'size') cmp = (a.size ?? 0) - (b.size ?? 0)
          else if (sortBy === 'time') cmp = (a.mtimeMs ?? 0) - (b.mtimeMs ?? 0)
          else if (sortBy === 'type') cmp = String(fileKindLabel(a, tt)).localeCompare(String(fileKindLabel(b, tt)))
          return sortAsc ? cmp : -cmp
        })
        return list
      }, [entries, keyword, dirsOnly, sortBy, sortAsc])
      const files = useFileTools({ hostId, scope, path, mutating, enqueue, canUpload:canUpload && !editor,
        loading, setError, setNotice, active:props.active !== false, display:displayError, load, sorted })
      const crumbs = path.split('/').filter(Boolean)
      const go = index => void load(nav.paths[index],500,index)

      // 未连接时内联区块整体不渲染（HostsPanel 只在已连接时挂载它）
      if (hostId === undefined) return null

      return h('div', { className: 'dsh-fs-section' },
        h('div', { className: 'dsh-fs-section-head' },
          h('div', { style: { minWidth: 0 } },
            h('h3', { className: 'dsh-fs-section-title' }, text(tt, 'fsTitle', '远程文件')),
            h('p', { className: 'dsh-fs-section-sub' },
              h('span', null, hostName),
              h('span', { className: 'dsh-fs-address' },
                h('span', null, `${hostUser}@${hostAddr}`), props.addressToggle)),
          ),
          h('div', { className: 'dsh-ssh-actions dsh-fs-header-actions' },
            h('button', {
              type: 'button', className: 'dsh-ssh-btn', disabled: loading,
              onClick: () => void load(path),
            }, loading ? text(tt, 'fsLoading', '加载中…') : text(tt, 'fsRefresh', '刷新')),
            h('button', { type: 'button', className: 'dsh-ssh-btn', 'aria-pressed': paused,
              onClick: togglePause }, text(tt, paused ? 'queueResume' : 'queuePause', zh[paused ? 'queueResume' : 'queuePause'])),
          ),
        ),
        h('details', {className:'dsh-ssh-utilities'},
          h('summary',null,ui('传输设置','Transfers')+(limitKiB?' · '+limitKiB+' KiB/s':'')),
          h('label',null,ui('单任务限速','Per transfer'),h('select',{value:limitKiB,
            'aria-label':ui('单任务限速','Per transfer'),
            onChange:e=>setLimit(Number(e.target.value))},
            ...[0,512,1024,2048].map(n=>h('option',{key:n,value:n},n?n+' KiB/s':ui('不限速','Unlimited'))))),
          h('small',null,ui('分块下载从下一块起调速，上传从下一任务生效。已开始的上传和整包下载会完成。','Applies to the next part or next upload. Active uploads and whole downloads finish before pausing.'))),
        queueReport && h('div',{role:'status',className:'dsh-ssh-note'},queueReport,actionButton('×',()=>setQueueReport(''))),
        error !== '' ? h('div', { className: 'dsh-ssh-banner', role: 'alert' },
          errorDetails(displayError(error)),
          h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', 'aria-label': '关闭错误提示', onClick: () => setError('') }, '×'),
        ) : null,
        notice !== '' ? h('div', { className: 'dsh-ssh-ok', role: 'status' }, displayError(notice)) : null,
        h('div', { className: 'dsh-fs-pathbar' },
          h('button', {
            type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: parent === null || loading,
            title: text(tt, 'fsUp', '上一级'), onClick: goUp,
          }, '↑'),
          actionButton('‹', () => go(nav.index-1), loading || nav.index < 1, {title:ui('后退','Back')}),
          actionButton('›', () => go(nav.index+1), loading || nav.index >= nav.paths.length-1, {title:ui('前进','Forward')}),
          h('div', { className:'dsh-crumbs' }, actionButton('/', () => load('/'), loading),
            ...crumbs.map((part,i) => actionButton(displayError(part) + '/', () => load('/' + crumbs.slice(0,i+1).join('/')), loading, {key:i}))),
        ),
        h('div', { className: 'dsh-ssh-field dsh-fs-directory-actions' },
          props.onProject ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: props.projectBusy || loading || !loadedPath || loadedPath !== path,
            title: text(tt, 'newTerminalHint', zh.newTerminalHint), onClick: () => void props.onProject(loadedPath),
          }, text(tt, 'projectChat', zh.projectChat)) : null,
          favorites.length ? h('select', {
            'aria-label': text(tt, 'favoriteDirs', '目录收藏'), value: '', disabled: loading,
            onChange: event => { if (event.target.value) void load(event.target.value) },
          }, h('option', { value: '' }, text(tt, 'favoriteDirs', '目录收藏')),
          ...favorites.map(dir => h('option', { key: dir.path, value: dir.path }, displayError(dir.label || dir.path)))) : null,
          h('div', { className: 'dsh-ssh-actions' },
            h('button', {
              type: 'button', className: 'dsh-ssh-btn', disabled: loading || loadedPath !== path || (favorites.length >= 100 && !favorites.some(dir => dir.path === path)),
              onClick: () => {
                const next = favorites.some(dir => dir.path === path) ? favorites.filter(dir => dir.path !== path) : [...favorites, { path, label: '' }].slice(0, 100)
                updateFavorites(next)
              },
            }, h(PanelIcon,{name:'pin'}), favorites.some(dir => dir.path === path) ? text(tt, 'removeFavoriteDir', '取消收藏') : text(tt, 'addFavoriteDir', '收藏当前目录')),
          ),
        ),
        favorites.length ? h('button', { type: 'button', className: 'dsh-ssh-btn',
          'aria-expanded': manageFavorites, onClick: () => setManageFavorites(!manageFavorites),
        }, text(tt, 'favoriteManage', zh.favoriteManage)) : null,
        manageFavorites ? favorites.map(dir => h('div', { className: 'dsh-ssh-field', key: dir.path },
          h('code', { className: 'dsh-fs-path', title: displayError(dir.path) }, displayError(dir.path)),
          h('input', { ...privateInput(dir.label), maxLength: 60, placeholder: text(tt, 'favoriteName', zh.favoriteName),
            'aria-label': text(tt, 'favoriteName', zh.favoriteName),
            onChange: event => updateFavorites(favorites.map(item => item.path === dir.path ? { ...item, label: event.target.value } : item)),
          }),
          h('button', { type: 'button', className: 'dsh-ssh-btn',
            onClick: () => updateFavorites(favorites.filter(item => item.path !== dir.path)),
          }, text(tt, 'removeFavoriteDir', zh.removeFavoriteDir)),
        )) : null,
        canUpload ? h('div', {
          className: 'dsh-ssh-field',
          onDragOver: event => { if (event.dataTransfer.types.includes('Files')) event.preventDefault() },
          onDrop: event => { event.preventDefault(); selectUpload(event.dataTransfer.files) },
        },
          h('input', { ref: fileInput, type: 'file', multiple: true, style: { display: 'none' }, onChange: event => {
            selectUpload(event.target.files)
            event.target.value = ''
          } }),
          h('input', { ref: folderInput, type: 'file', webkitdirectory: '', multiple: true, hidden: true, onChange: event => {
            selectUpload(event.target.files, true)
            event.target.value = ''
          } }),
          h('div', { className: 'dsh-fs-upload-actions' },
            h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: loading || selectedUpload !== null || uploadProgress !== null || uncertainUpload !== null,
              onClick: () => folderInput.current?.click() }, h(PanelIcon,{name:'up'}), text(tt, 'uploadPickFolder', zh.uploadPickFolder)),
            h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: loading || selectedUpload !== null || uploadProgress !== null || uncertainUpload !== null,
              onClick: () => fileInput.current?.click() }, h(PanelIcon,{name:'up'}), text(tt, 'uploadPick', '选择或拖入文件')),
            selectedUpload !== null && uploadProgress === null && uncertainUpload === null ? h('button', {
              type: 'button', className: 'dsh-ssh-btn', disabled: selectedUpload.checking || selectedUpload.name === '' || (paused && selectedUpload.remote !== null),
              onClick: () => selectedUpload.remote === null ? void checkUpload(selectedUpload) : void upload(),
            }, selectedUpload.checking ? text(tt, 'uploadChecking', '正在检查目标…') : selectedUpload.remote === null
              ? text(tt, 'uploadCheck', '检查目标') : selectedUpload.remote.exists === true
                ? text(tt, 'uploadReplace', '确认覆盖') : text(tt, 'uploadStart', '上传')) : null,
            selectedUpload?.remote?.exists && uploadProgress === null && uncertainUpload === null &&
              actionButton(ui('保留两份','Keep both'), () => {
                const name=selectedUpload.name
                const dot=name.lastIndexOf('.')
                const stem=dot>0?name.slice(0,dot):name
                const suffix=dot>0?name.slice(dot):''
                const next=stem.replace(/(?: \((\d+)\))?$/,(_,n)=>' ('+(n?Number(n)+1:1)+')')+suffix
                autoUpload.current=false
                void checkUpload({...selectedUpload,name:next})
              }),
            queuedUploads.length > 0 && selectedUpload?.remote?.exists === false && uploadProgress === null && uncertainUpload === null
              ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: paused, onClick: () => { autoUpload.current = true; void upload() } },
                text(tt, 'uploadBatchStart', zh.uploadBatchStart)) : null,
            selectedUpload !== null && uploadProgress === null && uncertainUpload === null ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
              onClick: () => { autoUpload.current = false; uploadCheckSeq.current++; nextUpload() } }, text(tt, 'cancel', '取消')) : null,
          ),
          selectedUpload || queuedUploads.length || finishedUploads.length ? h('details', { className: 'dsh-fs-transfer', open: true },
            h('summary', null, text(tt, 'uploadQueue', zh.uploadQueue)),
            h('div', { className: 'dsh-ssh-actions' },
              finishedUploads.filter(row => row.file).length > 1 ? h('button', { type: 'button', className: 'dsh-ssh-btn',
                disabled: selectedUpload !== null || uncertainUpload !== null,
                onClick: () => retryUploads(finishedUploads.filter(row => row.file), true),
              }, text(tt, 'queueRetryAll', zh.queueRetryAll)) : null,
              finishedUploads.some(row => row.result === 'Ok') ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                onClick: () => setFinishedUploads(rows => rows.filter(row => row.result !== 'Ok')),
              }, text(tt, 'queueClearDone', zh.queueClearDone)) : null),
            h('ul', null,
              ...finishedUploads.map(row => h('li', { key: row.id },
                h('span', { className: 'dsh-fs-transfer-name' }, displayError(row.name)),
                h('span', { className: 'dsh-fs-transfer-status', 'data-result': row.result }, text(tt, 'activity' + row.result, zh['activity' + row.result])),
                row.file ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: selectedUpload !== null || uncertainUpload !== null,
                  onClick: () => retryUploads([row]) }, text(tt, 'transferRetry', zh.transferRetry)) : null,
                row.file ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                  onClick: () => setFinishedUploads(rows => rows.filter(item => item.id !== row.id)) }, text(tt, 'transferRemove', zh.transferRemove)) : null,
              )),
              ...queuedUploads.map(row => h('li', { key: row.id },
                h('span', { className: 'dsh-fs-transfer-name' }, displayError(row.name)),
                h('span', { className: 'dsh-fs-transfer-status' }, text(tt, 'uploadWaiting', zh.uploadWaiting)))),
            ),
          ) : null,
          selectedUpload !== null ? h('p', { className: 'dsh-ssh-note', style: { overflowWrap: 'anywhere' } },
            `${text(tt, 'uploadTarget', '远端目标')} ${displayError(selectedUpload.directory.replace(/\/$/u, '') + '/' + selectedUpload.name)}`) : null,
          selectedUpload !== null && uploadProgress === null && uncertainUpload === null ? h('label', { className: 'dsh-ssh-note' },
            text(tt, 'uploadName', '远端文件名（可改名）'), h('input', { type: 'text', ...privateInput(selectedUpload.name), maxLength: 255,
              onChange: event => { uploadCheckSeq.current++; setSelectedUpload({ ...selectedUpload, name: event.target.value, remote: null, checking: false }) },
            })) : null,
          selectedUpload?.remote?.exists && uploadProgress === null ? h('p', { className: 'dsh-ssh-note', role: 'status' },
            text(tt, 'uploadConflict', '目标已有同名文件。请确认是否覆盖。'),
            Number.isFinite(selectedUpload.remote.size) ? ` · ${formatBytes(selectedUpload.remote.size)}` : '') : null,
          uploadProgress !== null ? h('div', { className: 'dsh-fs-upload-progress dsh-ssh-note' },
            uploadProgress < 100 && rate,h('progress', { max: 100, value: uploadProgress < 100 ? uploadProgress : undefined, 'aria-label': text(tt, 'uploadSending', zh.uploadSending) }),
            h('span', { role: 'status' }, uploadProgress < 100
              ? `${text(tt, 'uploadSending', zh.uploadSending)} ${uploadProgress}%`
              : text(tt, 'uploadRemote', zh.uploadRemote)+ui(' · 中断后自动尝试续传一次',' · One automatic resume attempt'))) : null,
          uncertainUpload !== null ? h('div', { className: 'dsh-ssh-banner', role: 'alert' },
            h('span', null, `${text(tt, 'uploadInterrupted', '上传结果待确认。请核对目标文件。')} ${displayError(uncertainUpload.name)}`),
            h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: verifyingUpload,
              onClick: () => verifyUpload(false) }, text(tt, 'uploadRefreshTarget', '核对目标文件')),
            uncertainUpload.digest ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: verifyingUpload,
              onClick: () => verifyUpload(true) }, text(tt, 'uploadCheckContents', zh.uploadCheckContents)) : null,
            h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: verifyingUpload,
              onClick: () => finishUploadCheck() }, text(tt, 'uploadDismiss', zh.uploadDismiss)),
          ) : null,
        ) : null,
        downloads.length ? h('details', { className: 'dsh-fs-transfer', open: true },
          h('summary', null, text(tt, 'downloadQueue', zh.downloadQueue)),
          downloads.filter(row => row.result === 'Failed').length > 1 || downloads.some(row => row.result === 'Ok') ? h('div', { className: 'dsh-ssh-actions' },
            downloads.filter(row => row.result === 'Failed').length > 1 ? h('button', { type: 'button', className: 'dsh-ssh-btn',
              onClick: () => setDownloads(rows => [...rows.filter(row => row.result !== 'Failed'),
                ...rows.filter(row => row.result === 'Failed').map(row => ({ ...row, result: 'Waiting' }))]),
            }, text(tt, 'queueRetryAll', zh.queueRetryAll)) : null,
            downloads.some(row => row.result === 'Ok') ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
              onClick: () => setDownloads(rows => rows.filter(row => row.result !== 'Ok')),
            }, text(tt, 'queueClearDone', zh.queueClearDone)) : null) : null,
          h('ul', null, ...downloads.map(row => {
            const key = row.result === 'Running' ? 'downloadRunning' : row.result === 'Waiting' ? 'uploadWaiting' : 'activity' + row.result
            return h('li', { key: row.id },
              h('span', { className: 'dsh-fs-transfer-name' }, displayError(row.name)),
              h('span', { className: 'dsh-fs-transfer-status', 'data-result': row.result }, row.rate&&row.result==='Running'?row.rate:text(tt, key, zh[key])),
              row.result === 'Failed' ? h('button', { type: 'button', className: 'dsh-ssh-btn',
                onClick: () => setDownloads(rows => [...rows.filter(item => item.id !== row.id), { ...row, result: 'Waiting' }]) },
              text(tt, 'transferRetry', zh.transferRetry)) : null,
              row.result === 'Waiting' || row.result === 'Failed' ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                onClick: () => {void discardPartial(row.partial);setDownloads(rows => rows.filter(item => item.id !== row.id))} }, text(tt, 'transferRemove', zh.transferRemove)) : null,
            )
          })),
        ) : null,
        h('div', { className: 'dsh-fs-toolbar' },
          h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: loading || loadedPath !== path || path === '/',
            onClick: () => download({ name: path.split('/').at(-1) + '.tar' }, path, true) }, h(PanelIcon,{name:'down'}), text(tt, 'folderQueue', zh.folderQueue)),

          h('input', {
            className: 'dsh-fs-filter', value: filter, spellCheck: false,
            placeholder: text(tt, 'fsFilter', '筛选文件名…'),
            onChange: (e) => setFilter(e.target.value),
          }),
          h('label', { className: 'dsh-fs-toggle-filter dsh-ssh-note' },
            h('input', { type: 'checkbox', checked: dirsOnly, onChange: e => setDirsOnly(e.target.checked) }),
            text(tt, 'fsDirsOnly', zh.fsDirsOnly)),
          h('select', {
            className: 'dsh-fs-sort', value: sortBy,
            onChange: (e) => setSortBy(e.target.value),
          },
            h('option', { value: 'name' }, text(tt, 'fsSortName', '按名称')),
            h('option', { value: 'size' }, text(tt, 'fsSortSize', '按大小')),
            h('option', { value: 'time' }, text(tt, 'fsSortTime', '按时间')),
            h('option', { value: 'type' }, text(tt, 'fsSortType', '按类型')),
          ),
          h('button', {
            type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
            title: sortAsc ? text(tt, 'fsAsc', '升序') : text(tt, 'fsDesc', '降序'),
            onClick: () => setSortAsc((v) => !v),
          }, sortAsc ? '↑' : '↓'),
        ),
        h('div',{className:'dsh-panes'},files.desk,
        files.controls,
        h('div', { className: 'dsh-fs-table', ref:files.table, onScroll:e=>files.observe(e.currentTarget), key: path, tabIndex: 0, role: 'region', 'aria-label': text(tt, 'fsTitle', '远程文件') },
          h('div', { className: 'dsh-fs-row dsh-fs-row-head' },
            h('span', null, text(tt, 'fsColName', '名称')),
            h('span', null, text(tt, 'fsColSize', '大小')),
            h('span', null, text(tt, 'fsColTime', '修改时间')),
            h('span', null, text(tt, 'fsColType', '类型')),
          ),
          loading
            ? h('div', { className: 'dsh-fs-loading' }, text(tt, 'fsLoading', '加载中…'))
            : sorted.length === 0
              ? h('div', { className: 'dsh-fs-loading' }, filter.trim() || dirsOnly ? text(tt, 'noFileMatches', zh.noFileMatches) : text(tt, 'fsEmptyDir', '目录为空'))
              : [files.spacer(files.first), ...sorted.slice(files.first,files.first+13).map((entry) => h('div', {
                onContextMenu:e=>{ e.preventDefault(); files.toggleMenu(entry) },
                'data-selected':files.selected(entry),
                className: 'dsh-fs-row' + (entry.type === 'dir' ? ' is-dir' : ''),
                key: entry.name,
              },
                h('span', { className: 'dsh-fs-name', title: displayError(entry.name) },
                  files.checkbox(entry),
                  h('span', {
                    className: 'dsh-fs-icon',
                    onClick: entry.type === 'dir' ? () => openEntry(entry) : undefined,
                    role: entry.type === 'dir' ? 'button' : undefined,
                    tabIndex: entry.type === 'dir' ? 0 : undefined,
                    // 键盘可达：Enter / Space 进入目录（与 onClick 等效）
                    onKeyDown: entry.type === 'dir'
                      ? (event) => {
                        if (event.key === 'Enter' || event.key === ' ') {
                          event.preventDefault()
                          openEntry(entry)
                        }
                      }
                      : undefined,
                    'aria-label': entry.type === 'dir' ? `${displayError(entry.name)}（进入目录）` : undefined,
                  }, h(PanelIcon,{name:entry.type==='dir'?'folder':entry.type==='link'?'link':'file'})),
                  h('span', {
                    className: 'dsh-fs-label' + (entry.type === 'dir' ? '' : ' is-file'),
                    onClick: () => (entry.type === 'dir' ? openEntry(entry) : void openPreview(entry)),
                    role: 'button',
                    tabIndex: 0,
                    onKeyDown: (e) => {
                      if (e.key !== 'Enter' && e.key !== ' ') return
                      e.preventDefault()
                      if (entry.type === 'dir') openEntry(entry)
                      else void openPreview(entry)
                    },
                  }, displayError(entry.name)),
                  actionButton('⋯', () => files.toggleMenu(entry),files.busy,{className:'dsh-fs-dl',title:ui('更多操作','More'),'aria-label':ui('更多操作 · ','More · ')+displayError(entry.name)}),
                  entry.type === 'dir'
                    ? null
                    : h('button', {
                      type: 'button', className: 'dsh-fs-dl',
                      title: text(tt, 'fsDownload', '下载'),
                      onClick: () => void download(entry),
                    }, '↓'),
                ),
                h('span', { className: 'dsh-fs-size' }, entry.type === 'dir' ? '—' : humanSize(entry.size)),
                h('span', { className: 'dsh-fs-time' }, formatTime(entry.mtimeMs)),
                h('span', { className: 'dsh-fs-type' }, fileKindLabel(entry, tt)),
              )), files.spacer(sorted.length-files.first-13)],
        )),
        hasMore ? h('div', { className: 'dsh-ssh-note' },
          text(tt, listLimit < 5000 ? 'listPartial' : 'listLimit', listLimit < 5000 ? zh.listPartial : zh.listLimit),
          listLimit < 5000 ? h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: loading,
            onClick: () => void load(path, listLimit + 500) }, text(tt, 'loadMore', zh.loadMore)) : null,
        ) : null,
        h('div', { className: 'dsh-ssh-note' },
          // 条目数插进翻译后的文案：text() 命中字典后兜底不会生效，
          // 所以条目数必须在这里手动拼进结果。
          text(tt, 'fsFoot', zh.fsFoot).replace('{count}', String(sorted.length)).replace('256 MiB',maxDownload/MiB+' MiB')
            + (text(tt, 'fsFoot', '').includes('{count}') ? '' : ` · ${sorted.length} 项`)),
        previewFile !== null
          ? h('div', { className: 'dsh-fs-preview' },
            h('div', { className: 'dsh-fs-preview-head' },
              h('span', { className: 'dsh-fs-preview-name', title: displayError(previewFile.path) }, displayError(previewFile.name)),
              h('span', { className: 'dsh-fs-preview-meta' },
                previewFile.loading
                  ? text(tt, 'fsPreviewLoading', '读取中…')
                  : [
                    previewFile.kind === 'image'
                      ? text(tt, 'kindImage', '图片')
                      : previewFile.kind === 'binary'
                        ? text(tt, 'kindBinary', '二进制')
                        : text(tt, 'kindText', '文本'),
                    humanSize(previewFile.size),
                    previewFile.mode ?? '',
                  ].filter(Boolean).join(' · ')),
              h('button', {
                type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost', disabled: previewFile.loading,
                onClick: () => void download(previewFile, previewFile.path),
              }, text(tt, 'fsDownload', '下载')),
              canUpload && previewFile.digest ? h('button', { type: 'button', className: 'dsh-ssh-btn',
                'aria-expanded': editor !== null, disabled: editor?.busy === true,
                onClick: () => { if (canLeave()) setEditor(editor ? null : { value: previewFile.text, reviewed: false }) },
              }, text(tt, 'editRemoteText', zh.editRemoteText)) : null,
              previewFile.kind === 'text' ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                'aria-expanded': findPreview, onClick: () => setFindPreview(value => !value),
              }, text(tt, 'previewFind', zh.previewFind)) : null,
              h('button', {
                type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                // 关闭时同时作废在途请求：否则加载中关闭后，响应到达会把预览重新打开
                onClick: () => { if (!canLeave()) return; setEditor(null); previewSeq.current++; previewRequest.current?.abort(); setPreviewFile(null) },
              }, text(tt, 'fsPreviewClose', '关闭')),
            ),
            canUpload && previewFile.digest && !editor && draft() !== null && actionButton(ui('恢复草稿','Recover draft'), () => setEditor({ value:draft(), reviewed:false })),
            canUpload && previewFile.digest && !editor && versions.some(v=>v.path===previewFile.path) && h('details',null,
              h('summary',null,ui('历史版本 · 恢复到编辑器','Versions · restore to editor')),
              ...versions.filter(v=>v.path===previewFile.path).map(v=>actionButton(new Date(v.at).toLocaleString(),async()=>{
                const mine = previewSeq.current
                try {
                  const data = await api('fs-preview',{hostId,path:v.backup})
                  if (data.kind !== 'text' || data.truncated) throw Error(ui('无法恢复完整文本','Cannot restore full text'))
                  if (mine === previewSeq.current && canLeave()) setEditor({ value:data.text, reviewed:false })
                } catch(e) { setError(formatError(e)) }
              },false,{key:v.backup}))),
            editor && !revealAddress && displayError(editor.value)!==editor.value
              ? h('div',{className:'dsh-docker-note',role:'status'},
                ui('正文含有 IP，已隐藏编辑区。显示 IP 后可继续编辑，草稿会保留。','Editor hidden because the text contains IP addresses. Reveal IP to continue. Draft retained.'),
                props.addressToggle)
              : editor ? h('div', { className: 'dsh-ssh-field' },
              section(CodeField, { value: editor.value, rows: 8, maxLength: 262144, disabled: editor.busy,
                'aria-label': text(tt, 'editRemoteText', zh.editRemoteText),
                onChange: event => {
                  const value = event.target.value
                  setEditor({ value, reviewed:false })
                  try { if (value === previewFile.text) sessionStorage.removeItem(draftKey); else sessionStorage.setItem(draftKey,value) }
                  catch { setError(ui('草稿存储不可用，请先保存。','Draft storage unavailable. Save before leaving.')) }
                } }),
              h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: editor.busy || editor.value === previewFile.text,
                onClick: () => {
                  const rows = diffText(previewFile.text, editor.value)
                  if (!rows) { setError(text(tt, 'fileCompareComplex', zh.fileCompareComplex)); return }
                  setEditor({ ...editor, reviewed: true, rows })
                } }, text(tt, 'editRemoteReview', zh.editRemoteReview)),
              editor.reviewed ? h(React.Fragment, null,
                h('pre', { className: 'dsh-fs-preview-body', 'aria-label': text(tt, 'editRemoteReview', zh.editRemoteReview) },
                  editor.rows.map(([kind, line]) => kind + ' ' + displayError(line)).join('\n')),
                h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-primary', disabled: editor.busy,
                  onClick: () => void saveEdit() }, text(tt, 'editRemoteSave', zh.editRemoteSave))) : null) : null,
            previewFile.kind === 'text' && !previewFile.truncated && previewFile.size <= 262144
              ? h('details', { className: 'dsh-ssh-field' },
                h('summary', null, text(tt, 'fileCompare', zh.fileCompare)),
                h('div', { className: 'dsh-ssh-note' }, text(tt, 'fileCompareHint', zh.fileCompareHint)),
                h('input', { type: 'file', hidden: true, ref: compareInput, onChange: event => {
                  const file = event.target.files?.[0]
                  event.target.value = ''
                  if (file) void compare(async () => {
                    if (file.size > 262144) throw new Error(text(tt, 'fileCompareInvalid', zh.fileCompareInvalid))
                    let value
                    try { value = new TextDecoder('utf-8', { fatal: true }).decode(await file.arrayBuffer()) } catch {
                      throw new Error(text(tt, 'fileCompareInvalid', zh.fileCompareInvalid))
                    }
                    if (value.includes('\0')) throw new Error(text(tt, 'fileCompareInvalid', zh.fileCompareInvalid))
                    return { name: file.name, text: value }
                  })
                } }),
                h('div', { className: 'dsh-ssh-actions' },
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: comparison?.busy,
                    onClick: () => compareInput.current?.click(),
                  }, text(tt, 'fileCompareLocal', zh.fileCompareLocal)),
                  h('input', { ...privateInput(comparePath), maxLength: 4096, placeholder: '/etc/example.conf',
                    'aria-label': text(tt, 'fileComparePath', zh.fileComparePath), onChange: event => setComparePath(event.target.value),
                  }),
                  h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: comparison?.busy || !comparePath.trim().startsWith('/'),
                    onClick: () => void compare(async () => {
                      const result = await api('fs-preview', { hostId, path: comparePath.trim() })
                      if (result.kind !== 'text' || result.truncated || result.size > 262144) {
                        throw new Error(text(tt, 'fileCompareInvalid', zh.fileCompareInvalid))
                      }
                      return result
                    }),
                  }, text(tt, 'fileCompareRemote', zh.fileCompareRemote)),
                ),
                comparison?.busy ? h('p', { role: 'status' }, text(tt, 'fsPreviewLoading', '读取中…')) : null,
                comparison?.error ? h('p', { role: 'alert' }, displayError(comparison.error)) : null,
                comparison?.rows ? h('div', null,h(AssistantDraft,{title:ui('分析配置差异','Explain changes'),source:JSON.stringify(comparison.rows)}),
                  h('p', { className: 'dsh-ssh-note' }, displayError(`${previewFile.path} → ${comparison.name}`)),
                  comparison.rows.length ? h('pre', { className: 'dsh-fs-preview-body' },
                    ...comparison.rows.slice(0, 1000).map(([mark, line], index) => h('span', {
                      key: index, style: { display: 'block', background: mark === '+' ? 'rgba(32,155,100,.18)' : 'rgba(216,68,88,.19)' },
                    }, `${mark} ${displayError(line)}`)),
                  ) : h('p', null, text(tt, 'fileCompareIdentical', zh.fileCompareIdentical)),
                  comparison.rows.length > 1000 ? h('p', null, text(tt, 'fileComparePartial', zh.fileComparePartial)) : null,
                ) : null,
              ) : null,
            previewFile.truncated
              ? h('div', { className: 'dsh-fs-preview-note' }, text(tt, 'fsPreviewTruncated', '文件较大，仅显示前 1 MB'))
              : null,
            previewFile.loading
              ? h('div', { className: 'dsh-fs-preview-body' }, text(tt, 'fsPreviewLoading', '读取中…'))
              : previewFile.kind === 'image'
                ? section(ImageViewer, {key:previewFile.path,
                    src: `data:${previewFile.mime || 'application/octet-stream'};base64,${previewFile.base64 ?? ''}`,
                    alt: displayError(previewFile.name),
                  })
                : findPreview && previewFile.kind === 'text'
                  ? h(PreviewText, { value: displayError(previewFile.text ?? ''), t: key => text(tt, key, zh[key]) })
                  : h('pre', { className: 'dsh-fs-preview-body' },
                    displayError((previewFile.kind === 'binary' ? previewFile.hex : previewFile.text) ?? '')),
          )
          : null,
      )
    }
