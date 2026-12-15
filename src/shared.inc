    const ui = (cn, en) => apiLang === 'en' ? en : cn
    const PanelBoundary = React.Component && class extends React.Component {
      constructor(props) { super(props); this.state={failed:false} }
      static getDerivedStateFromError(){ return {failed:true} }
      render(){
        if(!this.state.failed)return this.props.children
        return h('div',{className:'dsh-docker-note',role:'alert'},
          ui('此区域暂时无法显示，其他功能仍可使用。','This section is unavailable. Other tools are still usable.'),
          actionButton(ui('重试此区域','Retry section'),()=>this.setState({failed:false})))
      }
    }
    function section(component,props){
      const child=h(component,props)
      return PanelBoundary?h(PanelBoundary,{key:component.name+':'+(props.key??'')},child):child
    }
    function actionButton(title, onClick, disabled = false, extra = {}) {
      return h('button', { type: 'button', className: 'dsh-ssh-btn', disabled, onClick, ...extra }, title)
    }
    function readSetting(key, fallback) {
      try { const data=JSON.parse(localStorage.getItem(key));return data!=null&&typeof data===typeof fallback&&Array.isArray(data)===Array.isArray(fallback)?data:fallback } catch { return fallback }
    }
    function useSetting(key, fallback) {
      const [value, set] = useState(() => readSetting(key, fallback))
      useEffect(() => {
        try { localStorage.setItem(key, JSON.stringify(value)) } catch { /* Memory only */ }
      }, [key, value])
      return [value, set]
    }
    function useDelayed(value, delay = 160) {
      const [stable, set] = useState(value)
      useEffect(() => {
        if (stable === value) return
        const timer = setTimeout(() => set(value), delay)
        return () => clearTimeout(timer)
      }, [value, stable, delay])
      return value ? stable : value
    }
    function useNoticeTimeout(value, clear) {
      useEffect(() => {
        if (!value) return
        const timer = setTimeout(() => clear(''), 5500)
        return () => clearTimeout(timer)
      }, [value])
    }
    function errorDetails(message) {
      return message.length < 72 ? h('span', null, message)
        : h('details', null, h('summary', null, message.slice(0, 58) + '…'), message)
    }
    const readQueue=[]
    let reads=0
    async function limitedRead(name,body,signal){
      if(reads>=4)await new Promise(resolve=>readQueue.push(resolve))
      else reads++
      try{
        if(signal.aborted)throw signal.reason
        return await api(name,body,signal)
      }finally{
        if(readQueue.length)readQueue.shift()()
        else reads--
      }
    }
    const subscribers=new Set()
    function useFeedback(error,notice){
      useEffect(()=>{
        if(error||notice)for(const listener of subscribers) listener({at:Date.now(),failed:!!error,text:maskIpText(error||notice).slice(0,512)})
      },[error,notice])
    }
    function Center({profiles,label,display,open,jobs}){
      const [messages,save]=useState([]),[tab,select]=useState('')
      const [storageInfo,reportStorage]=useState('')
      const [checking,check]=useState(false)
      const selfCheck=async()=>{
        if(checking)return
        check(true)
        reportStorage('')
        const state={}
        try{
          const data=await api('version',{})
          if(data.transfers?.part!==MiB)throw Error(ui('需要更新后端','Update the backend'))
          await openPartial(state)
          const block=new Uint8Array(MiB)
          block[0]=42
          block[MiB-1]=17
          await state.sink.write(block)
          await state.sink.close()
          state.sink=null
          const file=await state.file.getFile()
          const original=await crypto.subtle.digest('SHA-256',block)
          const actual=await crypto.subtle.digest('SHA-256',await file.arrayBuffer())
          if(file.size!==MiB||String(new Uint8Array(actual))!==String(new Uint8Array(original)))throw Error('SHA-256')
          reportStorage(ui('磁盘暂存与 SHA-256 校验通过 · 单文件 ','Staging and SHA-256 verified · file limit ')+data.transfers.download/MiB+' MiB')
        }catch(e){reportStorage(ui('传输检查失败 · ','Transfer check failed · ')+maskIpText(formatError(e)))}
        finally{await discardPartial(state);check(false)}
      }
      useEffect(()=>{
        const listener=message=>save(rows=>[message,...rows].slice(0,50))
        subscribers.add(listener)
        return ()=>subscribers.delete(listener)
      },[])
      const current=profiles.flatMap(p=>(jobs[p.id]||[]).map(row=>({...row,p})))
      const transfers=tab==='transfer'?profiles.flatMap(p=>readActivity(p.id).filter(r=>['Upload','Download'].includes(r.action)).map(r=>({...r,p}))).sort((a,b)=>b.time-a.time).slice(0,50):[]
      return h('div',{className:'dsh-ssh-field'},
        h('div',{className:'dsh-view-bar'},...['transfer','messages','store'].map((k,i)=>actionButton([ui('传输中心','Transfers')+(current.length?' · '+current.length:''),ui('通知','Inbox')+(messages.length?' · '+messages.length:''),ui('存储','Storage')][i],()=>select(tab===k?'':k),false,{key:k,'aria-pressed':k===tab}))),
        tab&&h('div',{className:'dsh-report-list'},
          tab==='messages'?(messages.length?messages.map((m,i)=>h('div',{key:i},new Date(m.at).toLocaleTimeString()+(m.failed?' ! ':' · ')+m.text)):ui('暂无通知','No messages')):
          tab==='transfer'?h('div',{className:'dsh-ssh-field'},
            ...current.map((r,i)=>actionButton(display(r.p.id,r.name)+' · '+label('activity'+r.action)+' · '+
              (r.status==='Waiting'?label('uploadWaiting'):r.status==='Running'?label('downloadRunning'):r.status),()=>open(r.p.id,'fsTitle'),false,{key:'job-'+i})),
            transfers.length?transfers.map((r,i)=>actionButton(display(r.p.id,r.p.name)+' · '+formatTime(r.time)+' · '+label('activity'+r.action)+' · '+label('activity'+r.result),()=>open(r.p.id,'fsTitle'),false,{key:i})):current.length?null:ui('暂无传输记录','No transfers')):
          h('div',null,ui('当前面板 · 最多 50 条通知，单台保留 48 份巡检和 63 天统计。','50 notices, 48 reports and 63 daily summaries per host.'),
            actionButton(ui('清除本次通知','Clear notices'),()=>save([])),
            actionButton(ui('释放目录缓存','Release directory cache'),()=>{
              clearListingCaches()
              reportStorage(ui('已释放目录、文件搜索和系统缓存','Directory, file search and system caches cleared'))
            }),
            actionButton(ui('检查传输环境','Check transfers'),selfCheck,checking),
            storageInfo&&h('small',{role:'status'},storageInfo))))
    }
    let listingEpoch = 0
    const listingListeners = new Set()
    class TimedCache extends Map {
      delete(key) {
        clearTimeout(this.get(key)?.timer)
        return super.delete(key)
      }
      clear() {
        for(const row of this.values()) clearTimeout(row.timer)
        super.clear()
      }
    }
    const dirCache = new TimedCache()
    const systemCache = new TimedCache()
    const searchListings = new TimedCache()
    function clearListingCaches() {
      listingEpoch++
      dirCache.clear()
      systemCache.clear()
      searchListings.clear()
      for (const refresh of listingListeners) refresh()
    }
    function cacheResult(cache,key,data,ttl,capacity){
      cache.delete(key)
      const timer=setTimeout(()=>{
        cache.delete(key)
        if(cache===searchListings)for(const refresh of listingListeners)refresh()
      },ttl)
      timer?.unref?.()
      cache.set(key,{at:Date.now(),data,timer})
      if(cache.size>capacity)cache.delete(cache.keys().next().value)
    }
    async function readSystem(hostId,binding,signal,force=false){
      const epoch=listingEpoch
      const cached=systemCache.get(binding)
      if(!force&&cached&&Date.now()-cached.at<60000)return cached.data
      const data=await sharedRead('workspace',{hostId,action:'system'},signal)
      if(!signal.aborted&&epoch===listingEpoch){
        cacheResult(systemCache,binding,data,60000,30)
      }
      return data
    }
    function HostPulse({hostId,binding,active,display}){
      const [samples,save]=useState([])
      const [system,show]=useState('')
      usePoll(active&&binding,samples.length?60000:5000,signal=>sharedRead('snapshot',{hostId,metricsOnly:true},signal),
        ({snapshot},ms)=>save(prev=>[metricRow(snapshot,prev[0],ms)]))
      usePoll(active&&binding,600000,signal=>readSystem(hostId,binding,signal),data=>{
        const lines=data.output.split('\n')
        show([lines[1]?.replace(/PRETTY_NAME=|"/g,''),lines[2]].filter(Boolean).join(' · '))
      })
      const row=samples[0]
      if(!active||!row)return null
      return h('div',{className:'dsh-ssh-field'},
        system&&h('small',null,display(system)),
        h('div',{className:'dsh-pills'},...['usage','memory','disk'].map((k,i)=>h('span',{key:k},['CPU','RAM',ui('磁盘','Disk')][i]+' '+(Number.isFinite(row[k])?Math.round(row[k])+'%':'—')))))
    }
    const inFlight = new Map()
    function sharedRead(name, body, signal) {
      const key = JSON.stringify([apiLang, name, body,listingEpoch])
      if (signal?.aborted) return Promise.reject(signal.reason)
      let job = inFlight.get(key)
      if (!job) {
        const ctrl = new AbortController()
        job = { ctrl, subscribers: 0 }
        job.promise = limitedRead(name, body, AbortSignal.any([ctrl.signal, AbortSignal.timeout(25000)]))
          .finally(() => { if (inFlight.get(key) === job) inFlight.delete(key) })
        inFlight.set(key, job)
      }
      job.subscribers++
      return new Promise((resolve, reject) => {
        const abort = () => reject(signal.reason)
        signal?.addEventListener('abort', abort, { once: true })
        job.promise.then(resolve, reject).finally(() => signal?.removeEventListener('abort', abort))
      }).finally(() => {
        if (--job.subscribers === 0 && inFlight.get(key) === job) {
          inFlight.delete(key)
          job.ctrl.abort()
        }
      })
    }
    function usePoll(key, interval, read, receive) {
      const [error, fail] = useState('')
      const [pending, wait] = useState(false)
      const callback = useRef(receive)
      callback.current = receive
      useEffect(() => {
        fail('')
        if (!key) { wait(false); return }
        const ctrl = new AbortController()
        let timer
        async function run() {
          wait(true)
          const started = Date.now()
          try {
            const result = await read(ctrl.signal)
            if (!ctrl.signal.aborted) {
              callback.current(result, Date.now() - started)
              fail('')
            }
          } catch (e) {
            if (!ctrl.signal.aborted) fail(formatError(e))
          } finally {
            if (!ctrl.signal.aborted) {
              wait(false)
              if (interval) timer = setTimeout(run, interval)
            }
          }
        }
        void run()
        return () => { ctrl.abort(); clearTimeout(timer) }
      }, [key, interval])
      return { error, pending }
    }
    function LiveLog({ hostId, path, id, close, display }) {
      const [paused, pause] = useState(false)
      const [follow, scroll] = useState(true)
      const [query, search] = useState('')
      const [selection,pick]=useState('')
      const [content, show] = useState('')
      const box = useRef(null)
      const poll = usePoll(!paused && (id || path), 4000, signal =>
        sharedRead('workspace', { hostId, action: id ? 'containerLog' : 'log', path, id }, signal),
      data => show(data.output))
      useEffect(() => {
        if (follow && box.current) box.current.scrollTop = box.current.scrollHeight
      }, [content, follow, query])
      const lines = display(content).split('\n').filter(line => line.toLowerCase().includes(query.toLowerCase()))
      return h('div', { className: 'dsh-ssh-field' },
        h('strong', null, ui('实时日志 · 最近 200 行 / 64 KiB', 'Live log · last 200 lines / 64 KiB')),
        h('div', { className: 'dsh-ssh-actions' },
          actionButton(paused ? ui('继续','Resume') : ui('暂停','Pause'), () => pause(!paused)),
          actionButton(ui('跟随滚动','Follow'), () => scroll(!follow), false, { 'aria-pressed': follow }),
          actionButton(ui('关闭','Close'), close)),
        h('input', { value: query, placeholder: ui('筛选日志','Filter log'), onChange: e => search(e.target.value) }),
        poll.error && errorDetails(display(poll.error)),
        h(AssistantDraft,{key:selection?'selected':'filtered',title:selection?ui('解释选中日志','Explain selection'):ui('解释筛选日志','Explain filtered log'),source:selection||lines.join('\n')}),
        selection&&actionButton(ui('取消选段','Clear selection'),()=>pick('')),
        h('pre', { className: 'dsh-live-log', ref: box,onMouseUp:()=>{const s=window.getSelection?.();if(s&&box.current?.contains(s.anchorNode)&&box.current?.contains(s.focusNode)){pick(s.toString().slice(0,12000));if(!s.isCollapsed)pause(true)}} }, lines.map((line, i) => {
          const index = line.toLowerCase().indexOf(query.toLowerCase())
          return h('div', { key: i }, line.slice(0, index), query && h('mark', null, line.slice(index, index + query.length)), line.slice(index + query.length))
        })))
    }
