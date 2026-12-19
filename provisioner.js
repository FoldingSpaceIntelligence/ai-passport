/**
 * Owner-scoped local Web Bluetooth bridge for the self-hosted provisioning UI.
 *
 * Only loopback is bound. A one-time random URL grants access to the page and
 * its JSON API. Wi-Fi credentials remain in this Host process and encrypted
 * BluFi frames; they are never persisted or sent to a third-party service.
 */
import http from 'node:http'
import crypto from 'node:crypto'
import fs from 'node:fs'
import { BlufiV1Session } from './blufi.js'

const PAGE_HTML = fs.readFileSync(new URL('./ble-provisioner.html', import.meta.url), 'utf8')
const PAGE_JS = fs.readFileSync(new URL('./ble-provisioner.js', import.meta.url), 'utf8')

function json(response, status, value) {
  if (response.writableEnded || response.destroyed) return
  response.writeHead(status, { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store' })
  response.end(JSON.stringify(value))
}

async function readJson(request) {
  let size = 0
  const chunks = []
  for await (const chunk of request) {
    size += chunk.length
    if (size > 16 * 1024) throw new Error('请求过大')
    chunks.push(chunk)
  }
  if (!chunks.length) return {}
  const parsed = JSON.parse(Buffer.concat(chunks).toString('utf8'))
  if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) throw new Error('请求格式不正确')
  return parsed
}

function encoded(frames) {
  return frames.map(frame => Buffer.from(frame).toString('base64'))
}

function message(error) { return String(error?.message || error).slice(0, 500) }

export function createProvisioner({ maxFrameBytes = 20 } = {}) {
  let server = null
  let port = 0
  let token = ''
  let session = null
  let result = null

  function snapshot(frames = []) {
    return {
      ok: true,
      state: session?.state || 'idle',
      wifi: session?.wifi || null,
      version: session?.version || null,
      networks: session?.networks || [],
      error: session?.lastError || null,
      frames: encoded(frames),
    }
  }

  function track() {
    if (!session) return
    if (['connected', 'failed', 'error'].includes(session.state)) {
      result = {
        state: session.state,
        ssid: session.wifi?.ssid || '',
        reason: session.lastError || '',
        finishedAt: new Date().toISOString(),
      }
    }
  }

  async function handle(request, response) {
    try {
      const url = new URL(request.url || '/', 'http://127.0.0.1')
      const parts = url.pathname.split('/').filter(Boolean)
      if (parts[0] !== 'ai-passport-ble' || !token || parts.length < 2) return json(response, 404, { ok: false, error: 'not found' })
      const supplied = Buffer.from(parts[1])
      const expected = Buffer.from(token)
      if (supplied.length !== expected.length || !crypto.timingSafeEqual(supplied, expected)) return json(response, 404, { ok: false, error: 'not found' })
      const rest = parts.slice(2).join('/')
      if (request.method === 'GET' && rest === '') {
        response.writeHead(200, {
          'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-store',
          'x-content-type-options': 'nosniff', 'referrer-policy': 'no-referrer',
          'content-security-policy': "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; connect-src 'self'; base-uri 'none'; form-action 'none'",
        })
        response.end(PAGE_HTML.replace('__AI_PASSPORT_BLE_TOKEN__', token))
        return
      }
      if (request.method === 'GET' && rest === 'page.js') {
        response.writeHead(200, { 'content-type': 'text/javascript; charset=utf-8', 'cache-control': 'no-store' })
        response.end(PAGE_JS)
        return
      }
      if (request.method !== 'POST' || !rest.startsWith('api/')) return json(response, 404, { ok: false, error: 'not found' })
      const body = await readJson(request)
      if (rest === 'api/begin') {
        if (session && !['connected', 'failed', 'error'].includes(session.state)) return json(response, 409, { ok: false, error: '已有进行中的配网会话' })
        const ssid = typeof body.ssid === 'string' ? body.ssid : ''
        const password = typeof body.password === 'string' ? body.password : ''
        if (!ssid || Buffer.byteLength(ssid, 'utf8') > 32) return json(response, 400, { ok: false, error: '请输入 2.4 GHz Wi-Fi 名称（最多 32 字节）' })
        try {
          session = new BlufiV1Session({ ssid, password, maxFrameBytes })
        } catch (error) { return json(response, 400, { ok: false, error: message(error) }) }
        result = null
        return json(response, 200, snapshot(session.begin()))
      }
      if (!session) return json(response, 409, { ok: false, error: '请先开始配网并连接设备' })
      if (rest === 'api/notification') {
        if (typeof body.data !== 'string' || body.data.length > 8192) return json(response, 400, { ok: false, error: '无效的蓝牙通知' })
        let frames = []
        try { frames = session.feed(Buffer.from(body.data, 'base64')) }
        catch (error) { session.state = 'error'; session.lastError = message(error) }
        track()
        return json(response, 200, snapshot(frames))
      }
      if (rest === 'api/poll') {
        const frames = session.state === 'secured' || session.state === 'connecting' ? session.requestStatus() : []
        track()
        return json(response, 200, snapshot(frames))
      }
      if (rest === 'api/scan') return json(response, 200, snapshot(session.requestWifiScan()))
      if (rest === 'api/disconnect') return json(response, 200, snapshot(session.disconnectWifi()))
      return json(response, 404, { ok: false, error: 'not found' })
    } catch (error) {
      return json(response, 400, { ok: false, error: message(error) })
    }
  }

  async function start() {
    if (!server) {
      server = http.createServer((request, response) => { void handle(request, response) })
      await new Promise((resolve, reject) => {
        server.once('error', reject)
        server.listen(0, '127.0.0.1', () => {
          server.off('error', reject)
          port = server.address().port
          resolve()
        })
      })
    }
    token = crypto.randomBytes(24).toString('hex')
    session = null
    result = null
    return { url: `http://127.0.0.1:${port}/ai-passport-ble/${token}/` }
  }

  function status() {
    return {
      available: true,
      active: Boolean(server && token),
      result: result ? { ...result } : null,
    }
  }

  async function stop() {
    session = null
    token = ''
    result = null
    const active = server
    server = null
    if (active) await new Promise(resolve => active.close(() => resolve()))
  }

  return { start, stop, status, snapshot }
}
