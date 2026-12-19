import test from 'node:test'
import assert from 'node:assert/strict'
import { createProvisioner } from './provisioner.js'

test('local provisioning bridge serves a token-scoped Web Bluetooth page and never echoes Wi-Fi credentials', async t => {
  const provisioner = createProvisioner()
  t.after(async () => { await provisioner.stop() })
  const { url } = await provisioner.start()
  assert.match(url, /^http:\/\/127\.0\.0\.1:\d+\/ai-passport-ble\/[a-f0-9]{48}\/$/)
  const origin = new URL(url).origin
  const path = new URL(url).pathname
  const page = await fetch(url)
  assert.equal(page.status, 200)
  assert.match(page.headers.get('content-security-policy') || '', /default-src 'self'/)
  assert.match(await page.text(), /data-token="[a-f0-9]{48}"/)
  const script = await fetch(url + 'page.js')
  assert.equal(script.status, 200)
  assert.match(await script.text(), /navigator\.bluetooth/)
  assert.equal((await fetch(origin + '/ai-passport-ble/wrong/')).status, 404)

  const api = async (action, body, base = url) => fetch(base + 'api/' + action, {
    method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body),
  })
  assert.equal((await api('begin', {}, origin + '/ai-passport-ble/wrong/')).status, 404)
  const missing = await api('begin', { ssid: '', password: '' })
  assert.equal(missing.status, 400)
  assert.match((await missing.json()).error, /Wi-Fi 名称/)
  const password = 'a-private-wifi-password-for-test'
  const started = await api('begin', { ssid: 'Office-2.4G', password })
  assert.equal(started.status, 200)
  const startedText = await started.text()
  const payload = JSON.parse(startedText)
  assert.equal(payload.ok, true)
  assert.equal(payload.state, 'negotiating')
  assert.ok(payload.frames.length > 2)
  assert.equal(startedText.includes(password), false)
  assert.equal(startedText.includes('Office-2.4G'), false)
  assert.equal(JSON.stringify(provisioner.status()).includes(password), false)
  assert.equal(provisioner.status().result, null)

  const conflict = await api('begin', { ssid: 'Another', password: 'secret' })
  assert.equal(conflict.status, 409)
  const badNotification = await api('notification', { data: Buffer.from([0x01, 0, 99, 0]).toString('base64') })
  assert.equal(badNotification.status, 200)
  const bad = await badNotification.json()
  assert.equal(bad.state, 'error')
  assert.match(bad.error, /序号/)
  assert.equal(provisioner.status().result.state, 'error')
  assert.equal(JSON.stringify(provisioner.status()).includes(password), false)
})
