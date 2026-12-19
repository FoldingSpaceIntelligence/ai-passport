import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { Readable } from 'node:stream'
import { apply } from './index.js'

function fakeRequest(method, body) {
  const request = Readable.from(body === undefined ? [] : [Buffer.from(JSON.stringify(body))])
  request.method = method
  request.url = '/ai-passport/action'
  request.headers = { 'content-type': 'application/json' }
  return request
}

function fakeResponse() {
  return {
    headersSent: false, writableEnded: false, destroyed: false, status: 0, text: '',
    writeHead(status) { this.status = status; this.headersSent = true },
    end(body) { if (body) this.text += String(body); this.writableEnded = true },
  }
}

async function invoke(handler, method, body, peer) {
  const response = fakeResponse()
  await handler(fakeRequest(method, body), response, peer)
  return { status: response.status, json: response.text ? JSON.parse(response.text) : null }
}

test('AI Passport routes are owner-only and status is sanitized', async t => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'dsh-ai-passport-routes-'))
  t.after(() => { assert.match(path.basename(root), /^dsh-ai-passport-routes-/); fs.rmSync(root, { recursive: true, force: true }) })
  const routes = new Map()
  const ctx = {
    effect(fn) { const dispose = fn(); return () => dispose?.() },
    webServer: { register(route) { routes.set(route.path, route); return () => {} } },
    get() { return null },
    logger: { info() {}, warn() {} },
  }
  apply(ctx, {
    stateFile: path.join(root, 'state.json'),
    companyNetworksFile: path.join(root, 'missing-company-networks.json'),
    updateStatusFile: path.join(root, 'update-status.json'),
  })
  for (const routePath of ['/ai-passport/status', '/ai-passport/action', '/ai-passport/update-check', '/ai-passport/update']) {
    assert.equal(routes.has(routePath), true, routePath)
  }
  const owner = { principal: { kind: 'owner' } }, guest = { principal: { kind: 'guest' } }
  const statusHandler = routes.get('/ai-passport/status').handler
  const actionHandler = routes.get('/ai-passport/action').handler
  assert.equal((await invoke(statusHandler, 'GET', undefined, guest)).status, 403)
  assert.equal((await invoke(actionHandler, 'POST', { action: 'clear-binding' }, guest)).status, 403)
  assert.equal((await invoke(statusHandler, 'POST', undefined, owner)).status, 405)
  const status = await invoke(statusHandler, 'GET', undefined, owner)
  assert.equal(status.status, 200)
  assert.equal(status.json.ok, true)
  assert.equal(status.json.binding, null)
  assert.equal(status.json.pending, null)
  assert.equal(status.json.defaultEndpoint, 'https://context.foldingspace.tech')
  assert.equal(JSON.stringify(status.json).includes('deviceToken'), false)
  assert.match(status.json.guideUrl, /^https:\/\/ai-passport\.folotoy\.cn\//)
  assert.match(status.json.miniProgramUrl, /^weixin:\/\//)
  const unknown = await invoke(actionHandler, 'POST', { action: 'unknown' }, owner)
  assert.equal(unknown.status, 400)
  assert.match(unknown.json.error, /不支持/)
  const missingBinding = await invoke(actionHandler, 'POST', { action: 'notifications' }, owner)
  assert.equal(missingBinding.status, 400)
  assert.match(missingBinding.json.error, /尚未.*绑定/)
})
