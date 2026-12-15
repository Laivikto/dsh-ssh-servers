    // The operator may stop the remainder, never interrupt a write whose result is unknown.
    function useBatch({hostId,path,load,mutating,canUpload,loading,setError,setNotice,display,onSuccess,onDone}) {
      const current=useRef(null)
      const [status,report]=useState(null)
      const [issues,setIssues]=useState([])
      const [busy,lock]=useState(false)
      useEffect(()=>()=>{if(current.current)current.current.stop=true},[])
      useEffect(()=>{setIssues([]);report(null)},[path])
      const run=async (items,retry=false)=>{
        if (!items.length||mutating.current||busy||!canUpload||loading)return
        const batch={stop:false}
        current.current=batch
        mutating.current=true
        lock(true)
        setError('')
        setNotice('')
        const failed=[]
        const prior=retry?issues.filter(issue=>!items.includes(issue.item)):[]
        setIssues(prior)
        let done=0
        try {
          for(const item of items){
            if(batch.stop)break
            report({done,total:items.length,name:item.name})
            try {
              const {action,path:source,destination}=item
              const result=await api('workspace',{hostId,action,path:source,destination,confirm:true},AbortSignal.timeout(25000))
              clearListingCaches()
              onSuccess(item,result)
            }catch(e){failed.push({item,error:formatError(e)})}
            done++
          }
        }finally{
          current.current=null
          mutating.current=false
          onDone()
          try{await load(path)}finally{lock(false);report(null)}
        }
        setIssues([...prior,...failed])
        const summary=ui('完成 ','Completed ')+(done-failed.length)+'/'+items.length+
          (done<items.length?ui(' · 未执行 ',' · not started ')+(items.length-done):'')
        if(failed.length)setError(summary+'\n'+failed.map(i=>i.item.name+' · '+i.error).join('\n'))
        else setNotice(summary)
      }
      const controls=h('div',{className:'dsh-ssh-field',hidden:!status&&!issues.length},
        status&&h('div',{role:'status'},display(status.name)+' · '+status.done+'/'+status.total,
          h('progress',{value:status.done,max:status.total}),
          actionButton(status.stopping?ui('正在停止','Stopping'):ui('完成当前项后停止','Stop after current item'),()=>{
            if(current.current)current.current.stop=true
            report(s=>s&&{...s,stopping:true})
          },!!status.stopping)),
        ...issues.map(({item,error},i)=>h('div',{key:i,className:'dsh-ssh-field'},
          h('small',null,display(item.name+' · '+error)),
          actionButton(ui('重试此项','Retry item'),()=>{
            const detail=item.path+(item.destination?' → '+item.destination:'')
            if(window.confirm(ui('请先核对上次结果。确认重试 ','Check the previous result. Retry ')+item.action+' '+display(detail)+'?'))void run([item],true)
          },busy||loading||!canUpload))),
        issues.length>0&&actionButton(ui('清除失败明细','Dismiss failed items'),()=>setIssues([]),busy))
      return {busy,run,controls}
    }
    function useFileTools({ hostId, scope, path, load, mutating, enqueue, canUpload, loading, setError, setNotice, active, display, sorted }) {
      const [checked, check] = useState([])
      const [menu, open] = useState(null)
      const [task, choose] = useState(null)
      const [target, change] = useState('')
      const [log, follow] = useState('')
      const [usage, analyze] = useState(0)
      const [report, show] = useState('')
      const [trash, remember] = useSetting('dsh.trash:' + scope, [])
      const [start, scroll] = useState(0)
      const table = useRef(null)
      const full = name => (path === '/' ? '' : path) + '/' + name
      const clear = () => { check([]); open(null); choose(null) }
      useEffect(() => {
        clear()
        scroll(0)
        if (table.current) table.current.scrollTop = 0
      }, [sorted])
      useEffect(() => { follow(''); analyze(0); show('') }, [path])
      const scan = usePoll(active && usage && path + ':' + usage, 0,
        signal => sharedRead('workspace', { hostId, path, action:'usage' }, signal), data => show(data.output))
      const queue = rows => {
        enqueue(rows.map(entry=>({entry:entry.type==='dir'?{name:entry.name+'.tar'}:entry,path:full(entry.name),folder:entry.type==='dir'})))
        clear()
      }
      const begin = (action, rows) => {
        open(null)
        choose({ action, rows })
        change(action === 'rename' ? rows[0].name : path)
      }
      const batch=useBatch({hostId,path,load,mutating,canUpload,loading,setError,setNotice,display,onDone:clear,
        onSuccess:({action,path:source,restore},result)=>{
          if(action==='trash')remember(prev=>[{source:result.destination,original:source},...prev])
          if(restore)remember(prev=>prev.filter(item=>item.source!==source))
        }})
      const {busy}=batch
      const execute = () => {
        const {action,rows}=task
        return batch.run(rows.map(row=>({
          action:['trash','copy'].includes(action)?action:'move',name:row.name,restore:action==='restore',
          path:action==='restore'?row.source:full(row.name),
          destination:action==='restore'?row.original:action==='rename'?full(target):
            action==='trash'?undefined:target.replace(/\/+$/u,'')+'/'+row.name
        })))
      }
      const actions = rows => h('div', { className:'dsh-ssh-actions' },
        actionButton(ui('下载','Download'), () => queue(rows)),
        canUpload && actionButton(ui('复制到','Copy to'), () => begin('copy', rows)),
        canUpload && actionButton(ui('移动','Move'), () => begin('move', rows)),
        canUpload && actionButton(ui('移入回收区','Trash'), () => begin('trash', rows)))
      const context = entry => h('div', { className:'dsh-ssh-actions' },
        h('strong', {className:'dsh-menu-name'}, display(entry.name)),
        actionButton(ui('复制路径','Copy path'), async () => {
          if (await copyToClipboard(full(entry.name))) setNotice(ui('路径已复制','Path copied'))
          else setError(ui('复制失败','Copy failed'))
          open(null)
        }),
        entry.type === 'file' && actionButton(ui('实时日志','Live log'), () => { follow(full(entry.name)); open(null) }),
        canUpload && actionButton(ui('重命名','Rename'), () => begin('rename',[entry])),
        actions([entry]), actionButton('×', clear,false,{'aria-label':ui('关闭菜单','Close menu')}))
      const valid = task?.action === 'rename' ? target.trim() && !['.','..',task.rows[0].name].includes(target) && !target.includes('/')
        : !['move','copy'].includes(task?.action) || (target.startsWith('/') && target !== path)
      useEffect(() => {
        if (menu || task || log) table.current?.previousElementSibling?.scrollIntoView?.({block:'nearest'})
      },[menu,task,log])
      const controls = h('div', { className:'dsh-ssh-field dsh-file-tools' },
        h('div', { className:'dsh-ssh-actions' },
          actionButton(report ? ui('收起占用','Hide usage') : ui('目录占用','Disk usage'), () => {
            if (report) { show(''); analyze(0) } else analyze(usage + 1)
          }, scan.pending || loading),
          canUpload && trash.length > 0 && h('details',null,h('summary',null,ui('回收区','Trash') + ' · ' + trash.length),
            ...trash.map(row => actionButton(display(row.original) + ' ↶', () => begin('restore',[{...row,name:row.original}]),busy,{key:row.source}))),
          checked.length > 0 && actionButton(ui('取消选择 ','Clear ') + checked.length,clear,busy)),
        batch.controls,
        scan.pending && ui('正在统计…','Scanning…'), scan.error && errorDetails(display(scan.error)),
        report && h('div',{className:'dsh-report-list'},...report.trim().split('\n').map((line,i) => {
          const [size, ...parts] = line.split('\t')
          return h('div',{key:i},h('progress',{value:Number(size),max:Number(report.split('\t')[0])||1}),humanSize(Number(size)*1024) + ' · ' + display(parts.join('\t')))
        })),
        active && log && h(LiveLog,{key:log,hostId,path:log,display,close:()=>follow('')}),
        task ? h('div',{ className:'dsh-ssh-field', role:'group' },
          h('strong',null,({copy:ui('复制到目录 · 跳过同名项','Copy to folder · skip existing'),trash:ui('移入回收区，可恢复','Move to trash'),move:ui('移动到目录','Move to directory'),
            restore:ui('还原到原位置','Restore'),rename:ui('重命名','Rename')})[task.action]),
          h('small',null,display(task.rows.map(row=>row.name).join(' · '))),
          ['move','rename','copy'].includes(task.action) && h('input',{ value:display(target),readOnly:display(target)!==target,disabled:busy,onChange:e=>change(e.target.value) }),
          h('div',{className:'dsh-ssh-actions'},actionButton(ui('取消','Cancel'),clear,busy),
            actionButton(busy ? '…' : ui('确认','Confirm'),execute,busy || !valid || loading)))
          : menu ? context(menu) : checked.length > 0 && actions(checked))
      const first = Math.max(0, Math.min(start - 3, sorted.length - 13))
      const spacer = n => n > 0 ? h('div',{style:{blockSize:'calc(' + n + ' * var(--file-row))'},'aria-hidden':true}) : null
      const observe = el => {
        if (!el) return
        const height = parseFloat(getComputedStyle(el).getPropertyValue('--file-row'))
        if (height) scroll(Math.floor(el.scrollTop / height))
      }
      useEffect(() => {
        if (!table.current || typeof ResizeObserver === 'undefined') return
        const observer = new ResizeObserver(() => observe(table.current))
        observer.observe(table.current)
        return () => observer.disconnect()
      }, [path])
      const toggleMenu = entry => {
        if (busy) return
        choose(null)
        open(menu === entry ? null : entry)

      }
      return { desk:section(FileDesk,{hostId,path,scope,load,canUpload,active,mutating,loading,display,setNotice,setError,menu,clear,checked,trash,remember}), controls, busy, table, observe, first, spacer, toggleMenu,
        selected: entry => checked.includes(entry) || entry === menu,
        checkbox: entry => h('input',{ type:'checkbox', checked:checked.includes(entry),
          'aria-label':ui('选择 ','Select ') + display(entry.name),
          disabled:busy || (checked.length >= 20 && !checked.includes(entry)),
          onChange:e=>{ open(null); choose(null); check(e.target.checked ? [...checked,entry] : checked.filter(row=>row!==entry)) } }) }
    }
