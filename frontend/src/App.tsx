import { Chat } from './Chat'
import { Inspector } from './Inspector'
import { Topology } from './Topology'
import { seconds } from './netlab'
import { useSimulation, useWorkspace } from './simulation'

export function App() {
  const simulation = useSimulation()
  const { view, error, playing, setPlaying, speed, setSpeed } = simulation
  const selectedMessage = useWorkspace(store => store.message)
  const messages = view?.state.messages ?? []
  const currentMessage = messages.find(message => message.id === selectedMessage) ?? messages.at(-1)

  return (
    <>
      <header className="app-bar">
        <div className="app-bar-inner">
          <div className="brand"><span className="brand-icon" aria-hidden="true"><i /><i /><i /></span><strong>NetLab</strong></div>
          <div className="brand-divider" /><span className="app-name">网络协议仿真</span>
          <div className="clock">
            <span className={'status-dot' + (playing ? ' running' : '')} />
            <span>{view ? (playing ? '运行中' : '已暂停') : '引擎'}</span>
            <span className="clock-time"><span>虚拟时间</span><b data-testid="virtual-time">{seconds(view?.state.time ?? 0)} s</b></span>
          </div>
        </div>
      </header>
      <main className="workspace">
        <div className="workspace-head">
          <div><p className="eyeline">计算机网络课程设计</p><h1>网络仿真实验台</h1></div>
          {view && (
            <div className="controls" aria-label="仿真控制">
              <button className="button primary" onClick={() => setPlaying(!playing)}>
                <span aria-hidden="true">{playing ? 'Ⅱ' : '▶'}</span>{playing ? '暂停' : '播放'}
              </button>
              <button className="button" onClick={simulation.step}>单步</button>
              <button className="button" onClick={simulation.advance}>推进 8 秒</button>
              <label className="speed"><span>速度</span>
                <select value={speed} aria-label="播放速度" onChange={event => setSpeed(Number(event.target.value))}>
                  {[1, 2, 4, 8, 16].map(value => <option key={value} value={value}>{value}×</option>)}
                </select>
              </label>
              <button className="button subtle" onClick={simulation.reset}>重置</button>
            </div>
          )}
        </div>
        {error && <div className="notice" role="alert">{error}</div>}
        {view ? (
          <>
            <div className="top-workspace">
              <Topology view={view} message={currentMessage} setLink={simulation.setLink} />
              <Chat view={view} send={simulation.send} />
            </div>
            <Inspector view={view} detail={simulation.detail} message={currentMessage} />
          </>
        ) : !error && <div className="surface loading" role="status">正在加载 C++ 仿真引擎…</div>}
      </main>
    </>
  )
}
