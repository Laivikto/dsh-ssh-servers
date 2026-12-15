    function diffText(original, comparison) {
      if (original === comparison) return []
      const left = original.split(/\r?\n/u)
      const right = comparison.split(/\r?\n/u)
      let start = 0
      while (start < left.length && start < right.length && left[start] === right[start]) start++
      let leftEnd = left.length
      let rightEnd = right.length
      while (leftEnd > start && rightEnd > start && left[leftEnd - 1] === right[rightEnd - 1]) {
        leftEnd--
        rightEnd--
      }
      const a = left.slice(start, leftEnd)
      const b = right.slice(start, rightEnd)
      if ((a.length + 1) * (b.length + 1) > 1_000_000) return null
      const width = b.length + 1
      const lengths = new Uint32Array((a.length + 1) * width)
      for (let i = a.length - 1; i >= 0; i--) {
        for (let j = b.length - 1; j >= 0; j--) {
          lengths[i * width + j] = a[i] === b[j] ? 1 + lengths[(i + 1) * width + j + 1]
            : Math.max(lengths[(i + 1) * width + j], lengths[i * width + j + 1])
        }
      }
      const rows = []
      let i = 0
      let j = 0
      while (i < a.length || j < b.length) {
        if (i < a.length && j < b.length && a[i] === b[j]) { i++; j++; continue }
        if (i < a.length && (j === b.length || lengths[(i + 1) * width + j] >= lengths[i * width + j + 1])) {
          rows.push(['-', `${start + i + 1}  ${a[i++]}`])
        } else {
          rows.push(['+', `${start + j + 1}  ${b[j++]}`])
        }
      }
      return rows
    }

    function CommandFavorites({ commands, updateCommands, query, setNotice, setError, tt }) {
      const [commandName, setCommandName] = React.useState('')
      const [commandText, setCommandText] = React.useState('')
      const label = key => text(tt, key, zh[key])
      return h('details', { className: 'dsh-ssh-utilities' },
        h('summary', null, label('commandFavorites')),
        ...commands.map((row, i) => ({ row, i })).filter(({ row }) => !query || row.name.toLowerCase().includes(query)).map(({ row, i }) => h('div', { key: i, className: 'dsh-ssh-project-row' },
          h('span', null, maskIpText(row.name)),
          h('button', { type: 'button', className: 'dsh-ssh-btn', onClick: async () => {
            const copied = await copyToClipboard(row.command)
            setNotice(copied ? label('commandCopied') : '')
            if (!copied) setError(label('diagCopyFailed'))
          } }, label('commandCopy')),
          h('button', { type: 'button', className: 'dsh-ssh-btn', onClick: () => updateCommands(commands.filter((_, n) => n !== i)) },
            label('delete')))),
        h('div', { className: 'dsh-ssh-field' },
          h('input', { 'aria-label': label('commandName'), placeholder: label('commandName'), value: commandName,
            maxLength: 40, onChange: event => setCommandName(event.target.value) }),
          h('input', { 'aria-label': label('commandText'), placeholder: label('commandText'), value: commandText,
            maxLength: 512, onChange: event => setCommandText(event.target.value) }),
          h('button', { type: 'button', className: 'dsh-ssh-btn',
            disabled: !commandName.trim() || !commandText.trim() || commands.length >= 20,
            onClick: () => {
              if (updateCommands([...commands, { name: commandName.trim(), command: commandText.trim() }])) {
                setCommandName('')
                setCommandText('')
              }
            },
          }, label('commandSave'))))
    }

    function ConnectionProbe({ hostId, binding, tt }) {
      const request = React.useRef(null)
      const [busy, setBusy] = React.useState(false)
      const [result, setResult] = React.useState(null)
      const historyKey = 'dsh.ssh-servers.tcp-history.v1:' + binding
      const [latencyHistory, setLatencyHistory] = React.useState(() => readLocalList(historyKey).filter(Number.isFinite).slice(0, 10))
      const label = key => text(tt, key, zh[key])
      React.useEffect(() => () => request.current?.abort(), [hostId])
      const run = async () => {
        if (request.current && !request.current.signal.aborted) return
        const controller = new AbortController()
        request.current = controller
        setBusy(true)
        setResult(null)
        try {
          const startedAt = Date.now()
          const data = await api('connection-probe', { hostId, measureTcp: true },
            AbortSignal.any([controller.signal, AbortSignal.timeout(22_000)]))
          if (!controller.signal.aborted) {
            setResult({ ...data, durationMs: Date.now() - startedAt })
            if (Number.isFinite(data.tcpMs)) {
              const next = [data.tcpMs, ...latencyHistory].slice(0, 10)
              setLatencyHistory(next)
              try { localStorage.setItem(historyKey, JSON.stringify(next)) } catch { /* Keep current samples in memory. */ }
            }
          }
        } catch (error) {
          if (!controller.signal.aborted) setResult({
            code: error instanceof ApiError ? error.data?.code : 'request-failed',
          })
        } finally {
          if (!controller.signal.aborted) {
            request.current = null
            setBusy(false)
          }
        }
      }
      const code = CONNECTION_REPORT_CODES.has(result?.code) ? result.code : 'request-failed'
      return h('div', { className: 'dsh-ssh-field dsh-ssh-action-bar' },
        h('button', { type: 'button', className: 'dsh-ssh-btn', disabled: busy, onClick: () => void run() },
          label(busy ? 'probeBusy' : 'probeStart')),
        h('span', { className: 'dsh-ssh-note' }, label('probeHint')),
        latencyHistory.length ? h('p', { className: 'dsh-ssh-note' },
          label('networkTcpHistory') + ' · ' + latencyHistory.map(ms => ms + ' ms').join(' / ')) : null,
        result ? h('div', { className: 'dsh-ssh-field', role: 'status' },
          Number.isFinite(result.tcpMs) ? h('span', null, label('networkTcpLatency') + ' · ' + result.tcpMs + ' ms') : null,
          Number.isFinite(result.durationMs) ? h('span', { className: 'dsh-ssh-note' },
            label('networkProbeTime') + ' · ' + result.durationMs + ' ms') : null,
          result.stages ? h('dl', { className: 'dsh-ssh-probe-results' },
            ...['dns', 'handshake', 'fingerprint', 'authentication'].map(stage => {
              const status = result.stages[stage]
              return h(React.Fragment, { key: stage },
                h('dt', null, label(stage === 'dns' && result.jumped ? 'probe_dnsJump' : 'probe_' + stage)),
                h('dd', null, label('probe_' + (['pass', 'fail', 'skip'].includes(status) ? status : 'skip'))),
              )
            }),
          ) : null,
          result.password && result.stages?.authentication === 'skip' ? h('span', { className: 'dsh-ssh-note' }, label('probePassword')) : null,
          result.code !== 'ok' && !(result.password && !result.jumped && result.code === 'auth-failed') ? h('code', null, code) : null,
        ) : null,
      )
    }
