const $ = (id) => document.getElementById(id);
const canvas = $("screen"),
  ctx = canvas.getContext("2d");
ctx.scale(3, 3);
const state = { page: "home", english: false, plain: false };
const defaults = {
  zh: { name: "小宇", title: "产品设计师", company: "空间折叠人文科技" },
  en: {
    name: "Nova",
    title: "Product Designer",
    company: "FoldingSpace Intelligence",
  },
};
let profile = structuredClone(defaults),
  template = "dino",
  avatarImage,
  neonImage;
let sources = {},
  qrImages = {},
  busy = false,
  alertTimer;
const dataImage = async (src) => {
  if (!/^data:image\/(png|jpeg|webp);base64,/.test(src))
    throw Error("不支持的图片");
  const im = new Image();
  im.src = src;
  await im.decode();
  return im;
};
function error(e) {
  $("error").textContent = e.message || "操作失败，请重试。";
  clearTimeout(alertTimer);
  alertTimer = setTimeout(() => ($("error").textContent = ""), 6000);
}
async function post(url, body) {
  const r = await fetch(url, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });
  const data = await r.json();
  if (!r.ok) throw Error(data.error || "请求失败");
  return data;
}
function astronaut() {
  const g = ctx.createRadialGradient(125, 98, 4, 125, 98, 118);
  g.addColorStop(0, "#344b9a");
  g.addColorStop(1, "#101932");
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 240, 192);
  for (let i = 1; i < 47; i++) {
    ctx.fillStyle = i % 2 ? "#8ca5fb" : "#e7fff2";
    ctx.fillRect(
      ((73 * i) % 229) + 4,
      10 + ((37 * i) % 163),
      i % 3 ? 1 : 2,
      1.5,
    );
  }
  sparkle(41, 61, "#9edfff", 0.7);
  sparkle(201, 115, "#bafbcc");
  sparkle(185, 31, "#ffd595", 0.75);
  function pill(x, y, w, h, r, c) {
    ctx.fillStyle = c;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, r);
    ctx.fill();
  }
  ctx.save();
  ctx.translate(120, 107);
  ctx.rotate(-0.13);
  pill(-55, 41, 110, 36, 20, "#577edc");
  pill(-41, 35, 82, 42, 16, "#c5deff");
  pill(-32, 49, 64, 21, 10, "#7391e5");
  pill(-24, 55, 18, 6, 3, "#b2ffee");
  pill(-7, -77, 6, 35, 3, "#91b8ff");
  pill(-13, -84, 18, 18, 9, "#ffae67");
  pill(-11, -84, 12, 12, 6, "#ffda83");
  pill(-78, -22, 156, 49, 17, "#6481d5");
  pill(-79, -21, 158, 38, 14, "#b8d8ff");
  pill(-70, -56, 140, 116, 50, "#7fa2f3");
  pill(-68, -60, 136, 111, 49, "#eaf5ff");
  pill(-55, -41, 110, 83, 36, "#adc9ff");
  const visor = ctx.createLinearGradient(0, -40, 0, 36);
  visor.addColorStop(0, "#344f97");
  visor.addColorStop(0.48, "#17264e");
  visor.addColorStop(1, "#0f1733");
  pill(-54, -37, 108, 76, 35, visor);
  pill(-29, -11, 13, 27, 7, "#8cffe9");
  pill(16, -11, 13, 27, 7, "#8cffe9");
  pill(-35, -26, 38, 6, 3, "#6384ca");
  pill(-39, 16, 11, 4, 2, "#ffabbf");
  pill(28, 16, 11, 4, 2, "#ffabbf");
  ctx.strokeStyle = "#a1f8ff";
  ctx.lineWidth = 3;
  ctx.lineCap = "round";
  ctx.beginPath();
  ctx.arc(0, 12, 7, 0.25, Math.PI - 0.25);
  ctx.stroke();
  ctx.restore();
}
function portrait(im, w, h) {
  const s = Math.max(w / im.width, h / im.height);
  ctx.save();
  ctx.beginPath();
  ctx.rect(0, 0, w, h);
  ctx.clip();
  ctx.drawImage(
    im,
    (w - im.width * s) / 2,
    (h - im.height * s) / 2,
    im.width * s,
    im.height * s,
  );
  ctx.restore();
}
function cells() {
  const el = document.createElement("canvas");
  el.width = el.height = 64;
  const c = el.getContext("2d");
  if (!avatarImage) {
    c.drawImage(neonImage, 0, 0);
    return el;
  }
  const s = 64 / Math.min(avatarImage.width, avatarImage.height);
  c.fillStyle = "#000";
  c.fillRect(0, 0, 64, 64);
  c.drawImage(
    avatarImage,
    (64 - avatarImage.width * s) / 2,
    (64 - avatarImage.height * s) / 2,
    avatarImage.width * s,
    avatarImage.height * s,
  );
  const d = c.getImageData(0, 0, 64, 64);
  for (let i = 0; i < d.data.length; i += 4) {
    const v = d.data;
    const q = [0, 0.33, 0.62, 1][
      Math.round((v[i] * 0.3 + v[i + 1] * 0.6 + v[i + 2] * 0.1) / 85)
    ];
    v[i] = 57 * q;
    v[i + 1] = 255 * q;
    v[i + 2] = 20 * q;
  }
  c.putImageData(d, 0, 0);
  return el;
}
function neon() {
  ctx.save();
  ctx.fillStyle = "black";
  ctx.fillRect(0, 0, 240, 320);
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(cells(), 0, 0, 192, 192);
  cardLine(profile.en.name, 228, 36, 800, 1, "#39ff14");
  cardLine(profile.zh.title, 262, 14, 500, 0, "#39ff14");
  cardLine("长按下：Agent 收件箱", 309, 11, 500, 0, "#218914");
  ctx.restore();
}
function clear() {
  ctx.fillStyle = "#101932";
  ctx.fillRect(0, 0, 240, 320);
}
function sparkle(x, y, color, scale = 1) {
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.moveTo(x, y - 7 * scale);
  ctx.lineTo(x + 2 * scale, y - 2 * scale);
  ctx.lineTo(x + 7 * scale, y);
  ctx.lineTo(x + 2 * scale, y + 2 * scale);
  ctx.lineTo(x, y + 7 * scale);
  ctx.lineTo(x - 2 * scale, y + 2 * scale);
  ctx.lineTo(x - 7 * scale, y);
  ctx.lineTo(x - 2 * scale, y - 2 * scale);
  ctx.closePath();
  ctx.fill();
}
function cardLine(value, y, size, weight, spacing, color) {
  ctx.font = `${weight} ${size}px "PingFang SC", "Hiragino Sans GB", system-ui, sans-serif`;
  ctx.letterSpacing = `${spacing}px`;
  ctx.textAlign = "center";
  ctx.textBaseline = "alphabetic";
  ctx.fillStyle = color;
  const metrics = ctx.measureText(value);
  const center =
    y +
    (metrics.actualBoundingBoxAscent - metrics.actualBoundingBoxDescent) / 2;
  ctx.fillText(value, 120 + spacing / 2, center, 214);
}

function drawHome() {
  const p = profile[state.english ? "en" : "zh"];
  clear();
  ctx.save();
  if (avatarImage) portrait(avatarImage, 240, 192);
  else astronaut();
  const ink = ctx.createLinearGradient(66, 0, 174, 0);
  ink.addColorStop(0, "#6cbaff");
  ink.addColorStop(0.52, "#68dfec");
  ink.addColorStop(1, "#a6f5bf");
  sparkle(25, 226, "#75bcff");
  sparkle(215, 226, "#a6f5bf");
  cardLine(p.name, 225, 36, 600, state.english ? 1 : 3, ink);
  cardLine(p.title, 260, 17, 500, state.english ? 0.7 : 1.3, "#e2f4ff");
  cardLine(
    p.company,
    292,
    state.english ? 15 : 17,
    600,
    state.english ? 0.1 : 2,
    "#8ec6ff",
  );
  ctx.restore();
}
function drawQr(kind) {
  clear();
  const image = qrImages[`${kind}-${state.plain ? "plain" : "dark"}`];
  const size = state.plain ? 240 : 200;
  ctx.save();
  ctx.imageSmoothingEnabled = false;
  if (image.naturalWidth)
    ctx.drawImage(image, (240 - size) / 2, (320 - size) / 2, size, size);
  ctx.restore();
}

// The badge and browser run the same game loop, sprite renderer and sound generator.
const surface = document.createElement("canvas");
surface.width = 120;
surface.height = 160;
const pixels = surface.getContext("2d");
const frame = pixels.createImageData(120, 160);
let game, gameError, lastTick, audio, effect, music;
const sounds = new Map();
function stopSound() {
  music?.stop();
  effect?.stop();
  music = effect = null;
}
function unlockAudio() {
  if (!window.AudioContext) return;
  try {
    audio ??= new AudioContext();
    if (audio.state === "suspended") audio.resume().catch(console.warn);
  } catch (error) {
    console.warn(error);
  }
}
function playCue(cue) {
  if (!cue || !audio) return;
  if (cue === 1 || cue === 3) stopSound();
  if (!sounds.has(cue)) {
    const pcm = new Int16Array(
      game.memory.buffer,
      game.sound(cue),
      game.samples(cue),
    );
    const buffer = audio.createBuffer(1, pcm.length, 16000);
    const channel = buffer.getChannelData(0);
    for (let i = 0; i < pcm.length; ++i) channel[i] = pcm[i] / 32768;
    sounds.set(cue, buffer);
  }
  const source = audio.createBufferSource();
  source.buffer = sounds.get(cue);
  source.connect(audio.destination);
  source.loop = cue === 1;
  if (source.loop) music = source;
  else effect = source;
  source.start();
}
function drawGame(elapsed) {
  if (!game) {
    clear();
    cardLine(gameError ? "加载失败，请刷新" : "…", 160, 16, 500, 0, "#a6f5bf");
    return;
  }
  const src = new Uint16Array(
    game.memory.buffer,
    game.paint(elapsed),
    120 * 160,
  );
  for (let i = 0; i < src.length; i++) {
    const value = src[i];
    frame.data[4 * i] = ((value >> 11) * 255) / 31;
    frame.data[4 * i + 1] = (((value >> 5) & 63) * 255) / 63;
    frame.data[4 * i + 2] = ((value & 31) * 255) / 31;
    frame.data[4 * i + 3] = 255;
  }
  pixels.putImageData(frame, 0, 0);
  ctx.save();
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(surface, 0, 0, 240, 320);
  ctx.restore();
  playCue(game.cue());
}
function render(elapsed = 0) {
  if (template === "neon") {
    neon();
    $("view").textContent = "原版首页 · 示意";
    return;
  }
  if (state.page === "game") {
    drawGame(elapsed);
    $("view").textContent = ["准备开始", "游戏中", "游戏结束"][
      game?.status() ?? 0
    ];
  } else if (state.page === "home") {
    drawHome();
    $("view").textContent = state.english ? "英文名片" : "中文名片";
  } else {
    drawQr(state.page);
    $("view").textContent =
      (state.page === "wechat" ? "微信" : "小红书") +
      (sources[state.page] ? "" : " · 示例") +
      (state.plain ? " · 高对比" : "");
  }
}
function resetHome() {
  stopSound();
  Object.assign(state, { page: "home", english: false, plain: false });
  render();
}
function input(key, long = false) {
  if (template === "neon" || busy || $("editor").hidden) return;
  if (long) {
    resetHome();
    return;
  }
  if (state.page === "home") {
    if (key === "UP") state.page = "wechat";
    else if (key === "DOWN") state.english = !state.english;
    else {
      if (!game) return error(Error("游戏未就绪，请刷新页面。"));
      game.reset();
      state.page = "game";
      lastTick = performance.now();
    }
  } else if (state.page === "game") {
    unlockAudio();
    if (game.status() !== 1) lastTick = performance.now();
    game.key({ UP: 0, DOWN: 1, OK: 2 }[key]);
  } else if (key === "DOWN") state.plain = !state.plain;
  else if (key === "UP" && state.page === "wechat") {
    state.page = "xhs";
    state.plain = false;
  } else return resetHome();
  render();
}
function bindPress(target, key) {
  let press;
  target.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || press) return;
    event.preventDefault();
    target.setPointerCapture(event.pointerId);
    const immediate = state.page === "game" && game?.status() === 1;
    press = { id: event.pointerId, y: event.clientY, immediate };
    if (immediate) input(key);
    if (key === "OK")
      press.timer = setTimeout(() => {
        press.held = true;
        input("OK", true);
      }, 500);
  });
  target.addEventListener("pointermove", (event) => {
    if (
      target === canvas &&
      press?.id === event.pointerId &&
      Math.abs(event.clientY - press.y) > 20
    ) {
      clearTimeout(press.timer);
    }
  });
  target.addEventListener("pointerup", (event) => {
    if (press?.id !== event.pointerId) return;
    clearTimeout(press.timer);
    const dy = event.clientY - press.y;
    if (!press.held && !press.immediate)
      input(
        target === canvas && Math.abs(dy) > 20 ? (dy < 0 ? "UP" : "DOWN") : key,
      );
    press = null;
  });
  target.addEventListener("lostpointercapture", (event) => {
    if (press?.id !== event.pointerId) return;
    clearTimeout(press.timer);
    press = null;
  });
}
bindPress(canvas, "OK");
document.querySelectorAll("[data-key]").forEach((button) => {
  bindPress(button, button.dataset.key);
  button.addEventListener("click", (e) => {
    if (e.detail === 0) input(button.dataset.key);
  });
});
let keyboardHoldTimer;
document.addEventListener("keydown", (event) => {
  if (
    $("editor").hidden ||
    template === "neon" ||
    event.target.closest("input,button,textarea")
  )
    return;
  const key = { ArrowUp: "UP", ArrowDown: "DOWN", Enter: "OK", " ": "OK" }[
    event.key
  ];
  if (!key) return;
  event.preventDefault();
  if (event.repeat) return;
  input(key);
  if (event.key === "Enter") {
    clearTimeout(keyboardHoldTimer);
    keyboardHoldTimer = setTimeout(() => input("OK", true), 500);
  }
});
document.addEventListener("keyup", (event) => {
  if (event.key === "Enter") clearTimeout(keyboardHoldTimer);
});
window.addEventListener("blur", () => clearTimeout(keyboardHoldTimer));
document.addEventListener("visibilitychange", () => {
  lastTick = performance.now();
  if (!audio) return;
  if (document.hidden) audio.suspend();
  else if (state.page === "game") audio.resume().catch(console.warn);
});
function tick(now) {
  if (
    state.page === "game" &&
    game &&
    game.status() !== 2 &&
    now - lastTick > 20
  ) {
    render(Math.round(now - lastTick));
    lastTick = now;
  }
  requestAnimationFrame(tick);
}
function invalidate() {
  $("output").hidden = true;
  $("result").textContent = "";
}
function refreshAvatar() {
  const thumb = $("thumb").getContext("2d");
  thumb.clearRect(0, 0, 120, 120);
  if (template === "neon") thumb.drawImage(cells(), 0, 0, 120, 120);
  else {
    const lang = state.english;
    state.english = false;
    drawHome();
    thumb.drawImage(canvas, 72, 0, 576, 576, 0, 0, 120, 120);
    state.english = lang;
  }
  resetHome();
  invalidate();
}
$("clearQR").onclick = async () => {
  lock(true);
  try {
    const [w, x] = await Promise.all(
      ["wechat", "xhs"].map((k) => loadCode(k, null)),
    );
    qrImages = { ...w, ...x };
    sources = {};
    social();
    resetHome();
    invalidate();
  } catch (e) {
    error(e);
  } finally {
    lock(false);
  }
};
function social() {
  $("clearQR").hidden = !sources.wechat && !sources.xhs;
  const missing = [];
  for (const [key, title] of [
    ["wechat", "微信"],
    ["xhs", "小红书"],
  ]) {
    $(key + "Label").textContent = sources[key]
      ? "✓ 已校验 · 更换"
      : "＋ 选择截图";
    if (!sources[key]) missing.push(title);
  }
  $("demo").textContent = missing.length
    ? missing.join("、") + "使用演示码，不会跳转到个人账号。"
    : "两张码均已通过本地解码校验。请用手机再扫一次。";
}
async function loadCode(kind, source) {
  const qr = await post("/qr", { kind, source });
  const dark = await dataImage(qr.dark),
    plain = await dataImage(qr.plain);
  return { [kind + "-dark"]: dark, [kind + "-plain"]: plain };
}
function edit(id) {
  template = id;
  const d = id === "dino";
  $("shop").hidden = true;
  $("editor").hidden = false;
  $("chosen").textContent = d ? "星夜名片" : "霓虹原版";
  $("stage").className = "stage interactive " + (d ? "blue" : "mint");
  document.querySelector(".controls").hidden = !d;
  $("social").hidden = !d;
  $("note").hidden = d;
  $("tips").textContent = d
    ? "↑ 微信 / 小红书 / 名片　↓ 中英切换 / 二维码反色　OK 进入游戏，再按开始或跳跃，长按退出。"
    : "真机：上下键播放头像动作，确认键录音，长按确认进入列表。长按下键打开收件箱。";
  const fields = d
    ? [
        ["zh", "name", "中文姓名", 12],
        ["en", "name", "英文姓名", 22],
        ["zh", "title", "中文职位", 22],
        ["en", "title", "英文职位", 30],
        ["zh", "company", "中文公司", 22],
        ["en", "company", "英文公司", 36],
      ]
    : [
        ["en", "name", "显示名称", 16],
        ["zh", "title", "职位", 28],
      ];
  $("fields").replaceChildren();
  for (const [lang, k, label, max] of fields) {
    const l = document.createElement("label"),
      el = document.createElement("input");
    l.textContent = label;
    el.type = "text";
    el.autocomplete = "off";
    el.value = profile[lang][k];
    el.maxLength = max;
    el.required = true;
    l.append(el);
    $("fields").append(l);
    el.oninput = () => {
      profile[lang][k] = el.value;
      resetHome();
      state.english = lang === "en";
      render();
      invalidate();
    };
  }
  social();
  refreshAvatar();
  window.scrollTo(0, 0);
}
function shop() {
  if (!neonImage) return;
  resetHome();
  $("editor").hidden = true;
  $("shop").hidden = false;
  window.scrollTo(0, 0);
}
$("brand").onclick = $("back").onclick = shop;
$("reset").onclick = resetHome;
$("remove").onclick = () => {
  avatarImage = null;
  refreshAvatar();
};
async function read(file, limit) {
  if (file.size > 16e6) throw Error("请选择小于 16 MB 的图片。");
  const im = await createImageBitmap(file),
    s = Math.min(1, limit / Math.max(im.width, im.height));
  const el = document.createElement("canvas");
  el.width = Math.round(im.width * s);
  el.height = Math.round(im.height * s);
  el.getContext("2d").drawImage(im, 0, 0, el.width, el.height);
  im.close();
  return el.toDataURL("image/png");
}
function lock(value) {
  busy = value;
  for (const el of document.querySelectorAll("input,button"))
    el.disabled = value;
}
for (const kind of ["wechat", "xhs", "avatar"])
  $(kind).onchange = async (e) => {
    const file = e.target.files[0];
    if (!file) return;
    e.target.value = "";
    lock(true);
    invalidate();
    try {
      const src = await read(file, kind === "avatar" ? 960 : 1360);
      if (kind === "avatar") {
        avatarImage = await dataImage(src);
        refreshAvatar();
      } else {
        const images = await loadCode(kind, src);
        Object.assign(qrImages, images);
        sources[kind] = images[kind + "-plain"].src;
        social();
        resetHome();
        state.page = kind;
        render();
      }
    } catch (e) {
      error(e);
    } finally {
      lock(false);
    }
  };
$("save").onclick = () => {
  const data = JSON.stringify({
    version: 1,
    template,
    profile,
    avatar: avatarImage?.src,
    sources: template === "dino" ? sources : {},
  });
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([data], { type: "application/json" }));
  a.download = "badge-private.json";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
};
$("load").onclick = () => $("file").click();
$("file").onchange = async (e) => {
  const f = e.target.files[0];
  if (!f) return;
  e.target.value = "";
  lock(true);
  try {
    if (f.size > 18e6) throw Error();
    const d = JSON.parse(await f.text());
    if (d.version !== 1 || !["dino", "neon"].includes(d.template))
      throw Error();
    for (const lang of ["zh", "en"])
      for (const k of ["name", "title", "company"])
        if (
          typeof d.profile[lang][k] !== "string" ||
          d.profile[lang][k].length > 36
        )
          throw Error();
    const avatar = d.avatar ? await dataImage(d.avatar) : null;
    const [w, x] = await Promise.all(
      ["wechat", "xhs"].map((k) => loadCode(k, d.sources[k])),
    );
    avatarImage = avatar;
    qrImages = { ...w, ...x };
    sources = {
      wechat: d.sources.wechat ? w["wechat-plain"].src : null,
      xhs: d.sources.xhs ? x["xhs-plain"].src : null,
    };
    profile = d.profile;
    edit(d.template);
  } catch {
    error(Error("导入失败，请选择本商店导出的有效资料文件。"));
  } finally {
    lock(false);
  }
};
$("form").onsubmit = async (e) => {
  e.preventDefault();
  if (busy) return;
  invalidate();
  lock(true);
  resetHome();
  try {
    const body = { template };
    if (template === "dino") {
      for (const lang of ["zh", "en"]) {
        state.english = lang === "en";
        drawHome();
        body[lang] = canvas.toDataURL();
      }
      body.wechat = sources.wechat || null;
      body.xhs = sources.xhs || null;
      resetHome();
    } else {
      body.name = profile.en.name;
      body.title = profile.zh.title;
      body.cells = avatarImage ? cells().toDataURL() : null;
    }
    const { id } = await post("/prepare", body);
    $("result").textContent =
      "工程已保存到 build/studio/" +
      id +
      "。在已激活 ESP-IDF 5.5.3 的仓库终端运行以下命令。不会自动烧录。";
    $("cmd").textContent = "bash studio.command build " + id;
    $("output").hidden = false;
  } catch (e) {
    error(e);
  } finally {
    lock(false);
  }
};
$("agent").onclick = async () => {
  const command = $("cmd").textContent;
  const prompt = `请在 Badge Studio 根目录激活 ESP-IDF 5.5.3，运行 ${command}，核对生成的应用镜像和连接的工牌、分区及数据影响。不要用根目录默认固件。只计划更新应用，不擦除录音和设置。先给我确认，未经明确同意不要烧录。`;
  try {
    await navigator.clipboard.writeText(prompt);
    $("agent").textContent = "已复制";
    setTimeout(() => ($("agent").textContent = "复制给开发助手"), 1800);
  } catch {
    $("result").textContent = prompt;
  }
};
$("copy").onclick = async () => {
  try {
    await navigator.clipboard.writeText($("cmd").textContent);
    $("copy").textContent = "已复制";
    setTimeout(() => ($("copy").textContent = "复制命令"), 1800);
  } catch {
    error(Error("请选择命令后手动复制。"));
  }
};
async function init() {
  lock(true);
  const catalog = await (await fetch("/catalog")).json();
  $("version").textContent = "v" + catalog.version;
  neonImage = await dataImage(catalog.avatar);
  drawHome();
  $("posterD").getContext("2d").drawImage(canvas, 0, 0);
  neon();
  $("posterN").getContext("2d").drawImage(canvas, 0, 0);
  const [w, x] = await Promise.all(
    ["wechat", "xhs"].map((k) => loadCode(k, null)),
  );
  qrImages = { ...w, ...x };
  for (const el of document.querySelectorAll("[data-template]"))
    el.onclick = () => edit(el.dataset.template);
  lock(false);
  try {
    const bytes = await (await fetch("/game.wasm")).arrayBuffer();
    game = (await WebAssembly.instantiate(bytes)).instance.exports;
    game.init();
    requestAnimationFrame(tick);
  } catch {
    gameError = true;
    error(Error("游戏加载失败，请刷新重试。"));
  }
}
init().catch(error);
