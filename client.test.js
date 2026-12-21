import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'

test('AI Passport panel registers in the sidebar and renders setup, pending authorization and bound notification states', async () => {
  const manifest = JSON.parse(fs.readFileSync(new URL('./package.json', import.meta.url), 'utf8'))
  assert.equal(fs.readFileSync(new URL('./client.js', import.meta.url), 'utf8').includes(`const clientVersion = '${manifest.version}'`), true)
  let module
  let stateValues = []
  let stateIndex = 0
  const react = {
    useState(initial) { const i = stateIndex++; return [i < stateValues.length ? stateValues[i] : initial, () => {}] },
    useEffect() {},
    createElement(tag, props, ...children) { return { tag, props, children } },
  }
  globalThis.window = { __ModuleLoader__: { load(value) { module = value } } }
  await import('./client.js')
  const plugin = module.factory(() => react)
  const slots = {}
  let zh
  const ctx = {
    effect(fn) { fn() },
    locale: { register(_name, data) { zh = data.zh }, bind: () => key => zh[key] || key },
    slots: { inject: (_name, fn) => fn(), register(slot, component) { slots[slot.name] = { ...slot, component } } },
  }
  plugin.apply(ctx)
  assert.equal(slots['sidebar.panellist'].id, 'ai-passport')
  assert.equal(slots['sidebar.panellist'].order, 14)
  assert.equal(slots['sidebar.panellist'].label(), 'AI Passport')
  assert.equal(typeof slots['sidebar.panellist'].component, 'function')
  assert.equal(slots.main.key, 'ai-passport')
  const Page = slots.main.component
  const t = key => zh[key] || key
  const parts = []
  const walk = node => {
    if (Array.isArray(node)) return node.forEach(walk)
    if (typeof node === 'string' || typeof node === 'number') { parts.push(String(node)); return }
    if (!node || typeof node !== 'object' || typeof node.tag === 'function') return
    if (node.children) walk(node.children)
  }
  const render = values => {
    stateValues = values
    stateIndex = 0
    parts.length = 0
    walk(Page({ t }))
    return parts.join(' ')
  }
  const info = {
    ok: true, pluginVersion: manifest.version, update: null,
    defaultEndpoint: 'https://context.foldingspace.tech',
    guideUrl: 'https://ai-passport.folotoy.cn/guides/getting-started/',
    miniProgramUrl: 'weixin://dl/business/?appid=wx-demo',
    ports: [{ path: '/dev/cu.usbmodem1101', deviceIdHint: 'ai-passport-usbmodem1101' }],
    companyAdmins: [{ id: 'admin', label: 'FoldingSpace · FoldingSpace · 管理员', endpoint: 'https://context.foldingspace.tech' }],
    binding: null, pending: null, nativeBle: { supported: true, ready: false, result: null },
  }
  const setupText = render([
    info, '', '', '', [], 0, info.defaultEndpoint, 'admin', '', null, '', 'ai-passport-usbmodem1101', '我的 AI Passport', '', false, '', [], '', '', '', null,
  ])
  for (const expected of ['AI Passport', '1 · 发现工牌', '/dev/cu.usbmodem1101', '2 · 自研蓝牙配网', '直接在 DSH 面板里完成配网', '扫描 AI Passport', '尚未通过 DSH 内直连完成配网', '3 · Context Hub 与飞书绑定', '生成一次性入网码', '打开飞书授权', '飞书应用复用 Context Hub 网关已配置的 OAuth 应用', '个性化固件']) {
    assert.ok(setupText.includes(expected), expected)
  }
  const provisionerUrl = 'http://127.0.0.1:23456/ai-passport-ble/one-time-token/'
  const provisionerText = render([
    { ...info, ble: { available: true, active: true, result: null } }, '', '', '', [], 0, info.defaultEndpoint, 'admin', '', null, '', 'ai-passport-usbmodem1101', '我的 AI Passport', '', false, provisionerUrl, [], '', '', '', null,
  ])
  for (const expected of ['打开自研配网页', provisionerUrl, '尚未通过 DSH 内直连完成配网']) assert.ok(provisionerText.includes(expected), expected)

  const pending = { verificationUrl: 'https://example.test/feishu/auth', userCode: 'ABCD1234', expiresAt: '2026-12-20T02:00:00.000Z', deviceId: 'ai-passport-usbmodem1101', deviceName: '我的 AI Passport' }
  const pendingText = render([
    { ...info, pending }, '', '', '', [], 0, info.defaultEndpoint, 'admin', '', null, '', 'ai-passport-usbmodem1101', '我的 AI Passport', '', false, '', [], '', '', '', null,
  ])
  for (const expected of ['等待手机飞书授权', '打开飞书授权页', '验证码：ABCD1234', '正在等待授权完成']) assert.ok(pendingText.includes(expected), expected)
  assert.equal(pendingText.includes('生成一次性入网码'), false)

  const binding = {
    endpoint: info.defaultEndpoint, deviceId: 'ai-passport-usbmodem1101', deviceName: 'John 的 AI Passport', joinedAt: '2026-12-20T00:10:00.000Z',
    network: { id: 'net_test', name: 'FoldingSpace' }, person: { id: 'hum_test', name: '测试用户' }, device: { id: 'dev_test', status: 'active' },
  }
  const notifications = [{
    id: 'ntf_aaaaaaaa11111111', kind: 'approval', title: 'Approve demo budget', body: '测试审批内容', refId: 'ask-demo',
    status: 'queued', createdAt: '2026-12-20T00:00:00.000Z', deliveryStatus: 'queued', acked: false,
  }]
  const boundText = render([
    { ...info, binding, nativeBle: { supported: true, ready: false, result: { state: 'connected', ssid: 'Office-2.4G', reason: '', finishedAt: '2026-12-20T00:20:00.000Z' } } }, '', '', '', notifications, 1, info.defaultEndpoint, 'admin', '', null, '', 'ai-passport-usbmodem1101', 'John 的 AI Passport', '', false, '', [], '', '', '', null,
  ])
  for (const expected of ['已绑定 Context Hub 电子工牌', '测试用户', 'FoldingSpace', 'John 的 AI Passport', '最近配网成功：Office-2.4G', '电脑端工牌通知', '待审批', 'Approve demo budget', '确认收到', '不会批准或拒绝审批']) {
    assert.ok(boundText.includes(expected), expected)
  }
  assert.equal(boundText.includes('生成一次性入网码'), false)
})

test('the badge home profile card exposes editable name, role, avatar, build and guarded flash controls', async () => {
  let module
  let stateValues = []
  let stateIndex = 0
  const react = {
    useState(initial) { const i = stateIndex++; return [i < stateValues.length ? stateValues[i] : initial, () => {}] },
    useEffect() {},
    createElement(tag, props, ...children) { return { tag, props, children } },
  }
  globalThis.window = { __ModuleLoader__: { load(value) { module = value } } }
  await import(`./client.js?profile-test=${Date.now()}`)
  const plugin = module.factory(() => react)
  const HomeProfile = plugin._test.HomeProfile
  const zh = {
    'profile.title': '0 · 工牌首页资料', 'profile.intro': '说明', 'profile.avatar': '头像', 'profile.avatarPick': '选择图片',
    'profile.avatarHint': '头像提示', 'profile.avatarUseCurrent': '使用固件当前头像', 'profile.avatarCustom': '当前：已保存自定义头像。',
    'profile.avatarCurrent': '当前：沿用固件内置头像。', 'profile.avatarEmpty': '内置头像', 'profile.name': '显示名',
    'profile.titleLabel': '岗位 / 介绍', 'profile.advanced': '高级设置', 'profile.memberId': '成员标识',
    'profile.memberIdPh': '留空自动生成', 'profile.memberIdHint': '成员提示', 'profile.idf': 'ESP-IDF export.sh 路径',
    'profile.idfHint': '构建路径提示', 'profile.save': '保存资料', 'profile.saving': '正在保存…',
    'profile.build': '生成个性化固件', 'profile.building': '正在生成…', 'profile.flash': '烧录到工牌', 'profile.flashing': '正在烧录…',
    'profile.confirm': '我已确认：写入所选工牌。', 'profile.port': 'USB 烧录端口', 'profile.portHint': '关闭串口监视器。',
    'profile.planNote': '烧录说明', 'profile.builtReady': '个性化固件已生成：{size} KB，SHA-256 前缀 {sha}…',
    'profile.builtNone': '还没有生成个性化固件。', 'profile.builtStale': '资料已变化，请重新生成固件后再烧录。',
    'profile.builtStaleShort': '请重新生成', 'profile.avatarChosen': '已选择自定义头像', 'profile.needIdf': '缺少 IDF', 'profile.needSource': '缺少源码',
  }
  const t = key => zh[key] || key
  const info = {
    ports: [{ path: '/dev/cu.usbmodem1101', name: 'cu.usbmodem1101' }],
    personalization: {
      profile: { id: 'john', name: 'John', title: '空间折叠创始人｜CEO', avatarCells: null, saved: true },
      settings: { idfExport: '' },
      build: { phase: 'ready', size: 123456, sha256: 'abcdef0123456789', stale: false },
      flash: { phase: 'idle' }, capabilities: { firmwareSource: true, idfExport: { configured: true } },
    },
  }
  stateValues = []; stateIndex = 0
  const node = HomeProfile({ t, info, send: async () => ({}), getStatus: async () => ({}) })
  const parts = []
  const values = []
  const walk = current => {
    if (Array.isArray(current)) return current.forEach(walk)
    if (typeof current === 'string' || typeof current === 'number') { parts.push(String(current)); return }
    if (!current || typeof current !== 'object') return
    if (current.props?.value !== undefined) values.push(String(current.props.value))
    if (current.props?.placeholder !== undefined) values.push(String(current.props.placeholder))
    if (current.children) walk(current.children)
  }
  walk(node)
  const text = parts.join(' ')
  for (const expected of ['工牌首页资料', '头像', '选择图片', '显示名', '岗位 / 介绍', '保存资料', '生成个性化固件', 'USB 烧录端口', '烧录到工牌', '我已确认：写入所选工牌。', '个性化固件已生成：121 KB', '/dev/cu.usbmodem1101']) {
    assert.ok(text.includes(expected), expected)
  }
  assert.ok(values.includes('John'))
  assert.ok(values.includes('空间折叠创始人｜CEO'))
  const cells = plugin._test.quantiseAvatar(new Uint8ClampedArray(64 * 64 * 4).fill(200), 64, 64)
  assert.equal(cells.length, 4096)
  assert.equal(cells.every(value => value >= 0 && value <= 3), true)
  assert.equal(plugin._test.bytesToBase64(cells).length > 1000, true)
})
