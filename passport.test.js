import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import http from 'node:http'
import os from 'node:os'
import path from 'node:path'
import {
  createAiPassport, discoverSerialPorts, normalizeEndpoint, suggestedDeviceId,
} from './passport.js'

const COMPANY_SECRET = 'company-token-for-test-only'
const DEVICE_SECRET = 'passport-device-token-for-test-only'

async function makeGateway() {
  let approved = false
  const calls = []
  const notifications = [
    {
      id: 'ntf_aaaaaaaa11111111', kind: 'approval', title: 'Approve demo budget', body: 'A test approval',
      refId: 'ask-demo', status: 'queued', createdAt: '2026-12-20T00:00:00.000Z', recipientMemberId: 'hum_demo',
      deliveries: [{ channel: 'dsh', status: 'queued' }, { channel: 'passport', status: 'queued', queuedAt: '2026-12-20T00:00:00.000Z', ackedAt: null }],
    },
    {
      id: 'ntf_bbbbbbbb22222222', kind: 'todo', title: 'Send a test update', body: '', refId: 'ask-demo-2',
      status: 'delivered', createdAt: '2026-12-20T00:01:00.000Z', recipientMemberId: 'hum_demo',
      deliveries: [{ channel: 'passport', status: 'delivered', queuedAt: '2026-12-20T00:01:00.000Z', deliveredAt: '2026-12-20T00:01:03.000Z', ackedAt: '2026-12-20T00:01:03.000Z' }],
    },
  ]
  const server = http.createServer(async (request, response) => {
    const chunks = []
    for await (const chunk of request) chunks.push(chunk)
    const raw = Buffer.concat(chunks).toString('utf8')
    const body = raw ? JSON.parse(raw) : {}
    const url = new URL(request.url, 'http://127.0.0.1')
    calls.push({ method: request.method, path: url.pathname, body, authorization: request.headers.authorization || '' })
    const send = (status, value) => {
      response.writeHead(status, { 'content-type': 'application/json' })
      response.end(JSON.stringify(value))
    }
    const auth = request.headers.authorization || ''
    if (url.pathname === '/v1/passport/enrollment-codes' && request.method === 'POST') {
      if (auth !== `Bearer ${COMPANY_SECRET}`) return send(401, { ok: false, error: 'company bearer required' })
      return send(200, { ok: true, code: 'enr_test_once', enrollment: { id: 'enc_test', organizationId: 'org_demo', title: body.title || '', expiresAt: '2026-12-21T00:00:00.000Z', once: true } })
    }
    if (url.pathname === '/v1/passport/enroll' && request.method === 'POST') {
      if (body.code !== 'enr_test_once') return send(410, { ok: false, error: '工牌入网码无效、已使用或已过期' })
      return send(200, { ok: true, flowId: 'flow_test_1', userCode: 'ABCD1234', verificationUrl: 'https://example.test/feishu/auth', expiresIn: 600, pollIntervalSec: 2, provider: 'feishu' })
    }
    if (url.pathname === '/v1/passport/enroll/poll' && request.method === 'GET') {
      assert.equal(url.searchParams.get('flowId'), 'flow_test_1')
      if (!approved) return send(200, { ok: true, status: 'pending', expiresIn: 590 })
      return send(200, {
        ok: true, status: 'approved', deviceToken: DEVICE_SECRET,
        device: { id: 'dev_test', deviceId: 'ai-passport-test', name: 'Test badge', ownerPersonId: 'hum_demo', organizationId: 'org_demo', status: 'active' },
        network: { id: 'net_test', name: 'Test Network' }, person: { id: 'hum_demo', name: '测试用户' },
      })
    }
    if (url.pathname === '/v1/passport/notifications' && request.method === 'GET') {
      if (auth !== `Bearer ${DEVICE_SECRET}`) return send(401, { ok: false, error: 'valid passport device token required' })
      return send(200, { ok: true, deviceId: 'ai-passport-test', notifications })
    }
    const ack = url.pathname.match(/^\/v1\/passport\/notifications\/(ntf_[a-f0-9]+)\/ack$/)
    if (ack && request.method === 'POST') {
      if (auth !== `Bearer ${DEVICE_SECRET}`) return send(401, { ok: false, error: 'valid passport device token required' })
      const item = notifications.find(entry => entry.id === ack[1])
      if (!item) return send(404, { ok: false, error: 'notification not found' })
      const delivery = item.deliveries.find(entry => entry.channel === 'passport')
      delivery.ackedAt ||= '2026-12-20T00:02:00.000Z'; delivery.status = 'delivered'
      return send(200, { ok: true, notification: item })
    }
    return send(404, { ok: false, error: 'not found' })
  })
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve))
  const address = server.address()
  return {
    endpoint: `http://127.0.0.1:${address.port}`,
    calls,
    approve() { approved = true },
    close: () => new Promise(resolve => server.close(resolve)),
  }
}

test('serial discovery only suggests USB UART ports and derives a Hub-safe device ID', () => {
  const ports = discoverSerialPorts({ platform: 'darwin', devDir: '/devices', readdirImpl: () => ['Bluetooth-Incoming-Port', 'cu.usbmodem1101', 'cu.debug-console', 'tty.usbmodem1101'] })
  assert.deepEqual(ports.map(port => port.path), ['/devices/cu.usbmodem1101'])
  assert.equal(ports[0].deviceIdHint, 'ai-passport-usbmodem1101')
  assert.equal(suggestedDeviceId('/dev/cu.usbserial-ABC123'), 'ai-passport-usbserial-abc123')
  assert.deepEqual(discoverSerialPorts({ platform: 'darwin', devDir: '/missing', readdirImpl: () => { throw new Error('ENOENT') } }), [])
})

test('gateway URLs require TLS except loopback development', () => {
  assert.equal(normalizeEndpoint('https://context.example/path/'), 'https://context.example')
  assert.equal(normalizeEndpoint('http://127.0.0.1:8787/'), 'http://127.0.0.1:8787')
  assert.throws(() => normalizeEndpoint('http://context.example'), /HTTPS/)
  assert.throws(() => normalizeEndpoint('ftp://context.example'), /HTTPS/)
  assert.throws(() => normalizeEndpoint('https://user:pass@context.example'), /用户名或密码/)
  assert.throws(() => normalizeEndpoint('not a url'), /地址无效/)
})

test('host companion completes enrollment, hides bearer tokens, lists and acknowledges notifications', async () => {
  const gateway = await makeGateway()
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai-passport-state-'))
  const stateFile = path.join(dir, 'state.json')
  const companyFile = path.join(dir, 'context-networks.json')
  fs.writeFileSync(companyFile, JSON.stringify({ version: 1, companies: {
    adminCompany: { token: COMPANY_SECRET, networkRole: 'admin', endpoint: gateway.endpoint, networkName: 'Test Network', memberName: 'Test Company' },
    memberCompany: { token: 'member-secret', networkRole: 'member', endpoint: gateway.endpoint, networkName: 'Test Network', memberName: 'Member Company' },
  } }))
  const companion = createAiPassport({
    config: { stateFile, companyNetworksFile: companyFile },
    serialReader: () => [{ path: '/dev/cu.usbmodem1101', name: 'cu.usbmodem1101', deviceIdHint: 'ai-passport-usbmodem1101' }],
  })
  try {
    const initial = companion.status()
    assert.deepEqual(initial.companyAdmins.map(entry => entry.label), ['Test Company · Test Network · 管理员'])
    assert.equal(JSON.stringify(initial).includes(COMPANY_SECRET), false)
    assert.equal(initial.binding, null)
    assert.equal(initial.ports[0].deviceIdHint, 'ai-passport-usbmodem1101')

    const issued = await companion.createEnrollmentCode({ companyId: 'adminCompany', title: '产品经理', expiresInSec: 3600 })
    assert.equal(issued.code, 'enr_test_once')
    assert.equal(issued.organizationId, 'org_demo')
    const codeCall = gateway.calls.at(-1)
    assert.equal(codeCall.authorization, `Bearer ${COMPANY_SECRET}`)
    assert.deepEqual(codeCall.body, { title: '产品经理', expiresInSec: 3600 })
    await assert.rejects(companion.createEnrollmentCode({ companyId: 'memberCompany' }), /网络管理员/)

    const started = await companion.beginEnrollment({ endpoint: gateway.endpoint, code: issued.code, deviceId: 'ai-passport-test', deviceName: 'Test badge' })
    assert.equal(started.pending.verificationUrl, 'https://example.test/feishu/auth')
    assert.equal(started.pending.userCode, 'ABCD1234')
    assert.equal(companion.status().pending.deviceId, 'ai-passport-test')
    assert.equal(fs.statSync(stateFile).mode & 0o777, 0o600)
    assert.equal(JSON.stringify(companion.status()).includes(DEVICE_SECRET), false)

    assert.equal((await companion.pollEnrollment()).status, 'pending')
    gateway.approve()
    const approved = await companion.pollEnrollment()
    assert.equal(approved.status, 'approved')
    assert.equal(approved.binding.person.name, '测试用户')
    assert.equal(approved.binding.network.name, 'Test Network')
    assert.equal(JSON.stringify(companion.status()).includes(DEVICE_SECRET), false)
    assert.deepEqual(companion.hubDeviceConfig(), { endpoint: gateway.endpoint, deviceToken: DEVICE_SECRET })
    assert.equal(fs.readFileSync(stateFile, 'utf8').includes(DEVICE_SECRET), true, 'the host stores the bearer in its private state file')
    await assert.rejects(companion.beginEnrollment({ endpoint: gateway.endpoint, code: issued.code, deviceId: 'ai-passport-other', deviceName: 'Other' }), /已绑定/)

    const listed = await companion.listNotifications()
    assert.equal(listed.notifications.length, 2)
    assert.equal(listed.unread, 1)
    assert.equal(listed.notifications[0].id, 'ntf_bbbbbbbb22222222')
    assert.equal(listed.notifications[1].kind, 'approval')
    assert.equal(gateway.calls.at(-1).authorization, `Bearer ${DEVICE_SECRET}`)

    const acknowledged = await companion.ackNotification('ntf_aaaaaaaa11111111')
    assert.equal(acknowledged.notification.acked, true)
    const afterAck = await companion.listNotifications()
    assert.equal(afterAck.unread, 0)

    const cleared = companion.clearBinding()
    assert.equal(cleared.binding, null)
    assert.equal(companion.status().binding, null)
    assert.equal(fs.existsSync(stateFile), false)
    await assert.rejects(companion.listNotifications(), /尚未.*绑定/)
  } finally {
    await gateway.close()
    fs.rmSync(dir, { recursive: true, force: true })
  }
})
