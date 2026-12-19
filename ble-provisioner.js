(function () {
  'use strict'
  const token = document.body.dataset.token
  const API = `./api/`
  const SERVICE = '0000ffff-0000-1000-8000-00805f9b34fb'
  const WRITE = '0000ff01-0000-1000-8000-00805f9b34fb'
  const NOTIFY = '0000ff02-0000-1000-8000-00805f9b34fb'
  const $ = id => document.getElementById(id)
  const pill = $('pill'), dot = $('dot'), statusText = $('statusText'), detail = $('detail'), deviceInfo = $('deviceInfo')
  const chooseBtn = $('choose'), forgetBtn = $('forget'), connectBtn = $('connect'), scanBtn = $('scan'), networks = $('networks')
  let device = null
  let writeChar = null
  let notifyChar = null
  let chain = Promise.resolve()
  let pollTimer = null
  let started = false
  let finished = false
  const sleep = ms => new Promise(resolve => setTimeout(resolve, ms))
  function setPill(text, cls = '') { pill.textContent = text; pill.className = `pill ${cls}` }
  function setStatus(text, kind = '', note = '') { statusText.textContent = text; dot.className = `dot ${kind}`; detail.textContent = note; if (kind === 'bad') detail.className = 'error'; else if (kind === 'on') detail.className = 'ok'; else detail.className = '' }
  function b64(bytes) { let s = ''; for (const b of bytes) s += String.fromCharCode(b); return btoa(s) }
  function unb64(value) { const raw = atob(value); const out = new Uint8Array(raw.length); for (let i = 0; i < raw.length; i++) out[i] = raw.charCodeAt(i); return out }
  async function api(path, body = {}) {
    const res = await fetch(API + path, { method: 'POST', headers: { 'content-type': 'application/json', accept: 'application/json' }, body: JSON.stringify(body), cache: 'no-store' })
    const data = await res.json().catch(() => null)
    if (!res.ok || !data?.ok) throw new Error(data?.error || `本地桥接返回 HTTP ${res.status}`)
    return data
  }
  async function writeFrames(frames) {
    for (const frame of frames || []) {
      const bytes = unb64(frame)
      if (writeChar.properties.writeWithoutResponse) await writeChar.writeValueWithoutResponse(bytes)
      else await writeChar.writeValueWithResponse(bytes)
      await sleep(12)
    }
  }
  function enqueue(task) { chain = chain.then(task).catch(error => { fail(error) }) }
  function stopPolling() { if (pollTimer) { clearInterval(pollTimer); pollTimer = null } }
  function fail(error) {
    console.error(error)
    setPill('需要处理', 'bad')
    setStatus('配网未完成', 'bad', String(error?.message || error))
    connectBtn.disabled = false
  }
  function render(payload) {
    if (!payload) return
    if (payload.version) $('version').textContent = `BLUFI ${payload.version.major}.${payload.version.minor}`
    if (payload.networks?.length) {
      networks.classList.remove('hidden')
      networks.replaceChildren()
      const title = document.createElement('div'); title.textContent = '附近 2.4 GHz Wi‑Fi（点击填入 SSID）'; title.style.color = '#92a99d'; title.style.marginBottom = '6px'
      networks.append(title)
      for (const net of payload.networks.slice(0, 24)) {
        const btn = document.createElement('button'); btn.type = 'button'; btn.className = 'btn ghost'; btn.style.margin = '3px'; btn.textContent = `${net.ssid}  ${net.rssi} dBm`
        btn.addEventListener('click', () => { $('ssid').value = net.ssid; $('ssid').focus() })
        networks.append(btn)
      }
    }
    const state = payload.state
    if (state === 'connected') {
      finished = true; stopPolling(); setPill('已联网', 'ok')
      setStatus('AI Passport 已成功连接 Wi‑Fi', 'on', `SSID: ${payload.wifi?.ssid || '已连接'}\n状态: ${payload.wifi?.status || 'connected'}\n可以关闭本页，回到 DSH 继续使用 AI Passport。`)
      connectBtn.disabled = true; scanBtn.disabled = false
    } else if (state === 'failed' || state === 'error') {
      finished = true; stopPolling(); setPill('失败', 'bad')
      setStatus('Wi‑Fi 配网失败', 'bad', payload.error || '设备报告连接失败，请检查密码、信号和是否为 2.4 GHz 网络后重试。')
      connectBtn.disabled = false
    } else if (state === 'connecting') {
      setPill('连接 Wi-Fi 中', 'live'); setStatus('正在连接 Wi‑Fi', 'warn', `设备已收到加密凭据，正在尝试连接 ${$('ssid').value}…`)
    } else if (state === 'secured') {
      scanBtn.disabled = false
      setPill('已建立加密', 'live'); setStatus('安全通道已建立，正在发送 Wi‑Fi 配置', 'warn', 'DH 密钥协商完成；正在等待工牌报告 Wi‑Fi 连接结果。')
    } else if (state === 'negotiating') {
      setPill('安全协商中', 'live'); setStatus('正在与工牌协商加密通道', 'warn', '正在执行 DH‑1024 密钥交换；请保持工牌靠近电脑。')
    } else {
      setPill('已连接设备', 'live'); setStatus('已连接工牌，等待配置', '', payload.error || '请填写 2.4 GHz Wi‑Fi 后点击“连接并写入 Wi‑Fi”。')
    }
  }
  function onNotify(event) {
    const value = event.target.value
    const bytes = new Uint8Array(value.buffer, value.byteOffset, value.byteLength).slice()
    const data = b64(bytes)
    enqueue(async () => {
      const payload = await api('notification', { data })
      render(payload)
      await writeFrames(payload.frames)
    })
  }
  async function choose() {
    if (!navigator.bluetooth) { fail(new Error('当前浏览器不支持 Web Bluetooth。请在桌面版 Chrome 或 Edge 中打开本页。')); return }
    chooseBtn.disabled = true
    try {
      setStatus('正在打开附近设备选择器…', 'warn')
      device = await navigator.bluetooth.requestDevice({ filters: [{ namePrefix: 'BLUFI_' }, { services: [SERVICE] }], optionalServices: [SERVICE] })
      device.addEventListener('gattserverdisconnected', () => {
        stopPolling(); writeChar = null; notifyChar = null; started = false
        chooseBtn.disabled = false; connectBtn.disabled = true; scanBtn.disabled = true; forgetBtn.disabled = true
        setPill('已断开', 'bad'); setStatus('工牌蓝牙连接已断开', 'bad', '重新长按下键进入 BLUFI Setup 后再点击“选择 AI Passport”。')
      })
      setPill('连接中', 'live'); setStatus('正在连接工牌 GATT…', 'warn')
      const gatt = await device.gatt.connect()
      const service = await gatt.getPrimaryService(SERVICE)
      writeChar = await service.getCharacteristic(WRITE)
      notifyChar = await service.getCharacteristic(NOTIFY)
      notifyChar.addEventListener('characteristicvaluechanged', onNotify)
      await notifyChar.startNotifications()
      deviceInfo.textContent = `${device.name || 'AI Passport'}  ·  ${device.id}`
      forgetBtn.disabled = false; connectBtn.disabled = false; scanBtn.disabled = true; started = true; finished = false
      setPill('已连接', 'live'); setStatus('已连接 AI Passport，等待 Wi‑Fi 配置', '', '服务 UUID FFFF · 写入 FF01 · 通知 FF02。请填写 Wi‑Fi 信息。')
    } catch (error) {
      if (error?.name === 'NotFoundError') { setPill('已取消', ''); setStatus('未选择设备', '', '如果工牌没有出现在选择器中，请确认已长按下键进入 BLUFI Setup 并再次尝试。') }
      else fail(error)
    } finally { chooseBtn.disabled = false }
  }
  function startPolling() {
    stopPolling()
    pollTimer = setInterval(() => {
      if (!notifyChar || finished) return
      enqueue(async () => { const payload = await api('poll'); render(payload); await writeFrames(payload.frames) })
    }, 1800)
  }
  function provision(event) {
    event.preventDefault()
    if (!device?.gatt?.connected || !writeChar || !notifyChar) { fail(new Error('请先在 Step 01 选择并连接 AI Passport。')); return }
    stopPolling(); finished = false; started = false
    connectBtn.disabled = true; scanBtn.disabled = true
    // Serialize the initial writes with notification-triggered replies so only
    // one GATT operation is in flight on this channel.
    enqueue(async () => {
      const payload = await api('begin', { ssid: $('ssid').value, password: $('password').value })
      render(payload)
      await writeFrames(payload.frames)
      startPolling()
    })
  }
  function scan() {
    if (!writeChar) return
    scanBtn.disabled = true
    enqueue(async () => { const payload = await api('scan'); await writeFrames(payload.frames); render(payload); setTimeout(() => { scanBtn.disabled = false }, 1800) })
  }
  function forget() {
    stopPolling()
    if (device?.gatt?.connected) device.gatt.disconnect()
  }
  chooseBtn.addEventListener('click', choose)
  $('wifiForm').addEventListener('submit', provision)
  scanBtn.addEventListener('click', scan)
  forgetBtn.addEventListener('click', forget)
  window.addEventListener('beforeunload', () => { stopPolling(); if (device?.gatt?.connected) device.gatt.disconnect() })
})()
