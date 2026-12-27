import {
  Background, BaseEdge, Controls, Handle, Position, ReactFlow, getStraightPath, useNodesState,
} from '@xyflow/react'
import type { Edge, EdgeProps, Node, NodeProps } from '@xyflow/react'
import { motion } from 'motion/react'
import { useMemo } from 'react'
import { pathNames, routerLinkOnPath } from './netlab'
import type { Message, TraceEvent } from './netlab'
import { useWorkspace } from './simulation'
import type { View } from './simulation'
import '@xyflow/react/dist/style.css'

type DeviceNode = Node<{ name: string; kind: 'host' | 'router' }, 'device'>
type LinkEdge = Edge<{ up: boolean; path: boolean; flight?: TraceEvent; reverse: boolean }, 'link'>

const positions: Record<string, { x: number; y: number }> = {
  H1: { x: 22, y: 142 },
  A: { x: 160, y: 142 },
  B: { x: 317, y: 72 },
  C: { x: 317, y: 238 },
  D: { x: 474, y: 10 },
  E: { x: 565, y: 142 },
  H2: { x: 713, y: 142 },
}

function DeviceGlyph({ data, selected }: NodeProps<DeviceNode>) {
  return (
    <div className={'device-glyph ' + data.kind + (selected ? ' chosen' : '')}>
      <Handle type="target" position={Position.Left} className="hidden-handle" />
      <span className="device-symbol" aria-hidden="true">
        <span />
        {data.kind === 'router' && <span />}
      </span>
      <span className="device-text"><strong>{data.name}</strong><small>{data.kind === 'host' ? '主机' : '路由器'}</small></span>
      <Handle type="source" position={Position.Right} className="hidden-handle" />
    </div>
  )
}

function LinkLine({ id, sourceX, sourceY, targetX, targetY, selected, data }: EdgeProps<LinkEdge>) {
  const [line] = getStraightPath({ sourceX, sourceY, targetX, targetY })
  const stroke = !data?.up ? '#d16b65' : selected ? '#154ebd' : data.path ? '#2760dc' : '#a5afbf'
  const from = data?.reverse ? { cx: targetX, cy: targetY } : { cx: sourceX, cy: sourceY }
  const to = data?.reverse ? { cx: sourceX, cy: sourceY } : { cx: targetX, cy: targetY }
  return (
    <>
      <BaseEdge id={id} path={line} interactionWidth={22} style={{
        stroke, strokeWidth: selected || data?.path ? 2.8 : 1.7,
        strokeDasharray: data?.up ? undefined : '5 5',
      }} />
      {data?.up && data.flight && (
        <motion.circle key={data.flight.id} r={5} fill={data.flight.message ? '#174ab8' : '#278261'}
          stroke="#fff" strokeWidth={1.4} initial={{ ...from, opacity: 1 }}
          animate={{ ...to, opacity: [1, 1, 0] }} transition={{ duration: 0.55, ease: 'linear' }} />
      )}
    </>
  )
}

const nodeTypes = { device: DeviceGlyph }
const edgeTypes = { link: LinkLine }

interface Props {
  view: View
  message?: Message
  setLink(id: number, up: boolean): void
}

export function Topology({ view, message, setLink }: Props) {
  const { topology, state, flight } = view
  const linkChoice = useWorkspace(store => store.link)
  const [nodes, , onNodesChange] = useNodesState<DeviceNode>(
    topology.devices.map(device => ({
      id: String(device.id), type: 'device',
      position: positions[device.name] ?? { x: device.id * 128, y: 142 },
      data: { name: device.name, kind: device.kind },
      ariaLabel: device.name + (device.kind === 'host' ? ' 主机' : ' 路由器'),
    })),
  )
  const edges = useMemo<LinkEdge[]>(() => topology.links.map(link => ({
    id: String(link.id),
    type: 'link',
    source: String(link.source),
    target: String(link.target),
    selected: linkChoice === link.id,
    data: {
      up: state.linkUp[link.id],
      path: message?.path.includes(link.id) ?? false,
      flight: flight?.link === link.id ? flight : undefined,
      reverse: flight?.source === link.target,
    },
  })), [topology, state.linkUp, flight, message, linkChoice])

  const link = linkChoice === null ? undefined : topology.links[linkChoice]
  const fault = routerLinkOnPath(topology, state, message)
  const names = message ? pathNames(topology, message) : []
  const linkName = (id: number) => {
    const { source, target } = topology.links[id]
    return topology.devices[source].name + ' — ' + topology.devices[target].name
  }

  return (
    <section className="surface topology" aria-label="拓扑工作区">
      <div className="panel-head">
        <div><h2>网络拓扑</h2><p>{topology.devices.length} 台设备 · {topology.links.length} 条链路</p></div>
        <div className="legend" aria-label="拓扑图例">
          <span><i className="legend-line path-line" />实际路径</span>
          <span><i className="legend-line down-line" />已断开</span>
        </div>
      </div>
      <div className="graph">
        <ReactFlow
          nodes={nodes}
          edges={edges}
          nodeTypes={nodeTypes}
          edgeTypes={edgeTypes}
          onNodesChange={onNodesChange}
          fitView
          fitViewOptions={{ padding: 0.11, maxZoom: 1.18 }}
          minZoom={0.25}
          maxZoom={2.2}
          nodesConnectable={false}
          elementsSelectable
          deleteKeyCode={null}
          zoomOnScroll={false}
          onEdgeClick={(_, edge) => useWorkspace.setState({ link: Number(edge.id) })}
          onNodeClick={(_, node) => {
            const device = topology.devices[Number(node.id)]
            useWorkspace.setState({ device: device.id, panel: 'device', ...(device.kind === 'router' ? { router: device.id } : {}) })
          }}
        >
          <Background gap={18} size={1.2} color="#d8e0eb" />
          <Controls position="bottom-left" showInteractive={false} />
        </ReactFlow>
      </div>
      <div className="path-row">
        <span>实际路径</span>
        <strong data-testid="actual-path">{names.length > 1 ? names.join(' → ') : '等待报文传输'}</strong>
      </div>
      <div className="link-toolbar">
        <label className="link-picker">
          <span>链路</span>
          <select aria-label="链路" value={linkChoice ?? ''} onChange={event => (
            useWorkspace.setState({ link: event.target.value === '' ? null : Number(event.target.value) })
          )}>
            <option value="">选择链路</option>
            {topology.links.map(({ id }) => (
              <option key={id} value={id}>{linkName(id)} · {state.linkUp[id] ? '连通' : '断开'}</option>
            ))}
          </select>
        </label>
        <button className="button" disabled={!link} onClick={() => link && setLink(link.id, !state.linkUp[link.id])}>
          {link && !state.linkUp[link.id] ? '恢复所选' : '断开所选'}
        </button>
        <button className="button subtle" disabled={!fault} onClick={() => {
          if (fault) {
            useWorkspace.setState({ link: fault.id })
            setLink(fault.id, false)
          }
        }}>断开路径链路</button>
      </div>
    </section>
  )
}
