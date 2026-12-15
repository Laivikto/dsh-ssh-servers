    function dockerHint(message) {
      if (/\bdocker:\s*(?:command )?not found\b|docker：未找到命令/i.test(message))
        return ui('当前 SSH 环境找不到 Docker 命令。请检查是否已安装，或确认命令路径。', 'Docker was not found in this SSH environment. Check the installation and PATH.')
      if (/docker.*permission denied|permission denied.*docker/i.test(message))
        return ui('当前用户没有访问 Docker 的权限。', 'This user cannot access Docker.')
      if (/cannot connect to the docker daemon|docker\.sock.*(?:connection refused|no such file)/i.test(message))
        return ui('无法连接 Docker 服务。请检查服务是否运行及连接地址。', 'Cannot reach Docker. Check the daemon and endpoint.')
      return ui('无法获取容器列表，请检查连接后重试。', 'Could not load containers. Check the connection and retry.')
    }

    function metricRow(snapshot, last, latency) {
      const dt = (snapshot.capturedAt - last?.at) / 1000
      const total = snapshot.cpu?.[0] - last?.cpu?.[0]
      const idle = snapshot.cpu?.[1] - last?.cpu?.[1]
      const rate = i => dt > 0 && snapshot.net?.[i] >= last?.net?.[i] ? (snapshot.net[i] - last.net[i]) / dt : null
      return { at: snapshot.capturedAt, cpu: snapshot.cpu, net: snapshot.net, latency,
        usage: total > 0 && idle >= 0 && idle <= total ? 100 * (1 - idle / total) : null,
        memory: 100 * (1 - snapshot.memoryAvailableKiB / snapshot.memoryTotalKiB),
        disk: snapshot.diskUsedPercent, rx: rate(0), tx: rate(1) }
    }
    function Meter({ rows, field, title, unit }) {
      const values = rows.map(row => row[field]).filter(Number.isFinite)
      const peak = unit === '%' ? 100 : Math.max(1, ...values)
      const value = rows.at(-1)?.[field]
      return h('div', { className: 'dsh-meter' }, h('span', null, title),
        h('strong', null, Number.isFinite(value) ? unit === 'B' ? humanSize(Math.round(value)) + '/s' : value.toFixed(unit === '%' ? 1 : 0) + unit : '—'),
        h('svg', { viewBox: '0 0 120 30', preserveAspectRatio: 'none', 'aria-hidden': true },
          h('polyline', { fill: 'none', stroke: 'currentColor', strokeWidth: 2,
            points: values.map((n, i) => (120 * i / Math.max(1, values.length - 1)) + ',' + (29 - n * 27 / peak)).join(' ') })))
    }
    function dayKey(at){
      const date=new Date(at)
      return [date.getFullYear(),String(date.getMonth()+1).padStart(2,'0'),String(date.getDate()).padStart(2,'0')].join('-')
    }
    function dailyStats(days,row,interval) {
      const key=dayKey(row.at)
      const prev=days[0]
      if(prev?.at>=row.at)return days
      const same=prev?.key===key
      const day=same?{...prev}:{key,rx:0,tx:0,count:0,usage:0,memory:0,disk:0,cpuCount:0}
      if(same&&row.net&&prev.net&&row.at-prev.at<=interval+30000&&row.net.every((n,i)=>n>=prev.net[i])){
        day.rx+=row.net[0]-prev.net[0];day.tx+=row.net[1]-prev.net[1]
      }
      day.at=row.at;day.net=row.net;day.count++
      for(const field of ['usage','memory','disk'])if(Number.isFinite(row[field]))day[field]+=row[field]
      if(Number.isFinite(row.usage))day.cpuCount++
      return [day,...days.slice(same?1:0,same?63:62)]
    }
    function Summary({days,rows}) {
      const today=dayKey(Date.now()),month=today.slice(0,7)
      const stats=d=>d?['usage','memory','disk'].map((k,i)=>['CPU','RAM',ui('磁盘','Disk')][i]+' '+((i?d.count:d.cpuCount)?(d[k]/(i?d.count:d.cpuCount)).toFixed(1)+'%':'—')).join(' · '):'—'
      const totals=prefix=>['rx','tx'].map((k,i)=>(i?' ↑ ':' ↓ ')+humanSize(days.filter(d=>d.key.startsWith(prefix)).reduce((n,d)=>n+d[k],0))).join('')
      const recent=rows.at(-1)
      const fields=['usage','memory','disk']
      const high=fields.filter(k=>rows.length>=3&&rows.slice(-3).every(r=>r[k]>=90))
      const score=recent&&fields.every(k=>Number.isFinite(recent[k]))?Math.max(0,100-fields.reduce((sum,k)=>sum+Math.max(0,Math.round(recent[k]-70)),0)):null
      const lines=[ui('今日','Today')+totals(today),ui('本月','Month')+totals(month),...[0,1,7].map(n=>{
        const date=new Date();date.setDate(date.getDate()-n)
        const key=dayKey(date)
        return key+' · '+stats(days.find(d=>d.key===key))
      })]
      return h('div',{className:'dsh-docker-note'},
        score!==null&&h('strong',null,ui('资源评分 ','Resource score ')+score+'/100'),
        high.length>0&&h('div',{role:'alert'},ui('连续三次 ≥90% · ','Three samples ≥90% · ')+high.map(k=>k==='usage'?'CPU':k).join(' · ')),
        ...lines.map(line=>h('div',{key:line},line)),
        h('small',null,ui('仅统计连续采样区间，日均值按样本计算。CPU、内存、磁盘各超出 70% 的部分扣分。','Sampled traffic and daily averages. Each point above 70% CPU, RAM or disk costs one point.')),
        h(AssistantDraft,{source:lines.join('\n'),title:ui('生成日报','Daily report')}))
    }
    function useCertificate(hostId,binding,enabled) {
      const [site,save]=useSetting('dsh.site:'+binding,'')
      const [seq,refresh]=useState(0)
      const [expiry,renew]=useState('')
      const poll=usePoll(enabled&&site&&JSON.stringify([binding,site,seq]),3600000,
        signal=>sharedRead('workspace',{hostId,action:'certificate',query:site},signal),
        data=>{
          const date=data.output.trim().replace(/^notAfter=/,'')
          if(!Number.isFinite(Date.parse(date)))throw Error(ui('无法解析证书日期','Invalid certificate date'))
          renew(date)
        })
      const left=Math.ceil((Date.parse(expiry)-Date.now())/86400000)
      const alert=!enabled||!site?'':poll.error?ui('证书检查失败 · ','Certificate check failed · ')+site:
        left<=0?site+ui(' 证书已到期',' certificate expired'):left<=30?site+ui(' 证书剩余天数 ',' certificate days left ')+left:''
      useFeedback(alert,'')
      return {site,expiry,left,alert,...poll,check:domain=>{renew('');save(domain);refresh(n=>n+1)}}
    }
    function Environment({hostId,binding,display,cert}) {
      const [seq,refresh]=useState(0)
      const [output,show]=useState('')
      const {site,expiry,left}=cert
      const [domain,type]=useState(site)
      const info=usePoll(binding+seq,0,signal=>readSystem(hostId,binding,signal,seq>0),data=>show(data.output))
      const lines=output.trim().split('\n')
      return h('div',{className:'dsh-ssh-field'},
        actionButton(ui('刷新环境','Refresh environment'),()=>refresh(seq+1),info.pending),
        info.error&&display(info.error),
        output&&h('div',{className:'dsh-docker-note'},
          h('strong',null,display(lines.slice(0,3).join(' · ').replace(/PRETTY_NAME=|"/g,''))),
          h('div',{className:'dsh-pills'},...lines.filter(l=>/^[+-] /.test(l)).map(l=>h('span',{key:l,'data-missing':l[0]==='-'},l.slice(2)+(l[0]==='-'?ui(' · 未找到',' · missing'):' ✓')))),
          h('strong',null,ui('服务状态','Services')),
          ...lines.filter(l=>/^(nginx|mysql|mariadb|redis)/.test(l)).map(l=>h('div',{key:l},l.trim().includes(' ')?l:l+' · —')),
          h('strong',null,ui('进程排行 · CPU / 内存','Top processes · CPU / RAM')),
          h('pre',{className:'dsh-live-log'},display(lines.slice(lines.findIndex(l=>l.includes('PID'))).join('\n'))),
          h(AssistantDraft,{title:ui('分析资源异常','Diagnose resource use'),source:output})),
        h('label',null,ui('HTTPS 到期提醒 · 30 天内','HTTPS expiry · 30 days'),
          h('input',{value:domain,placeholder:'example.com',onChange:e=>type(e.target.value)})),
        h('small',null,ui('面板运行且主机在线时每小时检查。隐私模式暂停。','Hourly while online with the panel open. Paused in privacy mode.')),
        actionButton(ui('保存并检查','Save and check'),()=>cert.check(domain.trim()),cert.pending||! /^(?:[a-z0-9][a-z0-9-]{0,62}\.)+[a-z]{2,63}$/i.test(domain.trim())||domain.trim().length>253),
        site&&actionButton(ui('停止检查','Stop checks'),()=>{type('');cert.check('')}),
        cert.error&&display(cert.error),
        site&&expiry&&!cert.error&&h('div',{role:left<=30?'alert':'status'},display(site)+' · '+expiry+' · '+left+ui(' 天',' days')))
    }
    function Ports({hostId,display}){
      const [local,l]=useState(''),[remote,r]=useState(''),[ports,set]=useState([]),[error,fail]=useState(''),[busy,wait]=useState(false)
      const poll=usePoll(!busy&&hostId,5000,signal=>sharedRead('workspace',{hostId,action:'ports'},signal),data=>set(data.ports))
      const change=async(action,port)=>{
        wait(true);fail('')
        try{set((await api('workspace',{hostId,action,local:port,remote:Number(remote),confirm:true})).ports)}
        catch(e){fail(formatError(e))}finally{wait(false)}
      }
      return h('div',{className:'dsh-ssh-field'},
        h('small',null,ui('只监听本机回环，目标为远端回环。断开 SSH 后停止。列表显示转发进程。','Loopback only on both ends. Stops on disconnect. Shows forwarding processes.')),
        h('input',{type:'number',value:local,placeholder:ui('本地端口 1024–65535','Local port 1024–65535'),onChange:e=>l(e.target.value)}),
        h('input',{type:'number',value:remote,placeholder:ui('远端端口 1–65535','Remote port 1–65535'),onChange:e=>r(e.target.value)}),
        actionButton(ui('启动本地转发','Start forwarding'),()=>change('startPort',Number(local)),busy||!(local>=1024&&local<=65535&&remote>=1&&remote<=65535)),
        display(error||poll.error),
        ...ports.map(p=>actionButton(p.local+' → '+p.remote+ui(' · 停止',' · Stop'),()=>change('stopPort',p.local),busy,{key:p.local})))
    }
    function Operations({ hostId, binding, active, online, since, privacy, display, services, openSystem }) {
      const [tab, select] = useState('')
      useEffect(()=>{if(openSystem)select('system')},[openSystem])
      const [rows, update] = useState([])
      const [days,aggregate]=useSetting('dsh.days:'+binding,[])
      useEffect(()=>{if(!online)update([])},[online])
      useEffect(()=>{if(rows.length)aggregate(prev=>dailyStats(prev,rows.at(-1),5000))},[rows])

      const [reports, save] = useSetting('dsh.reports:' + binding, [])
      const [minutes, schedule] = useSetting('dsh.schedule:' + binding, 0)
      const [seq, refresh] = useState(0)
      useEffect(()=>{if(reports.length&&minutes)aggregate(prev=>dailyStats(prev,reports[0],minutes*60000))},[reports])
      const [docker, list] = useState('')
      const [container, view] = useState('')
      const [quality, track] = useState({ since: online ? Date.now() : 0, drops: 0 })
      const [now, tick] = useState(Date.now)
      const tcpHistory = readLocalList('dsh.ssh-servers.tcp-history.v1:' + binding).filter(Number.isFinite).slice(0,10).reverse()
      const visible = active && online && !privacy
      const cert=useCertificate(hostId,binding,online&&!privacy)
      useEffect(() => {
        track(q => ({ since: online ? q.since || Date.now() : 0, drops: q.drops + (!online && q.since ? 1 : 0) }))
        if (!visible || tab !== 'live') return
        tick(Date.now())
        const timer = setInterval(() => tick(Date.now()), 1000)
        return () => clearInterval(timer)
      }, [online, visible, tab])
      const live = usePoll(visible && tab === 'live' && hostId, 5000,
        signal => sharedRead('snapshot', { hostId, metricsOnly: true }, signal),
        ({ snapshot }, ms) => update(prev => [...prev.slice(-59), metricRow(snapshot, prev.at(-1), ms)]))
      const report = usePoll(online && !privacy && [1,5,15,60].includes(minutes) && hostId + JSON.stringify(services), minutes * 60000,
        signal => sharedRead('snapshot', { hostId, services }, signal),
        ({ snapshot }, ms) => save(prev => [{ ...metricRow(snapshot, prev[0], ms), services: snapshot.services }, ...prev.slice(0, 47)]))
      const containers = usePoll(visible && tab === 'docker' && hostId + ':' + seq, 0,
        signal => sharedRead('workspace', { hostId, action: 'containers' }, signal), data => list(data.output))
      const alertRows=visible&&tab==='live'?rows.slice(-3):minutes?reports.slice(0,3):[]
      const alertFields=['usage','memory','disk'].filter(k=>alertRows.length===3&&alertRows.every(row=>row[k]>=90))
      useFeedback(online&&!privacy&&alertFields.length?ui('连续三次超过阈值 · ','Three high samples · ')+alertFields.join(' / '):'','')
      if (!visible) return cert.alert?h('div',{className:'dsh-docker-note',role:'status'},display(cert.alert)):null
      const [names, stats = ''] = docker.split('__DSH_STATS__')
      const items = containers.error ? [] : names.trim().split('\n').filter(Boolean)
      const issue = tab === 'docker' ? containers.error : tab === 'reports' ? report.error : live.error
      return h('div', { className: 'dsh-ssh-field' },
        h('div', { className: 'dsh-ssh-actions' },
          ...[['live', ui('实时仪表盘','Live metrics')], ['reports', ui('定时巡检','Schedule')], ['system',ui('系统与服务','System')],['ports',ui('端口转发','Forwarding')],['docker','Docker']].map(([key,title]) =>
            actionButton(title, () => select(tab === key ? '' : key), false, { key, 'aria-pressed': tab === key }))),
        tab && tab !== 'docker' && issue ? h('div', { role: 'alert', className: 'dsh-ssh-banner' }, errorDetails(display(issue))) : null,
        tab==='system'&&section(Environment,{hostId,binding,display,cert}),
        tab==='ports'&&section(Ports,{hostId,display}),
        ['live','reports'].includes(tab)&&section(Summary,{rows,days}),
        tab==='reports'&&reports.length>0&&h(AssistantDraft,{title:ui('巡检总结','Summarize reports'),source:JSON.stringify(reports.slice(0,10))}),
        tab === 'live' && h('div', { className: 'dsh-ssh-field' },
          h('small', null, ui('连接时长 ','Connected ') + Math.max(0, Math.floor((now-(since || quality.since))/1000)) + 's · ' + ui('断线 ','Drops ') + quality.drops + ui(' 次 · 每 5 秒更新',' · every 5s')),
          h('div', { className: 'dsh-meter-grid' },
            tcpHistory.length > 0 && h(Meter,{ rows:tcpHistory.map(tcp=>({tcp})), field:'tcp', title:ui('自检 TCP 延迟','TCP probe'),unit:'ms' }),
            ...[['usage','CPU','%'],['memory',ui('内存','Memory'),'%'],['disk',ui('磁盘','Disk'),'%'],
              ['rx',ui('接收','RX'),'B'],['tx',ui('发送','TX'),'B'],['latency',ui('采集耗时','Round trip'),'ms']]
              .map(([field,title,unit]) => h(Meter, { key: field, rows, field, title, unit })))),
        tab === 'reports' && h('div', { className: 'dsh-ssh-field' },
          h('small', null, ui('面板运行且主机已连接时采集，保留最近 48 份。','While the panel runs and host is online. Keeps 48 reports.')),
          h('select', { value: minutes, 'aria-label': ui('巡检间隔','Interval'), onChange: e => schedule(Number(e.target.value)) },
            ...[0,1,5,15,60].map(n => h('option', { key: n, value: n }, n ? n + ui(' 分钟',' min') : ui('关闭','Off')))),
          report.pending && h('small', null, ui('采集中…','Collecting…')),
          h('div', { className: 'dsh-report-list' }, ...reports.map(r => h('details', { key: r.at },
            h('summary', null, new Date(r.at).toLocaleString()),
            'CPU ' + (r.usage?.toFixed(1) ?? '—') + '% · RAM ' + r.memory.toFixed(1) + '% · ' + ui('磁盘 ','Disk ') + r.disk + '% · ' + r.latency + 'ms',
            ...(r.services ?? []).map(s => h('div',{ key:s.name },display(s.name) + ' · ' + s.state)))))),
        tab === 'docker' && h('div', { className: 'dsh-ssh-field' },
          issue && h('div', { className:'dsh-docker-note', role:'status' },
            h('span', null, dockerHint(issue)),
            h('details', null, h('summary',null,ui('查看详情','Details')), h('code',null,display(issue)))),
          actionButton(containers.pending ? ui('检查中…','Checking…') : issue ? ui('重新检查','Retry') : ui('刷新容器','Refresh'),
            () => { view(''); list(''); refresh(seq+1) }, containers.pending),
          !containers.pending && !issue && !items.length && ui('没有容器','No containers'),
          ...items.map(line => {
            const [id,name,status] = line.split('|')
            const usage = stats.split('\n').find(row => row.startsWith(name + '|'))
            return h('div',{ key:id }, display([name,status,...(usage?.split('|').slice(1) ?? [])].join(' · ')),
              actionButton(ui('查看日志','Logs'), () => view(id)))
          }),
          !issue && container && h(LiveLog,{ key:container, id:container, hostId, display, close: () => view('') })))
    }
