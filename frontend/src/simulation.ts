import { useCallback, useEffect, useRef, useState } from 'react'
import { create } from 'zustand'
import { createSimulation } from './netlab'
import type { SimulationState, Topology, TraceEvent, WasmEngine } from './netlab'

export type Panel = 'packet' | 'routes' | 'events' | 'device'

interface Workspace {
  panel: Panel
  event: number | null
  chat: number
  device: number
  router: number
  link: number | null
  message: number | null
}

export const useWorkspace = create<Workspace>(() => ({
  panel: 'packet',
  event: null,
  chat: 0,
  device: 1,
  router: 1,
  link: null,
  message: null,
}))

export interface View {
  topology: Topology
  state: SimulationState
  events: TraceEvent[]
  flight: TraceEvent | undefined
}

export function useSimulation() {
  const engine = useRef<WasmEngine | null>(null)
  const topology = useRef<Topology | null>(null)
  const cursor = useRef(0)
  const [view, setView] = useState<View | null>(null)
  const [error, setError] = useState('')
  const [playing, setPlaying] = useState(false)
  const [speed, setSpeed] = useState(2)

  const refresh = useCallback((reset = false) => {
    if (!engine.current || !topology.current) return
    const state = engine.current.state()
    const currentTopology = topology.current
    const batch = engine.current.eventsAfter(reset ? 0 : cursor.current)
    cursor.current = batch.at(-1)?.id ?? (reset ? 0 : cursor.current)
    const flight = batch.findLast(event => event.type === 'FRAME_TRANSMIT' && event.message !== 0)
      ?? batch.findLast(event => event.type === 'FRAME_TRANSMIT')
    setView(old => ({
      topology: currentTopology,
      state,
      events: (reset ? batch : [...(old?.events ?? []), ...batch]).slice(-4096),
      flight: flight ?? (reset ? undefined : old?.flight),
    }))
  }, [])

  useEffect(() => {
    let active = true
    createSimulation().then(instance => {
      if (!active) {
        instance.delete()
        return
      }
      engine.current = instance
      topology.current = instance.topology()
      refresh(true)
    }).catch(() => {
      if (active) setError('无法加载仿真引擎。请按 README 构建 WebAssembly 模块。')
    })
    return () => {
      active = false
      engine.current?.delete()
      engine.current = null
    }
  }, [refresh])

  const run = useCallback((action: (instance: WasmEngine) => void, reset = false) => {
    if (!engine.current) return
    try {
      action(engine.current)
      refresh(reset)
      setError('')
    } catch (error) {
      setPlaying(false)
      setError(error instanceof Error ? error.message : '仿真操作失败')
    }
  }, [refresh])

  useEffect(() => {
    if (!playing) return
    const timer = window.setInterval(() => {
      run(instance => {
        for (let step = 0; step < speed; step++) instance.step()
      })
    }, 90)
    return () => window.clearInterval(timer)
  }, [playing, run, speed])

  const detail = useCallback((id: number) => engine.current?.eventDetail(id) ?? null, [])

  return {
    view, error, playing, setPlaying, speed, setSpeed,
    detail,
    step: () => {
      setPlaying(false)
      run(instance => { instance.step() })
    },
    advance: () => {
      setPlaying(false)
      run(instance => { instance.advance(8_000_000, 20_000) })
    },
    reset: () => {
      setPlaying(false)
      useWorkspace.setState({ event: null, message: null, link: null })
      run(instance => instance.reset(), true)
    },
    send: (source: number, target: number, text: string) => run(instance => {
      const message = instance.send(source, target, text)
      useWorkspace.setState({ message, event: null, panel: 'packet' })
    }),
    setLink: (id: number, up: boolean) => run(instance => instance.setLink(id, up)),
  }
}

export type Simulation = ReturnType<typeof useSimulation>
