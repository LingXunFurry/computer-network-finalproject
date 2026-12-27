import { useMemo, useState } from 'react'
import { eventLabel, fieldContainsByte, hexByte, layerLabel, seconds } from './netlab'
import type { EventDetail, Field, Layer, Message, PacketLayer, TraceEvent } from './netlab'
import { useWorkspace } from './simulation'
import type { Panel, View } from './simulation'

const panels: Record<Panel, string> = {
  packet: '报文解析',
  routes: '路由表',
  events: '事件日志',
  device: '设备接口',
}

interface Props {
  view: View
  detail(id: number): EventDetail | null
  message?: Message
}

function endpoint(view: View, id: number | null): string {
  return id === null ? '—' : view.topology.devices[id].name
}

function eventLocation(view: View, event: TraceEvent): string {
  const source = endpoint(view, event.source)
  return event.target === null ? source : source + ' → ' + endpoint(view, event.target)
}

export function Inspector({ view, detail, message }: Props) {
  const panel = useWorkspace(store => store.panel)
  const selected = useWorkspace(store => store.event)
  const stored = view.events.find(event => event.id === selected)
  const packet = stored ?? view.events.findLast(event => event.packetKind && event.message === (message?.id ?? 0))
  const eventId = panel === 'packet' ? packet?.id : undefined
  const openPacket = useMemo(() => eventId === undefined ? null : detail(eventId), [eventId, detail])
  return (
    <section className="surface analyst" aria-label="仿真分析">
      <div className="analyst-tabs" role="tablist" aria-label="仿真分析视图">
        {(Object.keys(panels) as Panel[]).map(tab => (
          <button key={tab} role="tab" id={'tab-' + tab} aria-controls={'panel-' + tab}
            aria-selected={tab === panel} onClick={() => useWorkspace.setState({ panel: tab })}>
            {panels[tab]}
          </button>
        ))}
      </div>
      <div role="tabpanel" aria-labelledby={'tab-' + panel} id={'panel-' + panel}>
        {panel === 'packet' && (openPacket
          ? <PacketPanel key={openPacket.id} event={openPacket} view={view} />
          : <div className="empty-panel">发送消息或选择一条带有报文的仿真事件。</div>)}
        {panel === 'routes' && <RoutesPanel view={view} detail={detail} />}
        {panel === 'events' && <EventsPanel view={view} />}
        {panel === 'device' && <DevicePanel view={view} />}
      </div>
    </section>
  )
}

function PacketPanel({ event, view }: { event: EventDetail; view: View }) {
  const layers = event.layers ?? []
  const [layer, setLayer] = useState<Layer | undefined>(event.layer ?? layers[0]?.layer)
  const [selected, setSelected] = useState<number | undefined>()
  const current = layers.find(entry => entry.layer === layer) ?? layers[0]
  const before = event.before?.find(entry => entry.layer === current?.layer)
  const field = selected === undefined ? undefined : current?.fields[selected]
  const comparison = event.before !== null
  const protocol = (label: Layer) => {
    if (label === 'application') return event.packetKind === 'rip' ? 'RIPv2' : 'UTF-8'
    if (label === 'transport') return event.packetKind === 'rip' ? 'UDP' : 'TCP'
    return { network: 'IPv4', ethernet: 'Ethernet II', physical: 'BitStream' }[label]
  }

  return (
    <>
      <div className="selection-bar">
        <div><strong>{eventLabel[event.type]}</strong><span>{eventLocation(view, event)}</span>
          {event.attempt > 1 && <span> · 第 {event.attempt} 次发送</span>}
        </div>
        <span className="mono">{seconds(event.time)} s · #{event.id}</span>
      </div>
      {current ? (
        <div className="packet-grid">
          <div className="layer-list" aria-label="协议层">
            {(Object.keys(layerLabel) as Layer[]).map(id => {
              const data = layers.find(entry => entry.layer === id)
              return (
                <button key={id} className={current.layer === id ? 'active' : ''} disabled={!data}
                  aria-pressed={current.layer === id} onClick={() => { setLayer(id); setSelected(undefined) }}>
                  <span>{layerLabel[id]} <small>{protocol(id)}</small></span>
                  <span className="mono">{data ? data.bytes.length + ' B' : '—'}</span>
                </button>
              )
            })}
          </div>
          <div className="fields">
            <h3>{protocol(current.layer)} 字段</h3>
            <div className="fields-scroll">
              <table>
                <thead><tr><th>名称</th>{comparison && before && <th>转发前</th>}<th>{comparison && before ? '转发后' : '当前值'}</th></tr></thead>
                <tbody>
                  {current.fields.map((field, index) => {
                    const old = before?.fields.find(entry => entry.name === field.name)?.value
                    return (
                      <tr key={field.name + field.offset} className={selected === index ? 'selected-field' : undefined}>
                        <td><button aria-pressed={selected === index} onClick={() => setSelected(index)}>{field.name}</button></td>
                        {comparison && before && <td className="mono">{old ?? '—'}</td>}
                        <td className={'mono' + (old !== undefined && old !== field.value ? ' changed-value' : '')}>{field.value}</td>
                      </tr>
                    )
                  })}
                </tbody>
              </table>
            </div>
            {field && <p data-testid="field-description" className="field-description">
              <strong>{field.name}</strong> · 位偏移 {field.offset} · {field.length} 位<br />{field.description}。取值来源为{field.origin}。
            </p>}
          </div>
          <HexPanel data={current} field={field} />
        </div>
      ) : <div className="empty-panel">{event.detail || eventLabel[event.type]}</div>}
    </>
  )
}

function HexPanel({ data, field }: { data: PacketLayer; field?: Field }) {
  const [showBits, setShowBits] = useState(false)
  const rows = Array.from({ length: Math.ceil(data.bytes.length / 16) }, (_, index) => index * 16)
  return (
    <div className="hex-panel">
      <div className="hex-heading">
        <h3>{showBits && data.bits ? '物理比特流' : '十六进制'}</h3>
        {data.bits && <button className="button subtle small" onClick={() => setShowBits(!showBits)}>{showBits ? '十六进制' : '查看比特'}</button>}
      </div>
      {showBits && data.bits ? (
        <pre className="bits mono">{data.bits}</pre>
      ) : (
        <div className="hex-scroll mono" aria-label="十六进制数据">
          {rows.map(offset => {
            const bytes = Array.from(data.bytes.subarray(offset, offset + 16))
            return (
              <div className="hex-row" key={offset}>
                <span>{offset.toString(16).padStart(4, '0').toUpperCase()}</span>
                <div className="hex-bytes">{bytes.map((byte, index) => (
                  <span key={index} className={fieldContainsByte(field, offset + index) ? 'highlight-byte' : undefined}>
                    {hexByte(byte)}
                  </span>
                ))}</div>
                <span className="ascii">{bytes.map(byte => byte >= 32 && byte <= 126 ? String.fromCharCode(byte) : '.').join('')}</span>
              </div>
            )
          })}
        </div>
      )}
    </div>
  )
}

function RoutesPanel({ view, detail }: Omit<Props, 'message'>) {
  const router = useWorkspace(store => store.router)
  const chosen = useWorkspace(store => store.event)
  const devices = view.topology.devices.filter(device => device.kind === 'router')
  const history = view.events.filter(event => event.type === 'ROUTE_TABLE_CHANGED' && event.source === router)
  const historic = history.find(event => event.id === chosen)
  const recent = historic ?? history.at(-1)
  const snapshot = useMemo(() => recent ? detail(recent.id) : null, [recent, detail])
  const routes = historic && snapshot ? snapshot.routes : view.state.devices[router]?.routes ?? []
  const changes = new Map(snapshot?.changes.map(change => [change.network, change.kind]))
  const marks = { added: '新增', changed: '修改', invalidated: '失效', removed: '删除' }

  return (
    <>
      <div className="selection-bar route-selection">
        <label>路由器
          <select aria-label="路由器" value={router} onChange={event => useWorkspace.setState({ router: Number(event.target.value), event: null })}>
            {devices.map(device => <option key={device.id} value={device.id}>{device.name}</option>)}
          </select>
        </label>
        <label>查看状态
          <select aria-label="路由表历史" value={historic?.id ?? ''} onChange={event => useWorkspace.setState({ event: event.target.value ? Number(event.target.value) : null })}>
            <option value="">当前路由表</option>
            {history.slice().reverse().map(event => (
              <option key={event.id} value={event.id}>{seconds(event.time)} s · 事件 #{event.id}</option>
            ))}
          </select>
        </label>
      </div>
      <div className="table-wrap">
        <table aria-label="路由表">
          <thead><tr><th>目的网段</th><th>下一跳</th><th>出接口</th><th>度量</th><th>来源</th><th>更新时间</th><th>状态</th></tr></thead>
          <tbody>
            {routes.map(route => {
              const change = changes.get(route.network)
              return (
                <tr key={route.network} className={change && 'route-' + change}>
                  <td className="mono">{route.network}</td><td className="mono">{route.nextHop ?? '直连'}</td>
                  <td className="mono">{view.topology.interfaces[route.interface]?.address ?? '—'}</td>
                  <td className="mono">{route.metric}</td><td>{route.source === 'direct' ? '直连' : 'RIPv2'}</td>
                  <td className="mono">{seconds(route.updatedAt)} s</td><td>{change ? marks[change] : route.valid ? '有效' : '不可达'}</td>
                </tr>
              )
            })}
          </tbody>
        </table>
      </div>
    </>
  )
}

function EventsPanel({ view }: { view: View }) {
  const [filter, setFilter] = useState('all')
  function matches(event: TraceEvent) {
    switch (filter) {
    case 'chat': return event.message !== 0 || event.packetKind === 'chat'
    case 'forward': return event.type === 'PACKET_FORWARD'
    case 'rip': return event.type === 'RIP_UPDATE_SEND' || event.type === 'RIP_UPDATE_RECEIVE'
    case 'routes': return event.type === 'ROUTE_TABLE_CHANGED'
    case 'link': return event.type === 'LINK_UP' || event.type === 'LINK_DOWN'
    case 'drop': return event.type === 'PACKET_DROP'
    default: return true
    }
  }
  const events = view.events.filter(matches).reverse()
  return (
    <>
      <div className="selection-bar">
        <label>事件筛选
          <select aria-label="事件筛选" value={filter} onChange={event => setFilter(event.target.value)}>
            <option value="all">全部事件</option><option value="chat">聊天通信</option>
            <option value="forward">逐跳转发</option><option value="rip">RIP 通告</option>
            <option value="routes">路由变化</option><option value="link">链路变更</option><option value="drop">丢弃</option>
          </select>
        </label>
        <span>{events.length} 条</span>
      </div>
      {events.length ? <div className="event-list" aria-label="仿真事件">
        {events.map(event => (
          <button className="event-row" key={event.id} onClick={() => {
            if (event.type === 'ROUTE_TABLE_CHANGED' && event.source !== null) {
              useWorkspace.setState({ panel: 'routes', router: event.source, event: event.id })
            } else {
              useWorkspace.setState({ panel: 'packet', event: event.id, ...(event.message ? { message: event.message } : {}) })
            }
          }}>
            <span className="mono">{seconds(event.time)} s</span>
            <strong>{eventLabel[event.type]}{event.layer && event.type.startsWith('LAYER_') ? ' · ' + layerLabel[event.layer] : ''}</strong>
            <span>{eventLocation(view, event)}</span>
            <span>{event.detail}</span>
            <span className="mono">#{event.id}</span>
          </button>
        ))}
      </div> : <div className="empty-panel">当前筛选下没有事件。</div>}
    </>
  )
}

function DevicePanel({ view }: { view: View }) {
  const device = useWorkspace(store => store.device)
  const selected = view.topology.devices[device]
  const state = view.state.devices[device]
  const interfaces = view.topology.interfaces.filter(port => port.device === device)
  return (
    <>
      <div className="selection-bar">
        <label>设备 <select aria-label="设备" value={device} onChange={event => useWorkspace.setState({ device: Number(event.target.value) })}>
          {view.topology.devices.map(item => <option key={item.id} value={item.id}>{item.name}</option>)}
        </select></label>
        {selected.kind === 'host'
          ? <span className="mono">GW {selected.gateway} · TCP {selected.port} · Seq {state.sequence} · Ack {state.acknowledgment}</span>
          : <button className="button subtle small" onClick={() => useWorkspace.setState({ panel: 'routes', router: device, event: null })}>查看路由表</button>}
      </div>
      <div className="table-wrap">
        <table aria-label="接口配置">
          <thead><tr><th>接口</th><th>IPv4</th><th>网段</th><th>MAC</th><th>MTU</th><th>状态</th></tr></thead>
          <tbody>{interfaces.map(port => (
            <tr key={port.id}><td className="mono">if{port.id}</td><td className="mono">{port.address}</td>
              <td className="mono">{port.network}</td><td className="mono">{port.mac}</td>
              <td className="mono">{port.mtu}</td><td>{view.state.linkUp[port.link] ? '连通' : '断开'}</td></tr>
          ))}</tbody>
        </table>
      </div>
    </>
  )
}
