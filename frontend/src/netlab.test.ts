import { describe, expect, it } from 'vitest'
import { fieldContainsByte, hexByte, pathNames, routerLinkOnPath } from './netlab'
import type { Field, Message, SimulationState, Topology } from './netlab'

const topology: Topology = {
  devices: [
    { id: 0, name: 'H1', kind: 'host' }, { id: 1, name: 'A', kind: 'router' },
    { id: 2, name: 'C', kind: 'router' }, { id: 3, name: 'H2', kind: 'host' },
  ],
  links: [
    { id: 0, source: 0, target: 1, bandwidth: 100_000_000, delay: 1_000 },
    { id: 1, source: 1, target: 2, bandwidth: 100_000_000, delay: 1_000 },
    { id: 2, source: 2, target: 3, bandwidth: 100_000_000, delay: 1_000 },
  ],
  interfaces: [],
}

const message: Message = {
  id: 1, source: 3, target: 0, text: '收到', received: '收到', status: 'delivered',
  reason: '', attempts: 1, path: [2, 1, 0], event: 32,
}

describe('examining the simulation records', () => {
  it('highlights every byte overlapped by a field', () => {
    const field: Field = { name: 'Flags', offset: 6, length: 5, value: '3', description: '', origin: '' }
    expect(fieldContainsByte(field, 0)).toBe(true)
    expect(fieldContainsByte(field, 1)).toBe(true)
    expect(fieldContainsByte(field, 2)).toBe(false)
    expect(fieldContainsByte({ ...field, length: 0 }, 0)).toBe(false)
    expect(hexByte(10)).toBe('0A')
  })

  it('displays a recorded path in the message direction', () => {
    expect(pathNames(topology, message)).toEqual(['H2', 'C', 'A', 'H1'])
  })

  it('selects only a connected router link from the recorded path', () => {
    const state: SimulationState = { linkUp: [true, true, true], time: 0, devices: [], messages: [message] }
    expect(routerLinkOnPath(topology, state, message)?.id).toBe(1)
    expect(routerLinkOnPath(topology, { ...state, linkUp: [true, false, true] }, message)).toBeUndefined()
  })
})
