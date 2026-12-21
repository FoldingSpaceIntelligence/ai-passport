import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { spawnSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'
import {
  AVATAR_CELL_COUNT, createPersonalization, personalizationFile,
  slugifyMemberId, staticAvatarClips,
} from './personalization.js'

function fixture(t) {
  const root = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), 'dsh-ai-passport-personalize-')))
  t.after(() => fs.rmSync(root, { recursive: true, force: true }))
  const firmware = path.join(root, 'firmware')
  fs.mkdirSync(path.join(firmware, 'main', 'assets'), { recursive: true })
  fs.mkdirSync(path.join(firmware, 'main', 'fonts'), { recursive: true })
  fs.mkdirSync(path.join(firmware, 'tools'), { recursive: true })
  fs.mkdirSync(path.join(firmware, 'components', 'bsp'), { recursive: true })
  const source = path.dirname(fileURLToPath(import.meta.url))
  for (const file of ['nil_member.h', 'nil_member_catalog.c', 'nil_net.h', 'nil_ui.c']) {
    fs.copyFileSync(path.join(source, 'main', file), path.join(firmware, 'main', file))
  }
  fs.copyFileSync(path.join(source, 'main', 'assets', 'nil_avatar_clips.bin'), path.join(firmware, 'main', 'assets', 'nil_avatar_clips.bin'))
  // Only the existence of this font is checked by the personalizer; the real
  // build validates the actual glyph tables.
  fs.writeFileSync(path.join(firmware, 'main', 'fonts', 'nil_font_36.c'), '/* fixture */\n')
  fs.copyFileSync(path.join(source, 'tools', 'nil_apply_member.py'), path.join(firmware, 'tools', 'nil_apply_member.py'))
  fs.writeFileSync(path.join(firmware, 'tools', 'validate.sh'), '#!/bin/sh\n')
  for (const file of ['CMakeLists.txt', 'partitions.csv', 'sdkconfig.defaults', 'dependencies.lock']) {
    fs.writeFileSync(path.join(firmware, file), 'fixture\n')
  }
  const idfExport = path.join(root, 'esp-idf-export.sh')
  fs.writeFileSync(idfExport, '# fixture\n')
  const profile = personalizationFile({ profileFile: path.join(root, 'profile.json') })
  return { root, firmware, idfExport, profile }
}

function cells() {
  return Uint8Array.from({ length: AVATAR_CELL_COUNT }, (_, i) => (i * 7 + Math.floor(i / 64)) % 4)
}

function instrumentedRun(log, onBuild) {
  return async (command, args, options) => {
    log.push({ command, args, cwd: options.cwd, env: options.env })
    if (args[0] === 'tools/nil_apply_member.py') {
      const result = spawnSync(command, args, { cwd: options.cwd, encoding: 'utf8' })
      return { code: result.status ?? -1, stdout: result.stdout || '', stderr: result.stderr || '', signal: null, timedOut: false }
    }
    if (args[1]?.includes('tools/validate.sh --firmware')) {
      if (onBuild) await onBuild(options.cwd)
      fs.mkdirSync(path.join(options.cwd, 'build'), { recursive: true })
      fs.writeFileSync(path.join(options.cwd, 'build', 'FoloToy-AI-Passport-full.bin'), Buffer.from('merged-firmware-fixture'))
      return { code: 0, stdout: 'Firmware build: PASS\n', stderr: '', signal: null, timedOut: false }
    }
    if (args[1]?.includes('python -m esptool')) return { code: 0, stdout: 'Hash of data verified.\n', stderr: '', signal: null, timedOut: false }
    return { code: 0, stdout: '', stderr: '', signal: null, timedOut: false }
  }
}

test('profile defaults come from the checked-in member, validation rejects unsupported text and storage is private', t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
  })
  const initial = personalization.status()
  assert.equal(initial.profile.name, 'John')
  assert.equal(initial.profile.title, '空间折叠创始人｜CEO')
  assert.equal(initial.profile.saved, false)
  assert.equal(initial.capabilities.firmwareSource, true)
  assert.equal(initial.capabilities.idfExport.configured, true)
  assert.equal(JSON.stringify(initial).includes('deviceToken'), false)
  assert.throws(() => personalization.saveProfile({ name: 'Bad\nName', title: 'Role' }), /显示名/)
  assert.throws(() => personalization.saveProfile({ name: '😀', title: 'Role' }), /暂不支持/)
  assert.throws(() => personalization.saveProfile({ name: 'x'.repeat(17), title: 'Role' }), /16/)
  assert.throws(() => personalization.saveProfile({ name: '李雷', title: '岗位', avatarCells: 'not-base64' }), /头像/)
  const saved = personalization.saveProfile({ name: '李雷', title: '空间折叠产品经理', id: '' })
  assert.equal(saved.profile.id, slugifyMemberId('李雷'))
  assert.match(saved.profile.id, /^member-[0-9a-f]{8}$/)
  assert.equal(saved.profile.name, '李雷')
  assert.equal(saved.profile.saved, true)
  assert.equal(fs.statSync(profile).mode & 0o777, 0o600)
  assert.equal(personalization.status().profile.avatarCells, null)
})

test('automatic ESP-IDF lookup uses IDF_PATH when no explicit export path was saved', t => {
  const { firmware, profile, root } = fixture(t)
  const fakeIdf = path.join(root, 'detected-idf')
  fs.mkdirSync(fakeIdf)
  fs.writeFileSync(path.join(fakeIdf, 'export.sh'), '# fixture\n')
  const previous = process.env.IDF_PATH
  process.env.IDF_PATH = fakeIdf
  t.after(() => {
    if (previous === undefined) delete process.env.IDF_PATH
    else process.env.IDF_PATH = previous
  })
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, buildRoot: path.join(root, 'builds') },
  })
  const idf = personalization.status().capabilities.idfExport
  assert.equal(idf.source, 'idf-path')
  assert.equal(idf.configured, true)
  assert.equal(idf.path, path.join(fakeIdf, 'export.sh'))
})

test('avatar cells round-trip through the profile and become a valid static NAV1 clip pack', t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
  })
  const input = cells()
  const saved = personalization.saveProfile({
    name: 'John', title: '空间折叠创始人｜CEO', id: 'john', avatarCells: Buffer.from(input).toString('base64'),
  })
  assert.deepEqual(Buffer.from(saved.profile.avatarCells, 'base64'), Buffer.from(input))
  assert.equal(personalization.status().profile.avatarCells, saved.profile.avatarCells)
  assert.throws(() => personalization.saveProfile({
    name: 'John', title: 'CEO', id: 'john', avatarCells: Buffer.alloc(AVATAR_CELL_COUNT - 1).toString('base64'),
  }), /64 × 64/)
  assert.throws(() => personalization.saveProfile({
    name: 'John', title: 'CEO', id: 'john', avatarCells: Buffer.alloc(AVATAR_CELL_COUNT, 4).toString('base64'),
  }), /颜色级别/)
  const clips = staticAvatarClips(input)
  assert.equal(clips.length, 8968)
  assert.equal(clips.toString('ascii', 0, 4), 'NAV1')
  assert.equal(clips.readUInt16LE(4), 192)
  assert.equal(clips.readUInt16LE(6), 192)
  assert.equal(clips.readUInt16LE(8), 4)
  assert.equal(clips.readUInt16LE(10), 4)
  assert.equal(clips.readUInt16LE(12), 32)
  assert.equal(clips.readUInt16LE(14), 3)
  const offsetsAt = 16 + AVATAR_CELL_COUNT * 2
  for (let clip = 0; clip < 4; clip++) {
    assert.equal(clips.readUInt32LE(offsetsAt + clip * 32 * 4), 0)
    assert.equal(clips.readUInt32LE(offsetsAt + (clip * 32 + 1) * 4),
      16 + AVATAR_CELL_COUNT * 2 + 4 * 32 * 4 + clip * 31 * 2)
  }
  assert.equal(personalization.clearAvatar().profile.avatarCells, null)
})

test('a profile build uses an isolated copy and the personalised member pack; stale or unconfirmed flashes are refused', async t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  const calls = []
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
    run: instrumentedRun(calls),
    serialReader: () => [{ path: '/dev/cu.usbmodem-test', name: 'cu.usbmodem-test' }],
  })
  const input = cells()
  personalization.saveProfile({
    name: '李雷', title: '空间折叠产品经理', id: 'lilei', avatarCells: Buffer.from(input).toString('base64'),
  })
  const started = personalization.startBuild()
  assert.equal(started.build.phase, 'staging')
  await personalization.waitForBuild()
  const status = personalization.status()
  assert.equal(status.build.phase, 'ready')
  assert.equal(status.build.profileId, 'lilei')
  assert.equal(status.build.size, Buffer.byteLength('merged-firmware-fixture'))
  assert.equal(status.build.stale, false)
  const repo = path.join(root, 'builds', 'repo')
  assert.equal(fs.readFileSync(path.join(repo, 'main', 'nil_member.h'), 'utf8').includes('"李雷"'), true)
  assert.equal(fs.readFileSync(path.join(repo, 'main', 'nil_member.h'), 'utf8').includes('"空间折叠产品经理"'), true)
  assert.equal(fs.readFileSync(path.join(repo, 'main', 'nil_member.h'), 'utf8').includes('"BLUFI_lileiPassport"'), true)
  assert.equal(fs.readFileSync(path.join(repo, 'main', 'nil_member_catalog.c'), 'utf8').includes('空间折叠产品经理'), true)
  assert.deepEqual(fs.readFileSync(path.join(repo, 'main', 'assets', 'nil_avatar_clips.bin')), staticAvatarClips(input))
  assert.equal(fs.readFileSync(path.join(firmware, 'main', 'nil_member.h'), 'utf8').includes('"John"'), true, 'source checkout is untouched')
  assert.equal(fs.existsSync(path.join(repo, 'main', 'nil_secrets.h')), false)
  const buildCall = calls.find(call => call.args[1]?.includes('tools/validate.sh --firmware'))
  assert.ok(buildCall)
  assert.equal(buildCall.args[2], 'ai-passport-build')
  assert.equal(buildCall.args.at(-1), idfExport)
  assert.throws(() => personalization.startFlash({ port: '/dev/cu.usbmodem-test', confirm: false }), /明确确认/)
  assert.throws(() => personalization.startFlash({ port: '/dev/not-the-badge', confirm: true }), /不可用/)
  personalization.saveProfile({ name: '韩梅梅', title: '空间折叠AI产品经理', id: 'lilei', avatarCells: null })
  assert.equal(personalization.status().build.stale, true)
  assert.throws(() => personalization.startFlash({ port: '/dev/cu.usbmodem-test', confirm: true }), /重新生成/)
})

test('a confirmed flash of the built artifact passes the selected port and artifact to esptool', async t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  const calls = []
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
    run: instrumentedRun(calls),
    serialReader: () => [{ path: '/dev/cu.usbmodem-test', name: 'cu.usbmodem-test' }],
  })
  personalization.saveProfile({ name: 'John', title: '空间折叠创始人｜CEO', id: 'john' })
  personalization.startBuild()
  await personalization.waitForBuild()
  const started = personalization.startFlash({ port: '/dev/cu.usbmodem-test', confirm: true })
  assert.equal(started.flash.phase, 'flashing')
  await personalization.waitForFlash()
  assert.equal(personalization.status().flash.phase, 'done')
  const flashCall = calls.find(call => call.args[1]?.includes('python -m esptool'))
  assert.ok(flashCall)
  assert.match(flashCall.args[1], /python -m esptool --chip esp32c3 --port "\$2" --baud 460800 write_flash 0x0 "\$3"/)
  assert.equal(flashCall.args[4], '/dev/cu.usbmodem-test')
  assert.equal(flashCall.args[5], path.join(root, 'builds', 'repo', 'build', 'FoloToy-AI-Passport-full.bin'))
})

test('firmware copy excludes private device-token headers from the source checkout', async t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  fs.writeFileSync(path.join(firmware, 'main', 'nil_secrets.h'), '#define NIL_DEVICE_TOKEN "must-not-leak"\n')
  const calls = []
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
    run: instrumentedRun(calls),
  })
  personalization.saveProfile({ name: 'John', title: '空间折叠创始人｜CEO', id: 'john' })
  personalization.startBuild()
  await personalization.waitForBuild()
  assert.equal(fs.existsSync(path.join(root, 'builds', 'repo', 'main', 'nil_secrets.h')), false)
  assert.equal(fs.readFileSync(path.join(firmware, 'main', 'nil_secrets.h'), 'utf8').includes('must-not-leak'), true)
  assert.equal(JSON.stringify(personalization.status()).includes('must-not-leak'), false)
})

test('Context Hub device token is injected only into the isolated build header', async t => {
  const { firmware, idfExport, profile, root } = fixture(t)
  const calls = []
  const personalization = createPersonalization({
    config: { firmwareRoot: firmware, profileFile: profile, idfExport, buildRoot: path.join(root, 'builds') },
    run: instrumentedRun(calls),
  })
  personalization.saveProfile({ name: 'John', title: '空间折叠创始人｜CEO', id: 'john' })
  const token = 'psp_build_only_test_token_123456'
  personalization.startBuild({ hub: { endpoint: 'https://context.example', deviceToken: token } })
  await personalization.waitForBuild()
  assert.equal(personalization.status().build.phase, 'ready')
  const header = fs.readFileSync(path.join(root, 'builds', 'repo', 'main', 'nil_secrets.h'), 'utf8')
  assert.match(header, /#define NIL_HUB_URL "https:\/\/context\.example"/)
  assert.match(header, /#define NIL_HUB_DEVICE_TOKEN "psp_build_only_test_token_123456"/)
  assert.equal(fs.existsSync(path.join(firmware, 'main', 'nil_secrets.h')), false)
  assert.equal(JSON.stringify(personalization.status()).includes(token), false)
  assert.throws(() => personalization.startBuild({ hub: { endpoint: 'http://context.example', deviceToken: 'psp_12345678' } }), /HTTPS/)
})
