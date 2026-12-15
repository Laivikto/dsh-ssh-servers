    function SnapshotPanel({ hostId, storageKey, active, tt, addressToggle, revealAddress, onWarnings }) {
      const display = value => revealAddress ? value : maskIpText(value)
      const [history, setHistory] = React.useState(() => {
        try {
          const saved = JSON.parse(localStorage.getItem(storageKey))
          if (!saved || typeof saved !== 'object' || Array.isArray(saved)) return {}
          if (Array.isArray(saved.samples)) {
            const now = Date.now()
            const cutoff = now - 24 * 60 * 60 * 1000
            let last = -Infinity
            saved.samples = saved.samples.filter(sample => {
              if (!Number.isSafeInteger(sample?.at) || sample.at < cutoff || sample.at > now || sample.at <= last) return false
              last = sample.at
              return true
            })
          }
          return saved
        } catch { return {} }
      })
      const [serviceText, setServiceText] = React.useState(typeof history.serviceText === 'string' ? history.serviceText : '')
      const [timerText, setTimerText] = React.useState(history.timerText ?? '')
      const [httpPort, setHttpPort] = React.useState(history.httpPort ?? '')
      const [httpPath, setHttpPath] = React.useState(history.httpPath ?? '')
      const [reportPath, setReportPath] = React.useState(history.reportPath ?? '')
      const [tracking, setTracking] = React.useState(false)
      const [health, setHealth] = React.useState(null)
      const [serviceHealth, setServiceHealth] = React.useState(null)
      const [activeSection, setActiveSection] = React.useState(null)
      const sampleSeconds = SAMPLE_INTERVALS.includes(history.sampleSeconds) ? history.sampleSeconds : 300
      const [diagnostics, setDiagnostics] = React.useState(null)
      const [busy, setBusy] = React.useState(false)
      const [feedback, setFeedback] = React.useState('')
      const [trackingError, setTrackingError] = React.useState('')
      const [storageFailed, setStorageFailed] = React.useState(false)
      const pendingHistory = React.useRef(history)
      const savedHistory = React.useRef(history)
      const requesting = React.useRef(false)
      const sampling = React.useRef(false)
      const label = key => text(tt, key, zh[key])
      const thresholds = history.thresholds ?? {}
      const watchedServices = thresholds.services === true ? history.serviceText ?? '' : ''
      const thresholdWarning = []
      for (const [key, usage] of [
        ['CPU', health?.cpuPercent],
        ['healthDisk', health?.diskUsedPercent],
        ['healthMemory', health?.memoryTotalKiB > 0 ? 100 * (1 - health.memoryAvailableKiB / health.memoryTotalKiB) : undefined],
      ]) {
        const limit = Number(thresholds[key])
        if (limit >= 1 && limit <= 100 && Number.isFinite(usage) && usage >= limit) {
          thresholdWarning.push((key === 'CPU' ? key : label(key)) + ' ' + usage.toFixed(1) + '%')
        }
      }
      if (thresholds.services === true && serviceHealth?.configured === serviceText) {
        const inactive = serviceHealth.units.filter(unit => !['active', 'unknown'].includes(unit.state))
        if (inactive.length) thresholdWarning.push(label('healthServices') + ' · ' + inactive.map(unit => unit.name).join(', '))
      }
      const warning = thresholdWarning.join(' · ')
      const publishWarning = React.useRef(onWarnings)
      publishWarning.current = onWarnings
      React.useEffect(() => { publishWarning.current?.(warning) }, [warning])
      const checkHealth = (snapshot, configured) => {
        setHealth(previous => !previous || previous.capturedAt <= snapshot.capturedAt
          ? { ...snapshot, cpuPercent: metricRow(snapshot, previous && { cpu: previous.cpu, at: previous.capturedAt }, 0).usage } : previous)
        if (configured !== undefined) setServiceHealth(previous => !previous || previous.at <= snapshot.capturedAt
          ? { at: snapshot.capturedAt, configured, units: snapshot.services ?? [] } : previous)
      }
      const save = update => setHistory(previous => {
        const changes = update(previous)
        return Object.keys(changes).length ? { ...previous, ...changes } : previous
      })
      React.useEffect(() => { pendingHistory.current = history }, [history])
      React.useEffect(() => {
        const persist = (report = true) => {
          const pending = pendingHistory.current
          if (savedHistory.current === pending) return
          try {
            localStorage.setItem(storageKey, JSON.stringify(pending))
            savedHistory.current = pending
            if (report) setStorageFailed(false)
          } catch {
            if (report) setStorageFailed(true)
          }
        }
        persist()
        const timer = tracking ? setInterval(persist, 60_000) : undefined
        const flush = () => persist(false)
        globalThis.addEventListener?.('pagehide', flush)
        return () => {
          if (timer !== undefined) clearInterval(timer)
          globalThis.removeEventListener?.('pagehide', flush)
          flush()
        }
      }, [storageKey, tracking, history.serviceText, history.timerText, history.httpPort,
        history.httpPath, history.reportPath, history.sampleSeconds, history.latest, history.thresholds])

      const windowMs = 24 * 60 * 60 * 1000
      const sampleMs = sampleSeconds * 1000
      const addSample = snapshot => save(previous => {
        const samples = Array.isArray(previous.samples) ? previous.samples : []
        const latest = samples.at(-1)
        if (latest && snapshot.capturedAt - latest.at < sampleMs * 0.8) return {}
        const maxSamples = windowMs / (SAMPLE_INTERVALS[0] * 1000) + 1
        let first = Math.max(0, samples.length - maxSamples + 1)
        while (first < samples.length && samples[first].at < snapshot.capturedAt - windowMs) first++
        const cpu = snapshot.cpu
        const total = cpu?.[0] - latest?.cpu?.[0]
        const idle = cpu?.[1] - latest?.cpu?.[1]
        const usage = latest && snapshot.capturedAt - latest.at <= 2 * sampleMs && total > 0 && idle >= 0 && idle <= total
          ? 100 * (1 - idle / total) : null
        return { samples: [...samples.slice(first), {
          at: snapshot.capturedAt, intervalMs: sampleMs, cpu, usage, disk: snapshot.diskUsedPercent,
          memory: 100 * (1 - snapshot.memoryAvailableKiB / snapshot.memoryTotalKiB),
          load: snapshot.load[0],
        }] }
      })

      React.useEffect(() => {
        if (!tracking) return
        const controller = new AbortController()
        const poll = async () => {
          if (requesting.current || sampling.current || controller.signal.aborted || document.hidden === true) return
          sampling.current = true
          try {
            const services = typeof watchedServices === 'string' && watchedServices.trim()
              ? watchedServices.split(/[\s,，]+/u).filter(Boolean) : undefined
            const data = await sharedRead('snapshot', { hostId, metricsOnly: true, ...(services ? { services } : {}) },
              AbortSignal.any([controller.signal, AbortSignal.timeout(35_000)]))
            if (!controller.signal.aborted) {
              addSample(data.snapshot)
              checkHealth(data.snapshot, services ? watchedServices : undefined)
              setTrackingError('')
            }
          } catch (error) {
            if (!controller.signal.aborted) setTrackingError(formatError(error))
          } finally {
            sampling.current = false
          }
        }
        void poll()
        const interval = setInterval(() => void poll(), sampleMs)
        document.addEventListener?.('visibilitychange', poll)
        return () => {
          controller.abort()
          clearInterval(interval)
          document.removeEventListener?.('visibilitychange', poll)
        }
      }, [tracking, hostId, storageKey, sampleMs, watchedServices])

      const capture = async () => {
        if (requesting.current) return
        const port = httpPort === '' ? undefined : Number(httpPort)
        if (port !== undefined && (!Number.isInteger(port) || port < 1 || port > 65535)) {
          setFeedback(label('invalidPort'))
          return
        }
        requesting.current = true
        setBusy(true)
        setFeedback('')
        try {
          const services = serviceText.split(/[\s,，]+/u).filter(Boolean)
          const timers = timerText.split(/[\s,，]+/u).filter(Boolean)
          const data = await api('snapshot', { hostId, services, timers, httpPort: port,
            httpPath: httpPort ? httpPath.trim() || '/' : undefined, reportPath: reportPath.trim() || undefined }, AbortSignal.timeout(35_000))
          setDiagnostics(data.diagnostics ?? null)
          checkHealth(data.snapshot, serviceText)
          save(previous => ({ previous: previous.latest, latest: data.snapshot, serviceText, timerText, httpPort, httpPath, reportPath }))
        } catch (error) { setFeedback(formatError(error)) }
        finally { requesting.current = false; setBusy(false) }
      }

      const linesFor = (snapshot) => {
        if (snapshot === undefined || !Array.isArray(snapshot.load) || !Array.isArray(snapshot.services)) return new Map()
        const used = (snapshot.memoryTotalKiB - snapshot.memoryAvailableKiB) * 1024
        return new Map([
          [text(tt, 'snapshotDisk', '根分区使用率'), `${snapshot.diskUsedPercent}%`],
          [text(tt, 'snapshotMemory', '已用 / 总内存'), `${formatBytes(used)} / ${formatBytes(snapshot.memoryTotalKiB * 1024)}`],
          [text(tt, 'snapshotLoad', '负载 1 / 5 / 15 分钟'), snapshot.load.map(value => Number(value).toFixed(2)).join(' / ')],
          ...snapshot.services.map(unit => [unit.name, unit.state]),
        ])
      }
      const before = linesFor(history.previous)
      const now = linesFor(history.latest)
      const report = Array.from(now, ([label, value]) => {
        const old = before.get(label)
        return `${label}  ${old !== undefined && old !== value ? `${old} → ` : ''}${value}`
      }).join('\n')
      const unknown = label('diagnosticUnknown')
      const unitRows = (unit, fields) => fields.map(([key, property]) => [label(key), unit.properties[property] || unknown])
      const cards = [
        ...(diagnostics?.services ?? []).map(unit => ({
          unit, rows: [
            ...unitRows(unit, [['diagnosticState', 'ActiveState'], ['diagnosticSubState', 'SubState'], ['diagnosticPid', 'MainPID'],
              ['diagnosticRestarts', 'NRestarts'], ['diagnosticResult', 'Result']]),
            [label('diagnosticPorts'), unit.ports.join(', ') || unknown],
          ],
        })),
        ...(diagnostics?.timers ?? []).map(unit => ({
          unit, rows: [
            ...unitRows(unit, [['diagnosticState', 'ActiveState'], ['diagnosticLast', 'LastTriggerUSec']]),
            [label('diagnosticNext'), unit.properties.NextScheduled || unit.properties.NextElapseUSecRealtime || unknown],
            ...unitRows(unit, [['diagnosticJob', 'Unit'], ['diagnosticResult', 'Result'], ['diagnosticExit', 'ExecMainStatus']]),
          ],
        })),
      ]
      const logsFor = unit => [
        [label('diagnosticLogs'), unit.logs],
        [label('diagnosticJobLogs'), unit.jobLogs],
      ].filter(([, lines]) => lines.length)
      const edition = diagnostics?.report
      const extraRows = [
        ...(diagnostics?.http ? [[`HTTP 127.0.0.1:${diagnostics.http.port}${diagnostics.http.path}`, diagnostics.http.status ?? unknown]] : []),
        ...(edition ? [[label('diagnosticReport'), edition.state === 'valid'
          ? `${edition.date} · GitHub ${edition.github} · AI ${edition.ai}`
          : label(`diagnosticReport_${edition.state.replace('-', '_')}`)]] : []),
      ]
      const samples = tracking && active && activeSection === 'resourceTab' && Array.isArray(history.samples) ? history.samples
        .filter(sample => sample.at >= Date.now() - windowMs)
        : []
      const copyReport = async () => {
        const body = [
          label('snapshotTitle'), new Date(history.latest.capturedAt).toLocaleString(), report,
          ...extraRows.map(([name, value]) => `${name}  ${value}`),
          ...cards.flatMap(({ unit, rows }) => [
            unit.name, ...rows.map(([name, value]) => `${name}  ${value}`),
            ...logsFor(unit).flatMap(([heading, lines]) => [heading, ...lines]),
          ]),
        ].join('\n')
        setFeedback(await copyToClipboard(body) ? label('snapshotCopied') : label('snapshotCopyFailed'))
      }

      const settings = h('div', { className: 'dsh-ssh-field' },
        h('fieldset', { className: 'dsh-ssh-hostkey dsh-ssh-field' },
          h('legend', { className: 'dsh-ssh-legend' }, label('healthTitle')),
          h('span', { className: 'dsh-ssh-note' }, label('healthHint')),
          ...['CPU', 'healthDisk', 'healthMemory'].map(key => h('label', { key },
            (key === 'CPU' ? ui('CPU · 两次采样后','CPU · after two samples') : label(key)) + ' (%)',
            h('input', { type: 'number', min: 1, max: 100, value: thresholds[key] ?? '',
              onChange: event => {
                const value = event.target.value
                save(previous => ({ thresholds: { ...previous.thresholds, [key]: value } }))
              },
            }),
          )),
          h('label', { className: 'dsh-ssh-tracking' }, h('input', { type: 'checkbox', checked: thresholds.services === true,
            onChange: event => {
              const services = event.target.checked
              save(previous => ({ thresholds: { ...previous.thresholds, services } }))
            },
          }), label('healthServices')),
        ),
        h('div', { className: 'dsh-ssh-tools dsh-ssh-config' },
        h('label', { className: 'dsh-ssh-note' }, text(tt, 'snapshotServices', '服务名（选填，空格或逗号分隔）'),
          h('input', { type: 'text', value: serviceText, placeholder: 'nginx.service ssh.service', maxLength: 800,
            onChange: event => setServiceText(event.target.value), disabled: busy }),
        ),
        h('label', { className: 'dsh-ssh-note' }, label('diagnosticTimers'),
          h('input', { className: 'dsh-ssh-muted-placeholder', value: timerText, placeholder: 'example.timer', maxLength: 800, disabled: busy,
            onChange: event => setTimerText(event.target.value) })),
        h('label', { className: 'dsh-ssh-note' }, label('diagnosticHttp'),
          h('input', { className: 'dsh-ssh-muted-placeholder', type: 'number', min: 1, max: 65535, value: httpPort, placeholder: '114514', disabled: busy,
            onChange: event => setHttpPort(event.target.value) })),
        httpPort ? h('label', { className: 'dsh-ssh-note' }, label('diagnosticHttpPath'),
          h('input', { value: httpPath, placeholder: '/healthz', maxLength: 256, disabled: busy,
            onChange: event => setHttpPath(event.target.value) })) : null,
        h('label', { className: 'dsh-ssh-note' }, label('diagnosticReportPath'),
          h('input', { className: 'dsh-ssh-muted-placeholder', value: reportPath, placeholder: '/path/to/report.json', maxLength: 4096, disabled: busy,
            onChange: event => setReportPath(event.target.value) })),
        ),
      )

      return h('div', { className: 'dsh-ssh-card-content', hidden: !active },
        h('div', { className: 'dsh-ssh-snapshot-body' },
        h('div', { className: 'dsh-ssh-actions' },
          h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-primary', disabled: busy, onClick: () => void capture() },
            busy ? text(tt, 'snapshotCapturing', '采集中…') : text(tt, 'snapshotCapture', '采集快照')),
          report !== '' ? h('button', { type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
            onClick: () => void copyReport(),
          }, label('diagnosticCopy')) : null,
        ),
        feedback !== '' ? h('div', { className: 'dsh-ssh-note', role: 'status' }, display(feedback)) : null,
        report !== '' ? h(React.Fragment, null,
          h('div', { className: 'dsh-ssh-note' }, [history.previous?.capturedAt, history.latest?.capturedAt]
            .filter(Number.isFinite).map(time => new Date(time).toLocaleString()).join(' → ')),
          h('dl', { className: 'dsh-ssh-metrics' },
            ...[...now].slice(0, 3).map(([name, value]) => h('div', { key: name, className: 'dsh-ssh-metric' },
              h('dt', { className: 'dsh-ssh-note' }, name),
              h('dd', null, before.has(name) && before.get(name) !== value ? `${before.get(name)} → ${value}` : value),
            )),
          ),
        ) : null,
        h('div', { className: 'dsh-ssh-card-tools dsh-ssh-section' },
          ...(extraRows.length || cards.length ? ['resourceTab', 'snapshotSettings', 'snapshotDetails'] : ['resourceTab', 'snapshotSettings'])
            .map(key => h('button', {
              key, type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
              'aria-expanded': activeSection === key,
              onClick: () => setActiveSection(current => current === key ? null : key),
            }, label(key))),
        ),
        activeSection === 'snapshotDetails' && (extraRows.length || cards.length) ?
        h('div', { className: 'dsh-ssh-diagnostic-list' },
        addressToggle,
        ...extraRows.map(([name, value]) => h('p', { key: name, className: 'dsh-ssh-note' }, display(`${name} · ${value}`))),
        ...cards.map(({ unit, rows }) => h('details', { key: unit.name, className: 'dsh-ssh-note' },
          h('summary', null, `${unit.name} · ${unit.properties.ActiveState || unknown}`),
          ...rows.map(([name, value]) => h('div', { key: name }, display(`${name} · ${value}`))),
          ...logsFor(unit).map(([heading, lines]) => h('details', { key: heading },
            h('summary', null, heading),
            h('pre', { className: 'dsh-fs-preview-body' }, display(lines.join('\n'))),
          )),
        )),
        ) : null,
        activeSection === 'resourceTab' ? h('div', { className: 'dsh-ssh-field' },
          h('label', { className: 'dsh-ssh-note dsh-ssh-tracking' }, h('input', { type: 'checkbox', checked: tracking,
            onChange: event => {
              const next = event.target.checked
              setTracking(next)
              setTrackingError('')
            },
          }), ' ', label('resourcePoll')),
          tracking ? h(React.Fragment, null,
            h('div', { className: 'dsh-ssh-card-tools', role: 'group', 'aria-label': label('resourceInterval') },
              ...SAMPLE_INTERVALS.map(seconds => h('button', {
                key: seconds, type: 'button', className: 'dsh-ssh-btn dsh-ssh-btn-ghost',
                'aria-pressed': sampleSeconds === seconds,
                onClick: () => {
                  setTrackingError('')
                  save(() => ({ sampleSeconds: seconds }))
                },
              }, label(seconds < 60 ? 'resourceSeconds' : 'resourceMinutes').replace('{value}', seconds < 60 ? seconds : seconds / 60))),
            ),
            storageFailed ? h('p', { className: 'dsh-ssh-note', role: 'status' }, label('resourceStorageFailed')) : null,
            trackingError ? h('p', { className: 'dsh-ssh-note', role: 'status' }, display(trackingError)) : null,
            samples.length < 2 ? h('p', { className: 'dsh-ssh-note' }, label('resourcePending'))
              : h(ResourceTrend, { samples, label }),
          ) : null,
        ) : null,
        activeSection === 'snapshotSettings' ? settings : null,
        ),
      )
    }

    function ResourceTrend({ samples, label }) {
      const start = samples[0].at
      const end = samples.at(-1).at
      const duration = Math.max(1, end - start)
      const formatTick = new Intl.DateTimeFormat(undefined, {
        hour: '2-digit', minute: '2-digit', second: duration < 120_000 ? '2-digit' : undefined,
        ...(new Date(start).toDateString() === new Date(end).toDateString() ? {} : { month: 'numeric', day: 'numeric' }),
      })
      const formatLabel = (value, units) => Number.isFinite(value) ? `${value.toFixed(units ? 0 : 2)}${units}` : '—'
      const series = [
        ['usage', 'resourceCpu', '#22b8cf', '%', 100],
        ['memory', 'resourceMemory', '#a88af5', '%', 100],
        ['disk', 'resourceDisk', '#ec9b47', '%', 100],
        ['load', 'resourceLoad', '#4eb788', '', samples.reduce((highest, sample) => Math.max(highest, sample.load || 0), 1)],
      ]
      const charts = series.map(([key, title, color, units, max]) => {
        const coordinates = trendPoints(samples, key, max)
        const line = coordinates.map(({ x, y, move }) => `${move ? 'M' : 'L'}${x.toFixed(2)},${y.toFixed(2)}`).join(' ')
        return h('div', { key },
          h('div', { className: 'dsh-ssh-note' }, `${label(title)} · ${formatLabel(samples.at(-1)[key], units)}`),
          h('svg', { viewBox: '0 0 300 38', preserveAspectRatio: 'none', role: 'img', 'aria-label': label(title),
            style: { display: 'block', width: '100%', height: '38px' } },
            h('path', { d: 'M3 3H297 M3 19H297 M3 35H297', stroke: 'currentColor', opacity: .14 }),
            h('path', { d: line, fill: 'none', stroke: color, strokeWidth: 1.5 }),
            ...coordinates.filter((point, index) => point.move || index === coordinates.length - 1).map(({ x, y }, index) =>
              h('circle', { key: index, cx: x, cy: y, r: 1.4, fill: color })),
          ),
        )
      })
      return h('div', { role: 'group', 'aria-label': label('resourceTrend') },
        ...charts,
        h('div', { className: 'dsh-ssh-note dsh-ssh-actions' },
          h('time', { dateTime: new Date(start).toISOString() }, formatTick.format(start)),
          h('span', { className: 'dsh-ssh-spacer' }),
          h('time', { dateTime: new Date(end).toISOString() }, formatTick.format(end)),
        ),
      )
    }
