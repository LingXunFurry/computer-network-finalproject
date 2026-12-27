import { useEffect, useRef, useState } from 'react'
import type { FormEvent } from 'react'
import type { Message } from './netlab'
import { useWorkspace } from './simulation'
import type { View } from './simulation'

const statusText: Record<Message['status'], string> = {
  queued: '已排队', inFlight: '传输中', delivered: '已送达', dropped: '发送失败', retrying: '等待重传',
}

const chatError: Record<string, string> = {
  'Destination network unreachable': '路由表中没有可达路径',
  'TCP is waiting for earlier data bytes': '等待较早的 TCP 数据补齐',
  'Chat exceeds the link MTU': '消息字节数超过链路 MTU',
  'Outgoing interface is down': '发送接口已断开',
}

export function Chat({ view, send }: {
  view: View
  send(source: number, target: number, text: string): void
}) {
  const active = useWorkspace(store => store.chat)
  const [drafts, setDrafts] = useState<Record<number, string>>({})
  const history = useRef<HTMLDivElement>(null)
  const hosts = view.topology.devices.filter(device => device.kind === 'host')
  const current = hosts.find(host => host.id === active) ?? hosts[0]
  const peer = hosts.find(host => host.id !== current.id)!
  const messages = view.state.messages.filter(message => message.source === current.id ||
    (message.target === current.id && message.status === 'delivered'))
  const draft = drafts[current.id] ?? ''
  const address = view.topology.interfaces.find(port => port.device === current.id)?.address

  useEffect(() => {
    if (history.current) history.current.scrollTop = history.current.scrollHeight
  }, [active, messages.length])

  function submit(event?: FormEvent) {
    event?.preventDefault()
    if (!draft.length) return
    send(current.id, peer.id, draft)
    setDrafts(values => ({ ...values, [current.id]: '' }))
  }

  return (
    <section className="surface chat" aria-label="聊天终端">
      <div className="panel-head">
        <div><h2>聊天终端</h2><p>{address} · TCP {current.port}</p></div>
      </div>
      <div className="chat-tabs" aria-label="主机终端">
        {hosts.map(host => (
          <button key={host.id} aria-pressed={host.id === current.id} onClick={() => useWorkspace.setState({ chat: host.id })}>
            <span className="terminal-dot" />{host.name}
          </button>
        ))}
      </div>
      <div className="chat-history" ref={history} aria-live="polite">
        {messages.length === 0 && (
          <div className="chat-empty">
            <span className="chat-empty-icon" aria-hidden="true">›_</span>
            <strong>{current.name} 的会话</strong>
            <p>先推进 RIP 交换，再向 {peer.name} 发送。用播放或单步观察消息传输。</p>
          </div>
        )}
        {messages.map(message => {
          const inbound = message.source !== current.id
          return (
            <button key={message.id} className={'message ' + (inbound ? 'received' : 'sent')}
              onClick={() => useWorkspace.setState({ panel: 'packet', message: message.id, event: message.event || null })}>
              <span className="bubble">{inbound ? message.received : message.text}</span>
              <span className={'message-status ' + message.status}>
                <span>{inbound ? '来自 ' + peer.name : statusText[message.status]}</span>
                {!inbound && message.attempts > 1 && <span> · 已尝试 {message.attempts} 次</span>}
                {message.reason && <small>{chatError[message.reason] ?? message.reason}</small>}
              </span>
            </button>
          )
        })}
      </div>
      <form className="composer" onSubmit={submit}>
        <textarea aria-label="聊天消息" placeholder={'发给 ' + peer.name + '…'} rows={2}
          value={draft} onChange={event => setDrafts(values => ({ ...values, [current.id]: event.target.value }))}
          onKeyDown={event => {
            if (event.key === 'Enter' && !event.shiftKey && !event.nativeEvent.isComposing) {
              event.preventDefault()
              submit()
            }
          }} />
        <div className="composer-actions">
          <span>{new TextEncoder().encode(draft).length} UTF-8 字节</span>
          <button type="submit" className="button primary" disabled={!draft.length}>发送</button>
        </div>
      </form>
    </section>
  )
}
