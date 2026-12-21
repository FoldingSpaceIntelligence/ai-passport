/**
 * DSH host plugin for the AI Passport badge companion.
 *
 * It keeps the gateway enrollment flow and the passport bearer on the Host.
 * The browser only receives sanitized status, one-time enrollment material
 * that the owner requested, and notification contents the badge is allowed
 * to read.
 */
import { createAiPassport, errorMessage } from './passport.js'
import { createProvisioner } from './provisioner.js'
import { createNativeBle } from './native-ble.js'
import { createPersonalization } from './personalization.js'
import { randomUUID } from 'node:crypto'
import manifest from './package.json' with { type: 'json' }
import {
  checkForUpdate, resolveUpdateOptions, summarizeUpdateResult, writeUpdateStatus,
  readUpdateStatus,
} from './updater.js'

export const name = 'ai-passport'
export const inject = ['webServer']

function sendJson(response, status, body) {
  if (response.headersSent || response.writableEnded || response.destroyed) return
  try {
    response.writeHead(status, { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store' })
    response.end(JSON.stringify(body))
  } catch { /* the client may have disconnected while this plugin reloads */ }
}

async function readJsonBody(request, limit = 32 * 1024) {
  const chunks = []
  let total = 0
  for await (const chunk of request) {
    total += chunk.length
    if (total > limit) throw new Error('request body too large')
    chunks.push(chunk)
  }
  if (!chunks.length) return {}
  const value = JSON.parse(Buffer.concat(chunks).toString('utf8'))
  if (!value || typeof value !== 'object' || Array.isArray(value)) throw new Error('invalid request body')
  return value
}

export function apply(ctx, config = {}) {
  const companion = createAiPassport({ config })
  const provisioner = createProvisioner()
  const nativeBle = createNativeBle({ config })
  const personalization = createPersonalization({ config })
  const updateOptions = resolveUpdateOptions(config)
  let updateInFlight = false
  const isOwner = peer => peer?.principal?.kind === 'owner'
  ctx.effect(() => () => { void provisioner.stop() }, 'ai-passport: stop local BLE provisioner')
  ctx.effect(() => () => { void nativeBle.stop() }, 'ai-passport: stop native BLE helper')
  ctx.effect(() => () => personalization.dispose(), 'ai-passport: stop profile firmware build/flash')

  ctx.effect(() => ctx.webServer.register({
    kind: 'exact', auth: 'required', path: '/ai-passport/status',
    handler: async (request, response, peer) => {
      if (!isOwner(peer)) return sendJson(response, 403, { ok: false, error: 'owner access required' })
      if (request.method !== 'GET') return sendJson(response, 405, { ok: false, error: 'method not allowed' })
      return sendJson(response, 200, {
        ok: true, pluginVersion: manifest.version,
        update: readUpdateStatus(updateOptions.statusFile),
        ble: provisioner.status(),
        nativeBle: nativeBle.status(),
        personalization: personalization.status(),
        ...companion.status(),
      })
    },
  }), 'ai-passport: status')

  ctx.effect(() => ctx.webServer.register({
    kind: 'exact', auth: 'required', path: '/ai-passport/update-check',
    handler: async (request, response, peer) => {
      if (!isOwner(peer)) return sendJson(response, 403, { ok: false, error: 'owner access required' })
      if (request.method !== 'GET') return sendJson(response, 405, { ok: false, error: 'method not allowed' })
      try {
        const result = await checkForUpdate({
          name: manifest.name, currentVersion: manifest.version, options: updateOptions, manager: ctx.get('pluginManager'),
        })
        return sendJson(response, 200, result)
      } catch (error) {
        return sendJson(response, 200, { ok: false, error: errorMessage(error), code: error?.code || 'update-check-failed' })
      }
    },
  }), 'ai-passport: GET /ai-passport/update-check')

  ctx.effect(() => ctx.webServer.register({
    kind: 'exact', auth: 'required', path: '/ai-passport/update',
    handler: async (request, response, peer) => {
      if (!isOwner(peer)) return sendJson(response, 403, { ok: false, error: 'owner access required' })
      if (request.method !== 'POST') return sendJson(response, 405, { ok: false, error: 'method not allowed' })
      if (updateInFlight) return sendJson(response, 409, { ok: false, error: '更新正在进行中，请稍候。' })
      updateInFlight = true
      let from = manifest.version
      let target = ''
      try {
        const body = await readJsonBody(request)
        const requested = typeof body?.version === 'string' ? body.version.trim() : ''
        const manager = ctx.get('pluginManager')
        const checked = await checkForUpdate({ name: manifest.name, currentVersion: manifest.version, options: updateOptions, manager })
        from = checked.current
        target = checked.latest
        if (!checked.hasUpdate) return sendJson(response, 200, { ok: true, upToDate: true, current: from, latest: checked.latest })
        if (!checked.canUpdate) return sendJson(response, 409, { ok: false, error: '当前安装方式不支持内置更新。', reasonCode: checked.reasonCode, detail: checked.detail || '' })
        if (requested && requested !== checked.latest) return sendJson(response, 409, { ok: false, error: '更新索引已变化，请重新检查更新。' })
        writeUpdateStatus(updateOptions.statusFile, { phase: 'updating', from, to: target, startedAt: new Date().toISOString() })
        const result = await manager.updateBundle(manifest.name, target, {
          spec: checked.spec,
          requestId: `ai-passport-update-${randomUUID()}`,
        })
        const summary = summarizeUpdateResult(result)
        writeUpdateStatus(updateOptions.statusFile, {
          phase: summary.ok ? (summary.restartRequired ? 'restart-required' : 'updated') : 'failed',
          from: summary.from || from, to: summary.to || target, step: summary.step, application: summary.application,
          restartRequired: summary.restartRequired, restored: summary.restored,
          message: summary.message || '', finishedAt: new Date().toISOString(),
        })
        ctx.logger?.[summary.ok ? 'info' : 'warn']?.('ai-passport: update result', summary.application, summary.message)
        return sendJson(response, 200, { ...summary, ok: summary.ok, current: from, latest: target })
      } catch (error) {
        writeUpdateStatus(updateOptions.statusFile, { phase: 'failed', from, to: target, message: errorMessage(error), finishedAt: new Date().toISOString() })
        ctx.logger?.warn?.('ai-passport: update failed', errorMessage(error))
        return sendJson(response, 400, { ok: false, error: errorMessage(error), code: error?.code || 'update-failed' })
      } finally {
        updateInFlight = false
      }
    },
  }), 'ai-passport: POST /ai-passport/update')

  ctx.effect(() => ctx.webServer.register({
    kind: 'exact', auth: 'required', path: '/ai-passport/action',
    handler: async (request, response, peer) => {
      if (!isOwner(peer)) return sendJson(response, 403, { ok: false, error: 'owner access required' })
      if (request.method !== 'POST') return sendJson(response, 405, { ok: false, error: 'method not allowed' })
      try {
        const body = await readJsonBody(request)
        const action = String(body.action || '')
        if (action === 'create-enrollment-code') return sendJson(response, 200, { ok: true, ...await companion.createEnrollmentCode(body) })
        if (action === 'start-enrollment') return sendJson(response, 200, { ok: true, ...await companion.beginEnrollment(body) })
        if (action === 'poll-enrollment') return sendJson(response, 200, { ok: true, ...await companion.pollEnrollment() })
        if (action === 'cancel-enrollment') return sendJson(response, 200, { ok: true, ...companion.cancelPending() })
        if (action === 'clear-binding') return sendJson(response, 200, { ok: true, ...companion.clearBinding() })
        if (action === 'notifications') return sendJson(response, 200, { ok: true, ...await companion.listNotifications() })
        if (action === 'ack-notification') return sendJson(response, 200, { ok: true, ...await companion.ackNotification(body.id) })
        if (action === 'start-ble-provisioner') return sendJson(response, 200, { ok: true, ...await provisioner.start() })
        if (action === 'ble-provisioner-status') return sendJson(response, 200, { ok: true, ble: provisioner.status() })
        if (action === 'native-ble-scan') return sendJson(response, 200, { ok: true, ...await nativeBle.scan(body) })
        if (action === 'native-ble-provision') return sendJson(response, 200, { ok: true, ...await nativeBle.provision(body) })
        if (action === 'save-profile') return sendJson(response, 200, { ok: true, personalization: personalization.saveProfile(body) })
        if (action === 'clear-profile-avatar') return sendJson(response, 200, { ok: true, personalization: personalization.clearAvatar() })
        if (action === 'build-profile') {
          personalization.startBuild({ hub: companion.hubDeviceConfig() })
          return sendJson(response, 200, { ok: true, personalization: personalization.status() })
        }
        if (action === 'flash-profile') {
          personalization.startFlash(body)
          return sendJson(response, 200, { ok: true, personalization: personalization.status() })
        }
        throw new Error('不支持的 AI Passport 操作')
      } catch (error) {
        return sendJson(response, 400, { ok: false, error: errorMessage(error) })
      }
    },
  }), 'ai-passport: actions')

  ctx.logger?.info?.('dsh-ai-passport ready (host companion; USB provisioning guide)')
}
