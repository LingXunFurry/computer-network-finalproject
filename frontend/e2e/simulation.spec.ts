import { expect, test } from '@playwright/test'
import type { Page } from '@playwright/test'

const advance = (page: Page) => page.getByRole('button', { name: '推进 8 秒' }).click()

async function send(page: Page, text: string) {
  const terminal = page.getByRole('region', { name: '聊天终端' })
  await terminal.getByRole('textbox', { name: '聊天消息' }).fill(text)
  await terminal.getByRole('button', { name: '发送', exact: true }).click()
  await expect(terminal.getByText('已排队').last()).toBeVisible()
}

test('runs the real WASM simulation and inspects IPv4 bytes', async ({ page }) => {
  const errors: string[] = []
  page.on('pageerror', error => errors.push(error.message))
  await page.goto('/')
  await expect(page.getByRole('heading', { name: '网络拓扑' })).toBeVisible()
  await expect(page.getByTestId('virtual-time')).toHaveText('0.000 s')
  await page.getByRole('tab', { name: '路由表' }).click()
  await expect(page.getByRole('row', { name: /192\.168\.1\.0\/24/ })).toBeVisible()
  await advance(page)
  await expect(page.getByRole('row', { name: /192\.168\.2\.0\/24/ })).toBeVisible()

  await send(page, '您好，CQUer')
  await page.getByRole('button', { name: '单步', exact: true }).click()
  await expect(page.getByText('传输中', { exact: true })).toBeVisible()
  await advance(page)
  await expect(page.getByTestId('actual-path')).toHaveText(/^H1 → A → [BC] → E → H2$/)
  await expect(page.getByText('已送达', { exact: true })).toBeVisible()

  await page.getByRole('tab', { name: '事件日志' }).click()
  await page.getByLabel('事件筛选').selectOption('forward')
  await page.getByRole('button', { name: /逐跳转发/ }).first().click()
  await page.getByRole('button', { name: 'TTL', exact: true }).click()
  await expect(page.getByTestId('field-description')).toContainText('位偏移 64')
  await expect(page.locator('.highlight-byte')).toHaveCount(1)
  await expect(page.getByRole('columnheader', { name: '转发前' })).toBeVisible()

  await page.getByRole('button', { name: 'H2', exact: true }).click()
  await expect(page.getByRole('region', { name: '聊天终端' }).getByText('您好，CQUer')).toBeVisible()
  await send(page, '收到，H1')
  await advance(page)
  await expect(page.getByTestId('actual-path')).toHaveText(/^H2 → E → [BC] → A → H1$/)
  expect(errors).toEqual([])
})

test('cuts a recorded router link and converges on another shortest path', async ({ page }) => {
  await page.goto('/')
  await expect(page.getByRole('heading', { name: '网络拓扑' })).toBeVisible()
  await advance(page)
  await send(page, '故障前')
  await advance(page)
  const actualPath = page.getByTestId('actual-path')
  await expect(actualPath).toHaveText(/^H1 → A → [BC] → E → H2$/)
  const original = await actualPath.innerText()

  await page.getByRole('button', { name: '断开路径链路' }).click()
  const edge = page.getByLabel('链路', { exact: true }).locator('option:checked')
  await expect(edge).toHaveText(original.includes('A → B') ? 'A — B · 断开' : 'A — C · 断开')
  await advance(page)
  await send(page, '重收敛后')
  await advance(page)
  await expect(actualPath).toHaveText(/^H1 → A → [BC] → E → H2$/)
  await expect(actualPath).not.toHaveText(original)
  await expect(page.getByText('已送达', { exact: true })).toHaveCount(2)

  await page.getByRole('button', { name: '恢复所选' }).click()
  await advance(page)
  await page.getByRole('tab', { name: '路由表' }).click()
  const time = await page.getByTestId('virtual-time').innerText()
  await page.getByLabel('路由表历史').selectOption({ index: 1 })
  await expect(page.getByTestId('virtual-time')).toHaveText(time)
  await page.getByRole('button', { name: '重置', exact: true }).click()
  await expect(page.getByTestId('virtual-time')).toHaveText('0.000 s')
  await expect(page.getByText('已送达', { exact: true })).toHaveCount(0)
})

test('delivers queued messages after routing returns without resetting TCP', async ({ page }) => {
  await page.goto('/')
  await expect(page.getByRole('heading', { name: '网络拓扑' })).toBeVisible()
  await advance(page)
  const link = page.getByLabel('链路', { exact: true })
  for (const label of ['A — B · 连通', 'A — C · 连通']) {
    await link.selectOption({ label })
    await page.getByRole('button', { name: '断开所选' }).click()
  }
  await advance(page)
  await send(page, '🙂')
  await send(page, '还在吗')
  await advance(page)
  await expect(page.getByText('等待重传', { exact: true })).toHaveCount(1)
  await expect(page.getByText('已排队', { exact: true })).toHaveCount(1)

  await page.getByRole('button', { name: '恢复所选' }).click()
  await send(page, '你好')
  await advance(page)
  await expect(page.getByText('已送达', { exact: true })).toHaveCount(3)
  await page.getByRole('button', { name: 'H2', exact: true }).click()
  const terminal = page.getByRole('region', { name: '聊天终端' })
  await expect(terminal.locator('.bubble')).toHaveText(['🙂', '还在吗', '你好'])
  await expect(page.getByTestId('actual-path')).toHaveText('H1 → A → C → E → H2')
})
