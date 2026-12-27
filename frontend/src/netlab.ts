export type Layer = 'application' | 'transport' | 'network' | 'ethernet' | 'physical'
export type EventKind = 'MESSAGE_SEND' | 'LAYER_ENCAPSULATION' | 'FRAME_TRANSMIT'
  | 'FRAME_RECEIVE' | 'LAYER_DECAPSULATION' | 'ROUTE_LOOKUP' | 'PACKET_FORWARD' | 'PACKET_DROP'
  | 'RIP_UPDATE_SEND' | 'RIP_UPDATE_RECEIVE' | 'ROUTE_TABLE_CHANGED' | 'LINK_DOWN' | 'LINK_UP'
  | 'MESSAGE_DELIVERED' | 'TCP_RETRANSMIT' | 'TCP_ACK'

export const eventLabel: Record<EventKind, string> = {
  MESSAGE_SEND: '提交消息',
  LAYER_ENCAPSULATION: '封装',
  FRAME_TRANSMIT: '发送比特流',
  FRAME_RECEIVE: '接收比特流',
  LAYER_DECAPSULATION: '解封装',
  ROUTE_LOOKUP: '查询路由',
  PACKET_FORWARD: '逐跳转发',
  PACKET_DROP: '丢弃报文',
  RIP_UPDATE_SEND: '发送 RIP 通告',
  RIP_UPDATE_RECEIVE: '接收 RIP 通告',
  ROUTE_TABLE_CHANGED: '路由表变化',
  LINK_DOWN: '断开链路',
  LINK_UP: '恢复链路',
  MESSAGE_DELIVERED: '恢复消息',
  TCP_RETRANSMIT: 'TCP 重传',
  TCP_ACK: '接收 TCP 确认',
}

export const layerLabel: Record<Layer, string> = {
  application: '应用层',
  transport: '运输层',
  network: '网络层',
  ethernet: '数据链路层',
  physical: '物理层',
}

export interface Device {
  id: number
  name: string
  kind: 'host' | 'router'
  gateway?: string
  port?: number
}

export interface Link {
  id: number
  source: number
  target: number
  bandwidth: number
  delay: number
}

export interface Interface {
  id: number
  device: number
  link: number
  address: string
  network: string
  mac: string
  mtu: number
}

export interface Topology {
  devices: Device[]
  links: Link[]
  interfaces: Interface[]
}

export interface Route {
  network: string
  nextHop: string | null
  interface: number
  metric: number
  source: 'direct' | 'rip'
  valid: boolean
  updatedAt: number
}

export interface Message {
  id: number
  source: number
  target: number
  text: string
  received: string
  status: 'queued' | 'inFlight' | 'delivered' | 'dropped' | 'retrying'
  attempts: number
  reason: string
  path: number[]
  event: number
}

export interface SimulationState {
  time: number
  linkUp: boolean[]
  devices: { sequence?: number; acknowledgment?: number; routes?: Route[] }[]
  messages: Message[]
}

export interface TraceEvent {
  id: number
  time: number
  type: EventKind
  source: number | null
  target: number | null
  interface: number | null
  link: number | null
  message: number
  attempt: number
  layer: Layer | null
  detail: string
  packetKind: 'chat' | 'rip' | null
}

export interface Field {
  name: string
  offset: number
  length: number
  value: string
  description: string
  origin: string
}

export interface PacketLayer {
  layer: Layer
  bytes: Uint8Array
  bits?: string
  fields: Field[]
}

export interface EventDetail extends TraceEvent {
  layers: PacketLayer[] | null
  before: PacketLayer[] | null
  routes: Route[]
  changes: { network: string; kind: 'added' | 'changed' | 'invalidated' | 'removed' }[]
}

export interface WasmEngine {
  reset(): void
  step(): boolean
  advance(duration: number, budget: number): number
  send(source: number, target: number, text: string): number
  setLink(id: number, up: boolean): void
  topology(): Topology
  state(): SimulationState
  eventsAfter(cursor: number): TraceEvent[]
  eventDetail(id: number): EventDetail | null
  delete(): void
}

interface WasmModule {
  Simulation: new () => WasmEngine
}

export async function createSimulation(): Promise<WasmEngine> {
  const root = new URL(import.meta.env.BASE_URL, document.baseURI)
  const path = new URL('wasm/netlab.mjs', root).href
  const { default: load } = await import(/* @vite-ignore */ path) as { default: () => Promise<WasmModule> }
  const module = await load()
  return new module.Simulation()
}

export function seconds(time: number): string {
  return (time / 1_000_000).toFixed(3)
}

export function hexByte(byte: number): string {
  return byte.toString(16).toUpperCase().padStart(2, '0')
}

export function fieldContainsByte(field: Field | undefined, byte: number): boolean {
  return Boolean(field && field.length > 0 && byte * 8 < field.offset + field.length && byte * 8 + 8 > field.offset)
}

export function pathNames(topology: Topology, message: Message): string[] {
  let current = message.source
  const names = [topology.devices[current].name]
  for (const id of message.path) {
    const link = topology.links[id]
    current = link.source === current ? link.target : link.source
    names.push(topology.devices[current].name)
  }
  return names
}

export function routerLinkOnPath(topology: Topology, state: SimulationState, message?: Message): Link | undefined {
  return message?.path.map(id => topology.links[id]).find(link => (
    state.linkUp[link.id] &&
    topology.devices[link.source].kind === 'router' &&
    topology.devices[link.target].kind === 'router'
  ))
}
