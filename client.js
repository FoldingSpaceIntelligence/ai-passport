window.__ModuleLoader__.load({
  id: '@foldingspaceintelligence/dsh-ai-passport',
  factory(require) {
    const React = require('react')
    const h = React.createElement
    const NS = 'ai-passport'
    const clientVersion = '0.4.0'

    const zh = {
      'panel': 'AI Passport',
      'title': 'AI Passport',
      'subtitle': '在 DSH 内配置工牌首页的头像、名字和岗位，生成并烧录个性化固件，再做蓝牙配网、Context Hub 飞书绑定和通知回执。',
      'loading': '正在读取本机工牌配置…',
      'refresh': '刷新状态',
      'refreshing': '正在刷新…',
      'profile.title': '0 · 工牌首页资料',
      'profile.intro': '在插件里设置工牌首页的头像、显示名和岗位。点击「生成个性化固件」时会先自动保存当前资料，再编译只为这份资料生成的固件，随后一次性烧录到工牌；资料只保存在本机。',
      'profile.avatar': '头像（64 × 64 像素）',
      'profile.avatarPick': '选择图片',
      'profile.avatarHint': '支持 PNG / JPEG / WebP。图片会裁成正方形并转为荧光绿像素头像；上传自定义头像后是静态头像，不选择则沿用固件当前动画头像。',
      'profile.avatarUseCurrent': '使用固件当前头像',
      'profile.avatarChosen': '已选择自定义头像，保存或生成时写入。',
      'profile.avatarCurrent': '当前：沿用固件内置头像。',
      'profile.avatarCustom': '当前：已保存自定义头像。',
      'profile.avatarWillUseCurrent': '已选择：保存或生成后改用固件当前头像（尚未生效）。',
      'profile.avatarEmpty': '内置头像',
      'profile.avatarError': '无法读取图片，请换一张 PNG、JPEG 或 WebP 图片。',
      'profile.name': '显示名',
      'profile.namePh': '例如：John',
      'profile.fitHint': '显示名和岗位都会居中显示在 240 px 宽的屏幕上，建议分别不超过 8 和 18 个汉字；过长可能在工牌上被截掉。',
      'profile.fitWarning': '当前长度超过建议值，工牌上可能被截断；请缩短或确认后继续。',
      'profile.titleLabel': '岗位 / 介绍',
      'profile.titlePh': '例如：空间折叠创始人｜CEO',
      'profile.memberId': '成员标识',
      'profile.memberIdPh': '留空自动生成，例如 john',
      'profile.memberIdHint': '用于 BLUFI 蓝牙名与后端令牌映射；留空会按显示名生成。若使用录音云端，服务器令牌名须为 <成员标识>-passport-01。',
      'profile.idf': 'ESP-IDF export.sh 路径',
      'profile.idfHint': '用于编译和烧录个性化固件。留空则尝试 ~/esp/esp-idf-v5.5.3/export.sh；每位要生成固件的成员都需要本机 ESP-IDF 5.5.3。',
      'profile.advanced': '高级设置',
      'profile.save': '保存资料',
      'profile.saving': '正在保存…',
      'profile.build': '生成个性化固件',
      'profile.building': '正在生成…',
      'profile.flash': '烧录到工牌',
      'profile.flashing': '正在烧录…',
      'profile.confirm': '我已确认：将把这份个性化固件写入所选工牌。从 0x0 写入可能重置工牌上的 Wi‑Fi、亮度等 NVS 设置；storage 通常不在合并镜像内，但从旧分区布局首次升级时会格式化 storage 录音。',
      'profile.confirmTarget': '烧录目标：{port} · 固件 {sha}…',
      'profile.port': 'USB 烧录端口',
      'profile.portNone': '尚未发现 USB 串口；插好数据线并刷新状态后再烧录。',
      'profile.portHint': '烧录前关闭串口监视器或其他占用该串口的程序。',
      'profile.needIdf': '当前找不到 ESP-IDF export.sh。请先安装 / 激活 ESP-IDF 5.5.3，或在高级设置中填写 export.sh 的绝对路径。',
      'profile.idfHelp': '查看 ESP-IDF 安装说明',
      'profile.needSource': '当前插件安装不包含 Nil Passport 固件源码，无法生成个性化固件。请从完整仓库安装，或配置 firmwareRoot。',
      'profile.noBinding': '还没有绑定 Context Hub：现在生成的固件不会带 Agent 收件箱令牌。请先完成下方第 3 步绑定，再回来重新生成固件。',
      'profile.saved': '资料已保存。',
      'profile.buildStarted': '正在生成个性化固件，请保持 DSH 打开；首次构建可能需要几分钟。',
      'profile.builtReady': '个性化固件已生成：{size} KB，SHA-256 前缀 {sha}…',
      'profile.builtStale': '资料已变化，请重新生成固件后再烧录。',
      'profile.builtNone': '还没有生成个性化固件。',
      'profile.buildFailed': '生成失败：{message}',
      'profile.flashDone': '烧录完成，工牌会重启。原有 Wi‑Fi、亮度等本机设置可能已恢复默认。',
      'profile.flashFailed': '烧录失败：{message}',
      'profile.flashNeedConfirm': '请先勾选烧录确认。',
      'profile.flashNeedBuild': '请先生成最新的个性化固件。',
      'profile.planNote': '烧录会写入编译好的完整合并镜像（0x0）。录音所在的 storage 分区不在合并镜像范围内；第一次从旧布局升级时会格式化它。',
      'device.title': '1 · 发现工牌',
      'device.found': '已发现 USB 工牌串口',
      'device.none': '尚未检测到 USB 工牌串口',
      'device.hint': '插好数据线并保持工牌开机；如果没出现，可拔插一次再刷新。',
      'device.idHint': '建议设备 ID：{id}',
      'device.usbOnly': '这里发现的串口用于上面的「工牌首页资料」个性化固件烧录。Wi‑Fi 仍通过蓝牙配网写入，这里不会直接写 Wi‑Fi 或令牌。',
      'wifi.title': '2 · 自研蓝牙配网',
      'wifi.intro': '直接在 DSH 面板里完成配网：Host 通过本机 CoreBluetooth（macOS）连接 AI Passport 的 BLUFI GATT，不需要打开网页或官方小程序。SSID/密码只在本机内加密并发送给工牌。',
      'wifi.step1': '工牌保持开机；当前固件长按下键进入 BLUFI Setup 蓝牙广播。',
      'wifi.step2': '点击「扫描 AI Passport」，从列表里选择已进入 BLUFI Setup 的工牌。',
      'wifi.step3': '填写 2.4 GHz Wi‑Fi，点击「连接并写入 Wi‑Fi」；连接结果会直接显示在下面。',
      'wifi.scan': '扫描 AI Passport',
      'wifi.scanning': '正在扫描附近工牌…',
      'wifi.device': '选择 AI Passport',
      'wifi.deviceOption': '{name} · {rssi} dBm · {id}',
      'wifi.ssid': 'Wi‑Fi 名称（SSID）',
      'wifi.ssidPh': '仅支持 2.4 GHz Wi‑Fi',
      'wifi.password': 'Wi‑Fi 密码',
      'wifi.passwordPh': '开放网络可留空',
      'wifi.connect': '连接并写入 Wi‑Fi',
      'wifi.connecting': '正在与工牌安全协商并连接 Wi‑Fi…（最多约 45 秒）',
      'wifi.noDevices': '尚未发现 AI Passport。请确认工牌已开机并长按下键进入 BLUFI Setup 广播，然后重试。',
      'wifi.nativeConnected': '最近配网成功：{ssid}',
      'wifi.nativeFailed': '最近配网未完成：{message}',
      'wifi.nativeNever': '尚未通过 DSH 内直连完成配网。本工具不会保存 Wi‑Fi 密码。',
      'wifi.macOnly': 'DSH 内直连当前仅支持 macOS；请展开下面的浏览器备用配网。',
      'wifi.browserFallback': '浏览器备用配网（macOS 也可用）',
      'wifi.launch': '启动自研配网工具',
      'wifi.launching': '正在启动本机配网页…',
      'wifi.open': '打开自研配网页',
      'wifi.copyLink': '复制配网链接',
      'wifi.active': '本机配网页已启动（仅监听 127.0.0.1）。请用 Chrome / Edge 打开链接；不需要官方小程序。',
      'wifi.introPage': '浏览器备用页会在仅监听本机的随机地址上启动，需要 Chrome / Edge 的 Web Bluetooth。',
      'wifi.never': '尚未通过自研页面完成配网。本工具不会保存 Wi-Fi 密码。',
      'wifi.resultConnected': '最近配网成功：{ssid}',
      'wifi.resultFailed': '最近配网未完成：{message}',
      'wifi.fallback': 'FoloToy 官方微信小程序（备用入口）',
      'wifi.guide': '打开官方使用文档',
      'wifi.miniProgram': '复制官方小程序链接',
      'wifi.copied': '已复制',
      'wifi.note': '首次使用 DSH 内直连时，macOS 可能询问蓝牙权限，请允许 AI Passport BLE。浏览器备用配网需要 Chrome / Edge 的 Web Bluetooth；官方小程序仅作最后备用。',
      'bind.title': '3 · Context Hub 与飞书绑定',
      'bind.intro': '管理员先生成一次性入网码；这里通过 Context Hub 的电子工牌入网流程，用你的飞书身份绑定这台工牌。',
      'bind.appHint': '飞书应用复用 Context Hub 网关已配置的 OAuth 应用，本插件不需要另建。要新增可登录的人，请在飞书开发者后台把对方加入该应用的可用范围；要更换专用应用，在 DSH 的 Context Hub 插件里管理。',
      'bind.company': '本机可生成入网码的管理员公司',
      'bind.noCompany': '没有找到本机 Agent Company 管理员入网凭据。请让管理员在其他电脑生成入网码，再粘贴到下面。',
      'bind.role': '职位 / 称谓（可选）',
      'bind.rolePh': '例如：创始人 / 产品经理',
      'bind.generate': '生成一次性入网码',
      'bind.generating': '正在生成入网码…',
      'bind.codeOnce': '入网码只显示这一次，复制后填到下面。',
      'bind.expires': '有效期至 {time}',
      'bind.copyCode': '复制入网码',
      'bind.code': '一次性入网码',
      'bind.codePh': '粘贴管理员生成的入网码',
      'bind.deviceId': '设备 ID',
      'bind.deviceName': '工牌名称',
      'bind.deviceNamePh': '例如：John 的 AI Passport',
      'bind.endpoint': 'Context Hub 网关',
      'bind.start': '打开飞书授权',
      'bind.starting': '正在开始授权…',
      'bind.pendingTitle': '等待手机飞书授权',
      'bind.pendingHint': '打开飞书授权页，用你的飞书账号确认授权。完成后本页会自动刷新。',
      'bind.openAuth': '打开飞书授权页',
      'bind.userCode': '验证码：{code}',
      'bind.waiting': '正在等待授权完成…',
      'bind.cancel': '取消授权',
      'bind.approved': '飞书绑定成功，device token 已安全保存到本机。',
      'bind.generated': '一次性入网码已生成。',
      'bind.started': '已发起飞书授权，请打开授权页完成。',
      'bind.expired': '授权流程已过期，请重新生成或输入入网码。',
      'bind.cleared': '已清除本机保存的工牌绑定。',
      'bind.boundTitle': '已绑定 Context Hub 电子工牌',
      'bind.person': '飞书身份',
      'bind.network': '网络',
      'bind.device': '工牌',
      'bind.gateway': '网关',
      'bind.clear': '清除本机绑定',
      'bind.confirmClear': '确认清除本机绑定',
      'bind.clearHint': '清除只删除这台电脑保存的 device token，不会自动在网关撤销设备记录。',
      'notif.title': '电脑端工牌通知',
      'notif.intro': '使用本机保存的 device token 从 Context Hub 拉取发给你的 passport 通知。当前为电脑端代收；实体工牌固件接入后会消费同一批通知。',
      'notif.refresh': '拉取通知',
      'notif.loading': '正在拉取通知…',
      'notif.empty': '暂无工牌通知。',
      'notif.unread': '{n} 条未确认',
      'notif.ack': '确认收到',
      'notif.acking': '正在确认…',
      'notif.acked': '已确认',
      'notif.note': '这里只做“已读 / 确认收到”回执（ACK），不会批准或拒绝审批。审批结果与语音反馈需要后续 Hub 协议和工牌固件一起实现。',
      'notif.created': '发出时间',
      'notif.source': '来源成员',
      'notif.kind.approval': '待审批',
      'notif.kind.todo': '待办',
      'notif.kind.notice': '通知',
      'notif.kind.message': '消息',
      'notif.kind.other': '活动',
      'update.check': '检查更新',
      'update.checkAgain': '再次检查',
      'update.checking': '正在检查…',
      'update.available': '发现新版本 v{version}',
      'update.latest': '已是最新',
      'update.updateTo': '更新到 v{version}',
      'update.updatingHint': '正在从 GitHub 安装新版。更新期间「AI Passport」会从侧栏和插件列表短暂消失（可能 1–3 分钟），请等待，不要到「发现」重复点安装。',
      'update.installed': 'v{version} 已安装，正在刷新…',
      'update.restartRequired': 'v{version} 已安装，重启 DSH 后生效。',
      'update.lastUpdated': '上次更新 v{from} → v{to} 已完成。',
      'update.lastFailed': '上次更新到 v{to} 未完成：{message}',
      'update.lastIncomplete': '上次更新到 v{to} 没有完成，可重新检查更新；更新期间请勿到「发现」重复安装。',
      'update.failed': '检查更新失败',
      'update.failedShort': '操作失败：{message}',
      'update.networkRetry': '连接中断，正在核对新版是否已安装…',
      'update.verifyFailed': '未能确认新版已生效。请完全退出并重新打开 DSH，再到「插件」页确认 @foldingspaceintelligence/dsh-ai-passport 的版本。',
      'update.timeout': '等待新版生效超时。请完全退出并重新打开 DSH，并在「插件」页确认只剩新版 AI Passport 插件。',
      'update.reason.registry': '当前为 npm 安装，请到 DSH 的插件页检查版本并更新。',
      'update.reason.not-git': '当前不是固定提交的 Git 安装，无法使用站内一键更新；请按文档从插件索引重新安装。',
      'update.reason.not-installed': 'DSH 没有把本插件列为当前 profile 的安装，无法自动更新。',
      'update.reason.manager-unavailable': 'DSH 插件管理器不可用，无法自动更新。',
      'update.reason.unsupported-source': '更新索引中的版本不是可用的 Git 来源。',
      'update.reason.unknown': '当前安装方式无法使用站内一键更新。',
      'version.mismatch': '前后端版本未对齐：页面 v{client}，宿主 v{host}。请完全退出并重新打开 DSH。',
    }

    const en = {
      'panel': 'AI Passport',
      'title': 'AI Passport',
      'subtitle': 'Set the badge home avatar, name and role in DSH, build and flash a personalized image, then provision Wi‑Fi, bind Context Hub through Feishu and acknowledge notifications.',
      'loading': 'Reading the local badge configuration…',
      'refresh': 'Refresh status',
      'refreshing': 'Refreshing…',
      'profile.title': '0 · Badge home profile',
      'profile.intro': 'Set the badge home avatar, display name and role here. Build personalized firmware saves the current profile first, compiles an image for that profile, then lets you flash it once. The profile stays on this computer.',
      'profile.avatar': 'Avatar (64 × 64 pixels)',
      'profile.avatarPick': 'Choose image',
      'profile.avatarHint': 'PNG, JPEG or WebP. The image is cropped and converted to neon-green pixel art. An uploaded avatar is static; without an upload the firmware’s current animated avatar stays.',
      'profile.avatarUseCurrent': 'Use the firmware’s current avatar',
      'profile.avatarChosen': 'Custom avatar selected; it will be written when you save or build.',
      'profile.avatarCurrent': 'Current: firmware built-in avatar.',
      'profile.avatarCustom': 'Current: saved custom avatar.',
      'profile.avatarWillUseCurrent': 'Selected: use the firmware’s current avatar after saving (not applied yet).',
      'profile.avatarEmpty': 'Built-in avatar',
      'profile.avatarError': 'Could not read that image. Choose a PNG, JPEG or WebP file.',
      'profile.name': 'Display name',
      'profile.namePh': 'e.g. John',
      'profile.fitHint': 'Both lines are centred on a 240 px screen. Keep them to roughly 8 and 18 CJK characters at most; longer text may be clipped on the badge.',
      'profile.fitWarning': 'This is longer than recommended and may be clipped on the badge. Shorten it or continue after checking.',
      'profile.titleLabel': 'Role / introduction',
      'profile.titlePh': 'e.g. Founder ｜ CEO',
      'profile.memberId': 'Member ID',
      'profile.memberIdPh': 'Empty generates one, e.g. john',
      'profile.memberIdHint': 'Used for the BLUFI device name and backend token mapping. Empty generates one from the display name. For cloud recordings the server token name must be <member-id>-passport-01.',
      'profile.idf': 'ESP-IDF export.sh path',
      'profile.idfHint': 'Used to compile and flash the personalized image. Empty tries ~/esp/esp-idf-v5.5.3/export.sh. Every person building a badge needs ESP-IDF 5.5.3 locally.',
      'profile.advanced': 'Advanced settings',
      'profile.save': 'Save profile',
      'profile.saving': 'Saving…',
      'profile.build': 'Build personalized firmware',
      'profile.building': 'Building…',
      'profile.flash': 'Flash badge',
      'profile.flashing': 'Flashing…',
      'profile.confirm': 'I confirm: write this personalized image to the selected badge. Writing from 0x0 may reset NVS settings such as Wi‑Fi and brightness. storage is normally outside the merged image, but the first upgrade from the old partition layout formats storage recordings.',
      'profile.confirmTarget': 'Flash target: {port} · firmware {sha}…',
      'profile.port': 'USB flash port',
      'profile.portNone': 'No USB serial port found. Connect a data cable and refresh before flashing.',
      'profile.portHint': 'Close serial monitors or other programs using this port before flashing.',
      'profile.needIdf': 'ESP-IDF export.sh was not found. Install / activate ESP-IDF 5.5.3, or enter its absolute path under Advanced settings.',
      'profile.idfHelp': 'ESP-IDF installation guide',
      'profile.needSource': 'This plugin installation does not include the Nil Passport firmware source, so it cannot build a personalized image. Install from the full repository or configure firmwareRoot.',
      'profile.noBinding': 'Context Hub is not bound yet: a firmware built now will not include the Agent inbox token. Complete step 3 below, then build again.',
      'profile.saved': 'Profile saved.',
      'profile.buildStarted': 'Building the personalized firmware. Keep DSH open; the first build can take several minutes.',
      'profile.builtReady': 'Personalized firmware built: {size} KB, SHA-256 prefix {sha}…',
      'profile.builtStale': 'The profile changed. Build it again before flashing.',
      'profile.builtNone': 'No personalized firmware built yet.',
      'profile.buildFailed': 'Build failed: {message}',
      'profile.flashDone': 'Flashing finished and the badge will restart. Local Wi‑Fi, brightness and similar settings may be reset.',
      'profile.flashFailed': 'Flashing failed: {message}',
      'profile.flashNeedConfirm': 'Check the flash confirmation first.',
      'profile.flashNeedBuild': 'Build the latest personalized firmware first.',
      'profile.planNote': 'Flashing writes the compiled merged image from 0x0. Recording storage is outside the merged image; the first upgrade from the old layout formats it.',
      'device.title': '1 · Discover badge',
      'device.found': 'USB badge serial port found',
      'device.none': 'No USB badge serial port detected',
      'device.hint': 'Connect a data cable and keep the badge powered on. If it is missing, reconnect it and refresh.',
      'device.idHint': 'Suggested device ID: {id}',
      'device.usbOnly': 'This serial port is for flashing the personalized image from Badge home profile above. Wi‑Fi is still written through Bluetooth provisioning; nothing here writes Wi‑Fi or tokens over USB.',
      'wifi.title': '2 · Self-hosted Bluetooth provisioning',
      'wifi.intro': 'Provision directly inside the DSH panel: the Host uses local CoreBluetooth (macOS) to connect to the AI Passport BLUFI GATT service. No browser tab or official mini program is needed. The SSID and password are encrypted locally before reaching the badge.',
      'wifi.step1': 'Keep the badge on. On the current firmware, long-press Down to enter BLUFI Setup advertising.',
      'wifi.step2': 'Click “Scan for AI Passport” and choose a badge that is advertising BLUFI Setup.',
      'wifi.step3': 'Enter the 2.4 GHz Wi‑Fi and click “Connect and write Wi‑Fi”. The result appears directly below.',
      'wifi.scan': 'Scan for AI Passport',
      'wifi.scanning': 'Scanning for nearby badges…',
      'wifi.device': 'Choose AI Passport',
      'wifi.deviceOption': '{name} · {rssi} dBm · {id}',
      'wifi.ssid': 'Wi‑Fi name (SSID)',
      'wifi.ssidPh': '2.4 GHz Wi‑Fi only',
      'wifi.password': 'Wi‑Fi password',
      'wifi.passwordPh': 'Leave empty for an open network',
      'wifi.connect': 'Connect and write Wi‑Fi',
      'wifi.connecting': 'Negotiating security and joining Wi‑Fi… (up to about 45 seconds)',
      'wifi.noDevices': 'No AI Passport found. Keep the badge powered on, long-press Down to enter BLUFI Setup advertising, then try again.',
      'wifi.nativeConnected': 'Last provisioning succeeded: {ssid}',
      'wifi.nativeFailed': 'Last provisioning did not complete: {message}',
      'wifi.nativeNever': 'No direct DSH provisioning result yet. This tool never stores your Wi‑Fi password.',
      'wifi.macOnly': 'Direct provisioning in DSH currently supports macOS only. Use the browser fallback below.',
      'wifi.browserFallback': 'Browser fallback (also available on macOS)',
      'wifi.launch': 'Start self-hosted provisioning',
      'wifi.launching': 'Starting the local provisioning page…',
      'wifi.open': 'Open self-hosted provisioning page',
      'wifi.copyLink': 'Copy provisioning link',
      'wifi.active': 'The local provisioning page is running on 127.0.0.1 only. Open it in Chrome or Edge; no official mini program is needed.',
      'wifi.introPage': 'The browser fallback starts a token-scoped localhost page and needs Web Bluetooth in Chrome or Edge.',
      'wifi.never': 'No self-hosted provisioning result yet. This tool never stores your Wi-Fi password.',
      'wifi.resultConnected': 'Last provisioning succeeded: {ssid}',
      'wifi.resultFailed': 'Last provisioning did not complete: {message}',
      'wifi.fallback': 'FoloToy official WeChat mini program (fallback)',
      'wifi.guide': 'Open the official guide',
      'wifi.miniProgram': 'Copy official mini program link',
      'wifi.copied': 'Copied',
      'wifi.note': 'On first use, macOS may ask for Bluetooth permission; allow AI Passport BLE. The browser fallback needs Web Bluetooth in Chrome or Edge. The official mini program is only a last-resort fallback.',
      'bind.title': '3 · Context Hub and Feishu binding',
      'bind.intro': 'A company admin creates a one-time enrollment code. This panel then uses the Context Hub passport enrollment flow to bind the badge to your Feishu identity.',
      'bind.appHint': 'Feishu sign-in reuses the OAuth app already configured by the Context Hub gateway, so this plugin does not need another Feishu app. To let more people sign in, add them to the app availability in the Feishu developer console. Manage the dedicated app from the DSH Context Hub plugin.',
      'bind.company': 'Admin company on this computer',
      'bind.noCompany': 'No local Agent Company admin credential was found. Ask an admin on another computer for an enrollment code and paste it below.',
      'bind.role': 'Role / title (optional)',
      'bind.rolePh': 'e.g. Founder / Product manager',
      'bind.generate': 'Create one-time enrollment code',
      'bind.generating': 'Creating enrollment code…',
      'bind.codeOnce': 'The code is shown only once. Copy it and paste it below.',
      'bind.expires': 'Valid until {time}',
      'bind.copyCode': 'Copy code',
      'bind.code': 'One-time enrollment code',
      'bind.codePh': 'Paste the admin’s enrollment code',
      'bind.deviceId': 'Device ID',
      'bind.deviceName': 'Badge name',
      'bind.deviceNamePh': 'e.g. John’s AI Passport',
      'bind.endpoint': 'Context Hub gateway',
      'bind.start': 'Open Feishu authorization',
      'bind.starting': 'Starting authorization…',
      'bind.pendingTitle': 'Waiting for Feishu authorization',
      'bind.pendingHint': 'Open the Feishu authorization page and approve with your Feishu account. This page refreshes automatically.',
      'bind.openAuth': 'Open Feishu authorization page',
      'bind.userCode': 'Verification code: {code}',
      'bind.waiting': 'Waiting for authorization…',
      'bind.cancel': 'Cancel authorization',
      'bind.approved': 'Feishu binding succeeded. The device token is stored safely on this computer.',
      'bind.generated': 'One-time enrollment code created.',
      'bind.started': 'Feishu authorization started. Open the authorization page to continue.',
      'bind.expired': 'The authorization expired. Generate or enter an enrollment code again.',
      'bind.cleared': 'Removed the locally stored badge binding.',
      'bind.boundTitle': 'Context Hub badge bound',
      'bind.person': 'Feishu identity',
      'bind.network': 'Network',
      'bind.device': 'Badge',
      'bind.gateway': 'Gateway',
      'bind.clear': 'Clear local binding',
      'bind.confirmClear': 'Confirm clearing local binding',
      'bind.clearHint': 'Clearing only removes the device token from this computer; it does not automatically revoke the device record on the gateway.',
      'notif.title': 'Computer-side badge notifications',
      'notif.intro': 'This panel uses the locally stored device token to read your passport notifications from Context Hub. It is a host-side inbox for now; once badge firmware is connected it will consume the same notifications.',
      'notif.refresh': 'Fetch notifications',
      'notif.loading': 'Fetching notifications…',
      'notif.empty': 'No badge notifications.',
      'notif.unread': '{n} unacknowledged',
      'notif.ack': 'Acknowledge',
      'notif.acking': 'Acknowledging…',
      'notif.acked': 'Acknowledged',
      'notif.note': 'This only sends a read/acknowledgement receipt (ACK). It does not approve or reject an item. Approval decisions and voice feedback require the later Hub protocol and badge firmware.',
      'notif.created': 'Created',
      'notif.source': 'Source member',
      'notif.kind.approval': 'Approval',
      'notif.kind.todo': 'To-do',
      'notif.kind.notice': 'Notice',
      'notif.kind.message': 'Message',
      'notif.kind.other': 'Activity',
      'update.check': 'Check for updates',
      'update.checkAgain': 'Check again',
      'update.checking': 'Checking…',
      'update.available': 'Version v{version} is available',
      'update.latest': 'Up to date',
      'update.updateTo': 'Update to v{version}',
      'update.updatingHint': 'Installing the new release from GitHub. The AI Passport panel briefly disappears from the sidebar and plugin list (1–3 minutes). Please wait and do not install again from Discover.',
      'update.installed': 'v{version} installed. Refreshing…',
      'update.restartRequired': 'v{version} installed. Restart DSH to apply it.',
      'update.lastUpdated': 'Last update v{from} → v{to} completed.',
      'update.lastFailed': 'Last update to v{to} did not finish: {message}',
      'update.lastIncomplete': 'Last update to v{to} did not finish. Check for updates again, and do not reinstall from Discover while an update is running.',
      'update.failed': 'Update check failed',
      'update.failedShort': 'Action failed: {message}',
      'update.networkRetry': 'The connection dropped. Checking whether the new version is installed…',
      'update.verifyFailed': 'Could not confirm the new version. Quit and reopen DSH completely, then confirm the @foldingspaceintelligence/dsh-ai-passport version in Plugins.',
      'update.timeout': 'Timed out waiting for the new version. Quit and reopen DSH completely, then confirm in Plugins that only the new AI Passport plugin remains.',
      'update.reason.registry': 'This is an npm installation. Check and update it from the DSH Plugins page.',
      'update.reason.not-git': 'This is not a commit-pinned Git install, so the in-plugin updater cannot replace it. Reinstall from the plugin index as documented.',
      'update.reason.not-installed': 'DSH does not list this plugin as installed in the current profile.',
      'update.reason.manager-unavailable': 'The DSH plugin manager is unavailable.',
      'update.reason.unsupported-source': 'The listed version is not a usable Git source.',
      'update.reason.unknown': 'This installation cannot use the in-plugin updater.',
      'version.mismatch': 'Frontend and Host versions differ: page v{client}, Host v{host}. Quit and reopen DSH completely.',
    }

    const CSS = `
.ch-page{height:100%;overflow-y:auto;overflow-x:hidden;padding:26px 28px 44px;box-sizing:border-box;background:var(--dsw-alias-bg-base);color:var(--dsw-alias-label-primary);font-size:14px;line-height:1.55;overscroll-behavior:contain}
.ch-inner{max-width:1080px;margin:0 auto}
.ch-head{display:flex;flex-wrap:wrap;gap:12px;align-items:flex-start;margin-bottom:18px}
.ch-head h1{margin:0 0 4px;font-size:26px;line-height:1.25;letter-spacing:-.02em}
.ch-head p{margin:0;color:var(--dsw-alias-label-secondary);max-width:760px}
.ch-badge{display:inline-flex;align-items:center;gap:5px;padding:3px 9px;border-radius:99px;font-size:12px;border:1px solid var(--dsw-alias-border-l1);color:var(--dsw-alias-label-secondary);white-space:nowrap}
.ch-badge.good{color:#147a4b;border-color:color-mix(in srgb,#147a4b 35%,transparent);background:color-mix(in srgb,#147a4b 8%,transparent)}
.ch-card{padding:18px;border:1px solid var(--dsw-alias-border-l1);border-radius:14px;background:var(--dsw-alias-bg-layer-1);margin-bottom:16px}
.ch-form{display:grid;gap:12px}
.ch-form label{display:grid;gap:6px;font-size:12px;font-weight:650}
.ch-input{width:100%;box-sizing:border-box;height:38px;border-radius:9px;border:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-2);color:inherit;padding:0 11px;font:inherit}
.ch-actions{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.ch-btn{appearance:none;border:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-2);color:inherit;border-radius:8px;height:34px;padding:0 13px;font:inherit;font-weight:600;cursor:pointer;text-decoration:none;display:inline-flex;align-items:center;justify-content:center;gap:5px;box-sizing:border-box}
.ch-btn:disabled{opacity:.5;cursor:default}
.ch-btn.primary{color:#fff;border-color:#146ef5;background:#146ef5}
.ch-btn.ghost{background:transparent}
.ch-sub{font-size:12px;color:var(--dsw-alias-label-secondary)}
.ch-error{padding:10px 12px;border-radius:9px;margin-bottom:12px;color:#b42318;background:color-mix(in srgb,#b42318 8%,transparent);border:1px solid color-mix(in srgb,#b42318 25%,transparent);overflow-wrap:anywhere}
.ch-notice{padding:10px 12px;border-radius:9px;margin-bottom:12px;color:#147a4b;background:color-mix(in srgb,#147a4b 8%,transparent);border:1px solid color-mix(in srgb,#147a4b 25%,transparent)}
.ch-warn{padding:10px 12px;border-radius:9px;margin-bottom:12px;color:#8d5a00;background:color-mix(in srgb,#b7791f 10%,transparent);border:1px solid color-mix(in srgb,#b7791f 25%,transparent)}
.ch-network-list{display:grid;gap:7px;margin:7px 0 0}
.ch-network{display:flex;align-items:center;gap:8px;padding:9px 10px;border:1px solid var(--dsw-alias-border-l1);border-radius:9px;background:var(--dsw-alias-bg-layer-2);cursor:pointer}
.ch-network.selected{border-color:#146ef5;box-shadow:0 0 0 1px #146ef5 inset}
.ch-network input{margin:0}
.ch-stats{display:flex;flex-wrap:wrap;gap:8px;margin:12px 0}
.ch-stat{min-width:120px;flex:1;padding:10px 12px;border:1px solid var(--dsw-alias-border-l1);border-radius:10px;background:var(--dsw-alias-bg-layer-2)}
.ch-stat b{display:block;font-size:20px;line-height:1.2}
.ch-section-title{display:flex;align-items:center;gap:8px;margin:22px 0 10px;font-size:18px}
.ch-org{border:1px solid var(--dsw-alias-border-l1);border-radius:12px;background:var(--dsw-alias-bg-layer-1);margin-bottom:11px;overflow:hidden}
.ch-org > summary{list-style:none;cursor:pointer;padding:13px 15px;display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.ch-org > summary::-webkit-details-marker{display:none}
.ch-org > summary::before{content:'▸';color:var(--dsw-alias-label-secondary)}
.ch-org[open] > summary::before{content:'▾'}
.ch-org-name{font-weight:700;font-size:16px}
.ch-org-body{padding:0 15px 15px;border-top:1px solid var(--dsw-alias-border-l1)}
.ch-org-about{margin:10px 0 0;color:var(--dsw-alias-label-secondary);font-size:12px;overflow-wrap:anywhere}
.ch-cols{display:grid;grid-template-columns:minmax(0,1.25fr) minmax(0,1fr);gap:12px;margin-top:12px}
.ch-block{min-width:0;padding:11px 12px;border:1px solid var(--dsw-alias-border-l1);border-radius:10px;background:var(--dsw-alias-bg-layer-2)}
.ch-block h4{margin:0 0 7px;font-size:12px;color:var(--dsw-alias-label-secondary);letter-spacing:.02em}
.ch-dept{padding:6px 0;border-top:1px dashed var(--dsw-alias-border-l1)}
.ch-dept:first-of-type{border-top:0;padding-top:0}
.ch-dept-name{font-weight:650;font-size:13px}
.ch-dept-sub{font-size:12px;color:var(--dsw-alias-label-secondary);margin-left:6px}
.ch-person{display:flex;flex-wrap:wrap;gap:4px 8px;align-items:baseline;padding:3px 0 3px 9px;border-left:2px solid color-mix(in srgb,#146ef5 30%,transparent);margin:3px 0 3px 5px}
.ch-person b{font-size:12px}
.ch-chip{display:inline-flex;align-items:center;gap:4px;padding:1px 6px;border-radius:99px;background:var(--dsw-alias-bg-layer-1);border:1px solid var(--dsw-alias-border-l1);font-size:11px;color:var(--dsw-alias-label-secondary);white-space:nowrap}
.ch-mini-list{display:grid;gap:5px;margin:0;padding:0;list-style:none}
.ch-mini-list li{font-size:12px;overflow-wrap:anywhere}
.ch-empty{font-size:12px;color:var(--dsw-alias-label-secondary);padding:5px 0}
.ch-context-item{padding:12px 14px;border:1px solid var(--dsw-alias-border-l1);border-radius:11px;background:var(--dsw-alias-bg-layer-1);margin-bottom:9px}
.ch-context-head{display:flex;flex-wrap:wrap;align-items:center;gap:7px;margin-bottom:4px}
.ch-context-title{font-weight:700;overflow-wrap:anywhere}
.ch-context-body{white-space:pre-wrap;overflow-wrap:anywhere;color:var(--dsw-alias-label-secondary);font-size:13px}
.ch-code{font-size:22px;font-weight:700;letter-spacing:.16em;padding:4px 9px;border-radius:8px;background:var(--dsw-alias-bg-layer-2);border:1px solid var(--dsw-alias-border-l1);white-space:nowrap}
.ch-code-inline{font-size:12px;padding:2px 6px;border-radius:6px;background:var(--dsw-alias-bg-layer-2);border:1px solid var(--dsw-alias-border-l1);overflow-wrap:anywhere}
.ch-endpoint{overflow-wrap:anywhere;font-size:12px;color:var(--dsw-alias-label-secondary)}
.ch-app-head{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.ch-app-head h2{margin:0;font-size:18px}
.ch-app-folded>summary{display:flex;flex-wrap:wrap;align-items:center;gap:8px;cursor:pointer;list-style:none}
.ch-app-folded>summary::-webkit-details-marker{display:none}
.ch-app-folded>summary::before{content:'▸';display:inline-block;font-size:14px;color:var(--dsw-alias-label-secondary);transition:transform .15s}
.ch-app-folded[open]>summary::before{transform:rotate(90deg)}
.ch-app-summary-title{font-size:18px;font-weight:650}
.ch-app-expanded{margin-top:10px}
.ch-app-body{display:flex;flex-wrap:wrap;gap:16px;align-items:flex-start;margin-top:10px}
.ch-app-main{flex:1;min-width:230px}
.ch-app-qr{flex:0 0 auto}
.ch-app-qr img{display:block;width:190px;height:190px;padding:7px;box-sizing:border-box;border-radius:12px;background:#fff;border:1px solid var(--dsw-alias-border-l1)}
.ch-app-meta{display:grid;gap:4px;margin:7px 0}
.ch-app-meta b{font-size:12px;color:var(--dsw-alias-label-secondary);font-weight:600}
.ch-head-tools{display:inline-flex;flex-wrap:wrap;gap:8px;align-items:center;margin-left:auto}
.ch-version{display:inline-block;border:1px solid var(--dsw-alias-border-l1);border-radius:7px;font-size:13px;line-height:1.5;vertical-align:middle;padding:1px 7px;font-variant-numeric:tabular-nums}
.ch-version-button{display:inline-flex;align-items:center;gap:5px;cursor:pointer;background:var(--dsw-alias-bg-layer-1);color:var(--dsw-alias-label-primary);font-family:inherit}
.ch-version-button:hover:not(:disabled){border-color:var(--dsw-alias-brand-primary);background:color-mix(in srgb,var(--dsw-alias-brand-primary) 8%,var(--dsw-alias-bg-layer-1))}
.ch-version-button:disabled{cursor:default;opacity:.8}
.ch-version-button.available{border-color:var(--dsw-alias-brand-primary);color:var(--dsw-alias-brand-primary);font-weight:600}
.ch-version-icon{font-size:14px;line-height:1}
.ch-update{display:inline-flex;flex-wrap:wrap;align-items:center;gap:6px 8px}
.ch-update-status{max-width:360px;font-size:12px;line-height:1.45;text-align:left;color:var(--dsw-alias-label-secondary);overflow-wrap:anywhere}
.ch-update-status.error{color:var(--dsw-alias-state-error-primary)}
.ch-update-status.warn{color:var(--dsw-alias-state-warn-primary)}
.ch-profile{display:grid;grid-template-columns:minmax(0,1fr) 140px;gap:20px;align-items:start}
.ch-profile-fields{display:grid;gap:12px;min-width:0}
.ch-profile-preview{display:grid;justify-items:center;gap:8px;padding:12px;border:1px solid var(--dsw-alias-border-l1);border-radius:12px;background:var(--dsw-alias-bg-layer-2)}
.ch-profile-avatar{display:block;width:112px;height:112px;object-fit:contain;image-rendering:pixelated;background:#000;border:1px solid var(--dsw-alias-border-l1);border-radius:8px}
.ch-profile-avatar-empty{display:flex;align-items:center;justify-content:center;width:112px;height:112px;border:1px dashed var(--dsw-alias-border-l1);border-radius:8px;color:var(--dsw-alias-label-secondary);font-size:12px;text-align:center;background:#000}
.ch-profile-advanced{border-top:1px solid var(--dsw-alias-border-l1);padding-top:10px}
.ch-profile-advanced summary{cursor:pointer;color:var(--dsw-alias-label-secondary);font-size:12px}
.ch-profile-advanced-fields{display:grid;gap:11px;margin-top:11px}
.ch-profile-status{font-size:12px;color:var(--dsw-alias-label-secondary);overflow-wrap:anywhere}
.ch-confirm{display:flex;align-items:flex-start;gap:8px;font-size:12px;color:var(--dsw-alias-label-secondary);cursor:pointer}
.ch-confirm input{margin:3px 0 0}
.ch-file{display:inline-flex;align-items:center;gap:8px;font-size:12px;color:var(--dsw-alias-label-secondary);font-weight:400}
.ch-file input{max-width:190px}
@media (max-width:760px){.ch-profile{grid-template-columns:minmax(0,1fr)}.ch-profile-preview{grid-auto-flow:column;justify-content:start}}
@media (max-width:760px){.ch-page{padding:18px 14px 34px}.ch-cols{grid-template-columns:minmax(0,1fr)}}
`

    function PassportIcon({ size = 16 }) {
      return h('svg', { width: size, height: size, viewBox: '0 0 36 36', fill: 'none', 'aria-hidden': true },
        h('rect', { x: 8, y: 4.5, width: 20, height: 27, rx: 5, fill: '#238A6B' }),
        h('rect', { x: 11.5, y: 8, width: 13, height: 13, rx: 1.8, fill: '#0C2D24' }),
        h('rect', { x: 14.6, y: 11.5, width: 2.4, height: 2.6, rx: 0.7, fill: '#8CF4BD' }),
        h('rect', { x: 19, y: 11.5, width: 2.4, height: 2.6, rx: 0.7, fill: '#8CF4BD' }),
        h('path', { d: 'M14.4 17.4c1.9 1.9 5.3 1.9 7.2 0', stroke: '#8CF4BD', strokeWidth: 1.4, strokeLinecap: 'round' }),
        h('rect', { x: 15.3, y: 23.4, width: 5.4, height: 2.4, rx: 1.2, fill: '#58D69D' }),
        h('path', { d: 'M13 4.5h10', stroke: '#91F5C2', strokeOpacity: 0.55, strokeWidth: 1.2, strokeLinecap: 'round' }))
    }

    function fmt(value) {
      if (!value) return '—'
      const date = new Date(value)
      if (Number.isNaN(date.getTime())) return String(value)
      return date.toLocaleString()
    }

    function UpdateControl({ t, lastUpdate }) {
      const [phase, setPhase] = React.useState('idle')
      const [info, setInfo] = React.useState(null)
      const [message, setMessage] = React.useState('')
      const alive = React.useRef(true)
      const timers = React.useRef([])
      React.useEffect(() => {
        alive.current = true
        return () => {
          alive.current = false
          for (const timer of timers.current) clearTimeout(timer)
          timers.current = []
        }
      }, [])
      const wait = ms => new Promise(resolve => { timers.current.push(setTimeout(resolve, ms)) })
      const fetchTimed = (url, options = {}, timeoutMs = 20000) => {
        const signal = typeof AbortSignal !== 'undefined' && typeof AbortSignal.timeout === 'function' ? AbortSignal.timeout(timeoutMs) : undefined
        return fetch(url, signal ? { ...options, signal } : options)
      }
      const reasonText = payload => {
        const key = `update.reason.${payload?.reasonCode || 'unknown'}`
        const translated = t(key)
        return translated === key ? t('update.reason.unknown') : translated
      }
      const check = async () => {
        setPhase('checking')
        setMessage('')
        try {
          const response = await fetchTimed('ai-passport/update-check', { headers: { accept: 'application/json' }, cache: 'no-store' }, 30000)
          const payload = await response.json().catch(() => null)
          if (!alive.current) return
          if (!response.ok || !payload || payload.ok !== true) throw new Error(payload?.error || `HTTP ${response.status}`)
          setInfo(payload)
          if (!payload.hasUpdate) setPhase('latest')
          else if (!payload.canUpdate) setPhase('blocked')
          else setPhase('available')
        } catch (error) {
          if (!alive.current) return
          setPhase('error')
          setMessage(String(error?.message || error))
        }
      }
      const isInstalled = async target => {
        try {
          const response = await fetchTimed('ai-passport/status', { headers: { accept: 'application/json' }, cache: 'no-store' }, 5000)
          const payload = await response.json().catch(() => null)
          return response.ok && payload?.ok === true && payload.pluginVersion === target
        } catch { return false }
      }
      const waitForInstalled = async target => {
        const deadline = Date.now() + 300000
        while (alive.current && Date.now() < deadline) {
          await wait(1500)
          if (!alive.current) return false
          if (await isInstalled(target)) return true
        }
        return false
      }
      const finish = () => {
        if (!alive.current) return
        setPhase('installed')
        timers.current.push(setTimeout(() => { if (alive.current) window.location.reload() }, 900))
      }
      const update = async () => {
        const target = info?.latest
        if (!target) return
        setPhase('updating')
        setMessage('')
        let response = null
        let result = null
        let transportError = null
        try {
          response = await fetchTimed('ai-passport/update', {
            method: 'POST',
            headers: { 'content-type': 'application/json', accept: 'application/json' },
            body: JSON.stringify({ version: target }),
          }, 300000)
          result = await response.json().catch(() => null)
        } catch (error) { transportError = error }
        if (!alive.current) return
        if (result && result.ok === false) {
          if (await isInstalled(target)) { finish(); return }
          if (!alive.current) return
          setPhase('error')
          setMessage(String(result.error || result.message || t('update.failed')))
          return
        }
        if (!response || !response.ok || !result || result.ok !== true) {
          // Replacing this plugin can drop its own HTTP response. Verify the installed version instead of assuming failure.
          setMessage(t('update.networkRetry'))
          const installed = await waitForInstalled(target)
          if (!alive.current) return
          if (installed) { finish(); return }
          setPhase('error')
          setMessage(transportError ? String(transportError.message || transportError) : (result?.error || `HTTP ${response?.status || '?'}`))
          return
        }
        if (result.upToDate) { setPhase('latest'); return }
        if (result.restartRequired) { setPhase('restart'); return }
        const installed = await waitForInstalled(target)
        if (!alive.current) return
        if (installed) finish()
        else { setPhase('error'); setMessage(t('update.verifyFailed')) }
      }
      const busy = phase === 'checking' || phase === 'updating' || phase === 'installed'
      const onClick = () => {
        if (phase === 'available') void update()
        else if (!busy) void check()
      }
      const ariaLabel = phase === 'available' ? t('update.updateTo').replace('{version}', info?.latest || '') : t('update.check')
      let buttonText = `v${clientVersion}`
      let icon = '↻'
      if (phase === 'available') { buttonText = `v${clientVersion} → v${info?.latest || '?'}`; icon = '↓' }
      else if (phase === 'checking') icon = '…'
      else if (phase === 'updating' || phase === 'installed') icon = '…'
      else if (phase === 'latest') icon = '✓'
      else if (phase === 'blocked' || phase === 'restart' || phase === 'error') icon = '↻'
      let status = ''
      let tone = ''
      if (phase === 'available') status = ''
      else if (phase === 'latest') status = t('update.latest')
      else if (phase === 'blocked') { status = reasonText(info || {}); tone = 'warn' }
      else if (phase === 'checking') { status = t('update.checking'); tone = 'info' }
      else if (phase === 'updating') { status = message || t('update.updatingHint'); tone = 'info' }
      else if (phase === 'installed') status = t('update.installed').replace('{version}', info?.latest || '')
      else if (phase === 'restart') { status = t('update.restartRequired').replace('{version}', info?.latest || ''); tone = 'info' }
      else if (phase === 'error') { status = t('update.failedShort').replace('{message}', message || t('update.failed')); tone = 'error' }
      // The HMR reload replaces this component, so a finished update must be
      // recognized from the Host's persisted status rather than local state.
      if (phase === 'idle' && lastUpdate) {
        if (lastUpdate.phase === 'updated' && lastUpdate.to === clientVersion) {
          status = t('update.lastUpdated').replace('{from}', lastUpdate.from || '?').replace('{to}', lastUpdate.to)
          tone = 'info'
        } else if (lastUpdate.phase === 'failed' && lastUpdate.from === clientVersion) {
          status = t('update.lastFailed').replace('{to}', lastUpdate.to || '?').replace('{message}', lastUpdate.message || t('update.failed'))
          tone = 'warn'
        } else if ((lastUpdate.phase === 'updating' || lastUpdate.phase === 'restart-required') && lastUpdate.from === clientVersion) {
          status = t('update.lastIncomplete').replace('{to}', lastUpdate.to || '?')
          tone = 'warn'
        }
      }
      if (phase === 'blocked' && info?.detail) status += ` (${info.detail})`
      return h('div', { className: 'ch-update' },
        h('button', {
          type: 'button',
          className: 'ch-version ch-version-button' + (phase === 'available' ? ' available' : ''),
          disabled: busy,
          onClick,
          title: ariaLabel,
          'aria-label': ariaLabel,
          'data-ai-passport-update': phase,
        }, h('span', null, buttonText), h('span', { className: 'ch-version-icon', 'aria-hidden': 'true' }, icon)),
        status && h('span', { className: `ch-update-status ${tone}`, role: tone === 'error' ? 'alert' : 'status' }, status))
    }

    const AVATAR_RGB = [[0, 0, 0], [19, 84, 7], [35, 158, 12], [57, 255, 20]]

    function bytesToBase64(bytes) {
      let binary = ''
      for (let i = 0; i < bytes.length; i += 0x8000) {
        binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000))
      }
      return btoa(binary)
    }

    function cellsFromBase64(text) {
      if (!text || typeof atob !== 'function') return null
      try {
        const binary = atob(text)
        if (binary.length !== 64 * 64) return null
        const cells = new Uint8Array(4096)
        for (let i = 0; i < cells.length; i++) {
          const value = binary.charCodeAt(i)
          if (value > 3) return null
          cells[i] = value
        }
        return cells
      } catch { return null }
    }

    /**
     * Convert 64 × 64 RGBA pixels into four neon-on-black levels. This runs in
     * the browser right after the user picks an image, so the Host never needs
     * an image-decoding dependency and only receives validated cell bytes.
     */
    function quantiseAvatar(rgba, width, height) {
      if (width !== 64 || height !== 64 || !rgba || rgba.length !== 4096 * 4) throw new Error('avatar must be 64 × 64 RGBA')
      const luminance = new Float32Array(4096)
      const cells = new Uint8Array(4096)
      let minimum = 255, maximum = 0, opaque = 0
      for (let i = 0; i < 4096; i++) {
        const offset = i * 4
        if (rgba[offset + 3] < 16) { luminance[i] = -1; continue }
        const value = rgba[offset] * 0.2126 + rgba[offset + 1] * 0.7152 + rgba[offset + 2] * 0.0722
        luminance[i] = value
        if (value < minimum) minimum = value
        if (value > maximum) maximum = value
        opaque++
      }
      if (!opaque) return cells
      const range = maximum - minimum
      let mean = 0
      for (let i = 0; i < 4096; i++) {
        if (luminance[i] < 0) continue
        mean += range < 1 ? luminance[i] / 255 : (luminance[i] - minimum) / range
      }
      mean /= opaque
      const invert = mean > 0.58
      for (let i = 0; i < 4096; i++) {
        if (luminance[i] < 0) { cells[i] = 0; continue }
        let value = range < 1 ? luminance[i] / 255 : (luminance[i] - minimum) / range
        if (invert) value = 1 - value
        cells[i] = value < 0.2 ? 0 : value < 0.48 ? 1 : value < 0.78 ? 2 : 3
      }
      return cells
    }

    function previewCells(cells) {
      if (!(cells instanceof Uint8Array) || cells.length !== 4096 || typeof document === 'undefined') return ''
      const canvas = document.createElement('canvas')
      canvas.width = 64
      canvas.height = 64
      const context = canvas.getContext('2d')
      if (!context) return ''
      const image = context.createImageData(64, 64)
      for (let i = 0; i < 4096; i++) {
        const rgb = AVATAR_RGB[cells[i]] || AVATAR_RGB[0]
        image.data[i * 4] = rgb[0]
        image.data[i * 4 + 1] = rgb[1]
        image.data[i * 4 + 2] = rgb[2]
        image.data[i * 4 + 3] = 255
      }
      context.putImageData(image, 0, 0)
      return canvas.toDataURL('image/png')
    }

    function previewFromStored(text) {
      const cells = cellsFromBase64(text)
      return cells ? previewCells(cells) : ''
    }

    function HomeProfile({ t, info, send, getStatus }) {
      const initial = info?.personalization || {}
      const initialProfile = initial.profile || {}
      const [form, setForm] = React.useState({
        name: initialProfile.name || '',
        title: initialProfile.title || '',
        id: initialProfile.saved ? (initialProfile.id || '') : '',
        idfExport: initial.settings?.idfExport || '',
        avatarCells: initialProfile.avatarCells || null,
        avatarPreview: initialProfile.avatarCells ? previewFromStored(initialProfile.avatarCells) : '',
      })
      const [data, setData] = React.useState(initial)
      const [busy, setBusy] = React.useState('')
      const [error, setError] = React.useState('')
      const [notice, setNotice] = React.useState('')
      const [port, setPort] = React.useState((info?.ports || [])[0]?.path || '')
      const [confirm, setConfirm] = React.useState(false)

      const ports = info?.ports || []
      const effectivePort = ports.some(item => item.path === port) ? port : (ports[0]?.path || '')
      const profile = data?.profile || initialProfile
      const build = data?.build || {}
      const flash = data?.flash || {}
      const capabilities = data?.capabilities || {}
      const dirty = form.name.trim() !== profile.name || form.title.trim() !== profile.title
        || form.id.trim() !== profile.id || (form.avatarCells || null) !== (profile.avatarCells || null)
      const stale = build.phase === 'ready' && (build.stale || dirty)
      const sourceOk = capabilities.firmwareSource === true
      const idfOk = capabilities.idfExport?.configured === true
      const buildingNow = build.phase === 'staging' || build.phase === 'building'
      const flashingNow = flash.phase === 'flashing'
      const working = Boolean(busy) || buildingNow || flashingNow

      // A parent refresh replaces `info`; keep the profile card's build/flash
      // state in sync without overwriting fields the user is still editing.
      React.useEffect(() => {
        if (info?.personalization) setData(info.personalization)
      }, [info?.personalization])

      // A different USB port or a re-plugged enumeration invalidates any
      // earlier confirmation; the user must confirm the new target again.
      React.useEffect(() => { setConfirm(false) }, [effectivePort])

      // Long builds and flashes continue on the Host. Poll from an effect, not
      // only from the click handler, so leaving and re-entering this panel
      // resumes visible progress and terminal success/failure feedback.
      React.useEffect(() => {
        if (!buildingNow && !flashingNow) return undefined
        let stopped = false
        let timer = null
        const tick = async () => {
          try {
            const full = await getStatus()
            if (stopped) return
            const next = full.personalization
            if (!next) return
            setData(next)
            if (next.build?.phase === 'ready') {
              setNotice(''); setError(''); setConfirm(false)
            } else if (next.build?.phase === 'failed') {
              setNotice(''); setError(t('profile.buildFailed').replace('{message}', next.build.message || ''))
            }
            if (next.flash?.phase === 'done') {
              setConfirm(false); setNotice(t('profile.flashDone'))
            } else if (next.flash?.phase === 'failed') {
              setError(t('profile.flashFailed').replace('{message}', next.flash.message || ''))
            }
            const stillBuilding = next.build?.phase === 'staging' || next.build?.phase === 'building'
            const stillFlashing = next.flash?.phase === 'flashing'
            if (!stopped && (stillBuilding || stillFlashing)) timer = setTimeout(tick, 1500)
          } catch (e) {
            if (stopped) return
            setError(String(e?.message || e))
            timer = setTimeout(tick, 3000)
          }
        }
        timer = setTimeout(tick, 1200)
        return () => { stopped = true; clearTimeout(timer) }
      }, [buildingNow, flashingNow])

      function changeField(field, value) {
        setConfirm(false)
        setForm(previous => ({ ...previous, [field]: value }))
      }

      async function saveFields() {
        const payload = await send({
          action: 'save-profile', name: form.name, title: form.title, id: form.id.trim(),
          avatarCells: form.avatarCells || null, idfExport: form.idfExport.trim(),
        })
        const next = payload.personalization
        setConfirm(false)
        setData(next)
        setForm(previous => ({
          ...previous,
          name: next.profile.name, title: next.profile.title, id: next.profile.id,
          idfExport: next.settings?.idfExport || '',
        }))
        return next
      }

      async function save(event) {
        event?.preventDefault?.()
        if (working) return
        setBusy('save'); setError(''); setNotice('')
        try {
          await saveFields()
          setNotice(t('profile.saved'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function buildFirmware() {
        if (working) return
        setBusy('build'); setError(''); setNotice(t('profile.buildStarted'))
        try {
          await saveFields()
          const started = await send({ action: 'build-profile' })
          setData(started.personalization)
        } catch (e) { setNotice(''); setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function flashBadge() {
        if (working) return
        if (!confirm) { setError(t('profile.flashNeedConfirm')); return }
        if (!(build.phase === 'ready' && !stale)) { setError(t('profile.flashNeedBuild')); return }
        if (!effectivePort) { setError(t('profile.portNone')); return }
        setBusy('flash'); setError(''); setNotice('')
        try {
          const started = await send({ action: 'flash-profile', port: effectivePort, confirm: true })
          setData(started.personalization)
          setConfirm(false)
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function pickAvatar(event) {
        if (working) return
        const input = event?.currentTarget || event?.target
        const file = input?.files?.[0]
        if (!file) return
        setBusy('avatar'); setError(''); setNotice('')
        try {
          if (!/^image\/(png|jpeg|webp)$/i.test(file.type || '') || typeof createImageBitmap !== 'function' || typeof document === 'undefined') {
            throw new Error(t('profile.avatarError'))
          }
          const bitmap = await createImageBitmap(file)
          const canvas = document.createElement('canvas')
          canvas.width = 64
          canvas.height = 64
          const context = canvas.getContext('2d', { willReadFrequently: true })
          context.fillStyle = '#000'
          context.fillRect(0, 0, 64, 64)
          const side = Math.min(bitmap.width, bitmap.height)
          context.drawImage(bitmap, Math.floor((bitmap.width - side) / 2), Math.floor((bitmap.height - side) / 2), side, side, 0, 0, 64, 64)
          bitmap.close?.()
          const cells = quantiseAvatar(context.getImageData(0, 0, 64, 64).data, 64, 64)
          setConfirm(false)
          setForm(previous => ({ ...previous, avatarCells: bytesToBase64(cells), avatarPreview: previewCells(cells) }))
        } catch (e) { setError(String(e?.message || t('profile.avatarError'))) }
        finally { setBusy(''); if (input) input.value = '' }
      }

      let buildMessage = t('profile.builtNone')
      if (build.phase === 'staging' || build.phase === 'building') buildMessage = build.message || t('profile.building')
      else if (build.phase === 'failed') buildMessage = t('profile.buildFailed').replace('{message}', build.message || '')
      else if (stale) buildMessage = t('profile.builtStale')
      else if (build.phase === 'ready') {
        buildMessage = t('profile.builtReady').replace('{size}', String(Math.round((build.size || 0) / 1024)))
          .replace('{sha}', String(build.sha256 || '').slice(0, 12))
      }
      let flashMessage = ''
      if (flash.phase === 'flashing') flashMessage = t('profile.flashing')
      else if (flash.phase === 'failed') flashMessage = t('profile.flashFailed').replace('{message}', flash.message || '')
      const savedAvatar = profile.avatarCells || null
      const avatarState = form.avatarCells
        ? (form.avatarCells === savedAvatar ? t('profile.avatarCustom') : t('profile.avatarChosen'))
        : (savedAvatar ? t('profile.avatarWillUseCurrent') : t('profile.avatarCurrent'))
      const nameCount = Array.from(form.name).length
      const titleCount = Array.from(form.title).length
      const overRecommended = nameCount > 8 || titleCount > 18
      const canFlash = !working && build.phase === 'ready' && !stale && effectivePort && confirm && idfOk
      const canConfirm = !working && build.phase === 'ready' && !stale && Boolean(effectivePort)

      return h('section', { className: 'ch-card', 'data-ai-passport-profile': '' },
        h('h2', { style: { margin: '0 0 5px', fontSize: '18px' } }, t('profile.title')),
        h('p', { className: 'ch-sub', style: { margin: '0 0 9px' } }, t('profile.intro')),
        !sourceOk && h('div', { className: 'ch-warn', role: 'note' }, t('profile.needSource')),
        !idfOk && h('div', { className: 'ch-warn', role: 'note' }, t('profile.needIdf'), ' ',
          h('a', { href: 'https://github.com/FoldingSpaceIntelligence/ai-passport/blob/main/README.md', target: '_blank', rel: 'noopener noreferrer' }, t('profile.idfHelp'))),
        !info?.binding && h('div', { className: 'ch-warn', role: 'note' }, t('profile.noBinding')),
        error && h('div', { className: 'ch-error', role: 'alert' }, error),
        notice && h('div', { className: 'ch-notice', role: 'status' }, notice),
        (busy === 'build' || busy === 'flash' || buildingNow || flashingNow)
          && h('progress', { style: { width: '100%', height: '6px', accentColor: 'var(--dsw-alias-brand-primary)' }, 'aria-label': busy === 'flash' || flashingNow ? t('profile.flashing') : t('profile.building') }),
        h('div', { className: 'ch-profile' },
          h('div', { className: 'ch-profile-fields' },
            h('div', null,
              h('div', { style: { fontWeight: 650, fontSize: '12px', marginBottom: '6px' } }, t('profile.avatar')),
              h('label', { className: 'ch-file' }, t('profile.avatarPick'),
                h('input', { type: 'file', accept: 'image/png,image/jpeg,image/webp', disabled: working, onChange: pickAvatar })),
              h('p', { className: 'ch-sub', style: { margin: '6px 0' } }, t('profile.avatarHint')),
              form.avatarCells && h('button', {
                type: 'button', className: 'ch-btn ghost', disabled: working,
                onClick: () => { setConfirm(false); setForm(previous => ({ ...previous, avatarCells: null, avatarPreview: '' })) },
              }, t('profile.avatarUseCurrent'))),
            h('label', null, `${t('profile.name')} · ${nameCount}/16`,
              h('input', {
                className: 'ch-input', value: form.name, maxLength: 16, disabled: working,
                placeholder: t('profile.namePh'), onChange: e => changeField('name', e.target.value),
              })),
            h('label', null, `${t('profile.titleLabel')} · ${titleCount}/28`,
              h('input', {
                className: 'ch-input', value: form.title, maxLength: 28, disabled: working,
                placeholder: t('profile.titlePh'), onChange: e => changeField('title', e.target.value),
              })),
            h('p', { className: 'ch-sub', style: { margin: 0 } }, t('profile.fitHint')),
            overRecommended && h('p', { className: 'ch-warn', role: 'note', style: { margin: 0 } }, t('profile.fitWarning')),
            h('div', { className: 'ch-actions' },
              h('button', { type: 'button', className: 'ch-btn', disabled: working || !form.name.trim() || !form.title.trim(), onClick: save },
                busy === 'save' ? t('profile.saving') : t('profile.save')),
              h('button', {
                type: 'button', className: 'ch-btn primary',
                disabled: working || !sourceOk || !form.name.trim() || !form.title.trim(), onClick: buildFirmware,
              }, busy === 'build' || buildingNow ? t('profile.building') : t('profile.build'))),
            h('details', { className: 'ch-profile-advanced' },
              h('summary', null, t('profile.advanced')),
              h('div', { className: 'ch-profile-advanced-fields' },
                h('label', null, t('profile.memberId'),
                  h('input', {
                    className: 'ch-input', value: form.id, maxLength: 32, disabled: working,
                    placeholder: t('profile.memberIdPh'),
                    onChange: e => changeField('id', e.target.value),
                  }),
                  h('span', { className: 'ch-sub' }, t('profile.memberIdHint'))),
                h('label', null, t('profile.idf'),
                  h('input', {
                    className: 'ch-input', value: form.idfExport, disabled: working,
                    placeholder: '~/esp/esp-idf-v5.5.3/export.sh',
                    onChange: e => changeField('idfExport', e.target.value),
                  }),
                  h('span', { className: 'ch-sub' }, t('profile.idfHint'))))),
            h('div', { className: 'ch-profile-status', role: 'status' }, buildMessage)),
          h('div', { className: 'ch-profile-preview' },
            form.avatarPreview
              ? h('img', { className: 'ch-profile-avatar', src: form.avatarPreview, alt: t('profile.avatar') })
              : h('div', { className: 'ch-profile-avatar-empty' }, t('profile.avatarEmpty')),
            h('div', { className: 'ch-profile-status', style: { textAlign: 'center' } }, avatarState))),
        h('div', { style: { borderTop: '1px solid var(--dsw-alias-border-l1)', margin: '16px 0', paddingTop: '14px' } },
          h('label', null, t('profile.port'),
            h('select', {
              className: 'ch-input', value: effectivePort, disabled: working || !ports.length,
              onChange: e => { setPort(e.target.value); setConfirm(false) },
            }, ports.length ? ports.map(item => h('option', { key: item.path, value: item.path }, `${item.name || item.path}${item.name && item.name !== item.path ? ` · ${item.path}` : ''}`)) : h('option', { value: '' }, t('profile.portNone')))),
          h('p', { className: 'ch-sub', style: { margin: '6px 0' } }, t('profile.portHint')),
          build.phase === 'ready' && !stale && effectivePort && h('div', { className: 'ch-profile-status', style: { margin: '4px 0 8px' } },
            t('profile.confirmTarget').replace('{port}', effectivePort).replace('{sha}', String(build.sha256 || '').slice(0, 12))),
          h('label', { className: 'ch-confirm' },
            h('input', { type: 'checkbox', checked: confirm, disabled: !canConfirm, onChange: e => setConfirm(e.target.checked) }),
            h('span', null, t('profile.confirm'))),
          h('div', { className: 'ch-actions', style: { marginTop: '10px' } },
            h('button', { type: 'button', className: 'ch-btn primary', disabled: !canFlash, onClick: flashBadge },
              busy === 'flash' || flashingNow ? t('profile.flashing') : t('profile.flash'))),
          flashMessage && h('div', { className: 'ch-profile-status', role: 'status', style: { marginTop: '8px' } }, flashMessage),
          h('p', { className: 'ch-sub', style: { margin: '8px 0 0' } }, t('profile.planNote'))))
    }

    function AiPassportPage(props) {
      const t = props.t
      const [info, setInfo] = React.useState(null)
      const [busy, setBusy] = React.useState('')
      const [error, setError] = React.useState('')
      const [notice, setNotice] = React.useState('')
      const [notifications, setNotifications] = React.useState([])
      const [unread, setUnread] = React.useState(0)
      const [endpoint, setEndpoint] = React.useState('')
      const [companyId, setCompanyId] = React.useState('')
      const [roleTitle, setRoleTitle] = React.useState('')
      const [generatedCode, setGeneratedCode] = React.useState(null)
      const [enrollmentCode, setEnrollmentCode] = React.useState('')
      const [deviceId, setDeviceId] = React.useState('')
      const [deviceName, setDeviceName] = React.useState('')
      const [copied, setCopied] = React.useState('')
      const [confirmClear, setConfirmClear] = React.useState(false)
      const [provisionerUrl, setProvisionerUrl] = React.useState('')
      const [bleDevices, setBleDevices] = React.useState([])
      const [selectedBleId, setSelectedBleId] = React.useState('')
      const [wifiSsid, setWifiSsid] = React.useState('')
      const [wifiPassword, setWifiPassword] = React.useState('')
      const [bleOutcome, setBleOutcome] = React.useState(null)

      async function send(payload) {
        const response = await fetch('ai-passport/action', {
          method: 'POST', headers: { 'content-type': 'application/json', accept: 'application/json' }, body: JSON.stringify(payload),
        })
        const data = await response.json().catch(() => null)
        if (!response.ok || !data?.ok) throw new Error(data?.error || `HTTP ${response.status}`)
        return data
      }

      async function getStatus() {
        const response = await fetch('ai-passport/status', { headers: { accept: 'application/json' }, cache: 'no-store' })
        const data = await response.json().catch(() => null)
        if (!response.ok || !data?.ok) throw new Error(data?.error || `HTTP ${response.status}`)
        return data
      }

      async function loadNotifications(silent = false) {
        try {
          const data = await send({ action: 'notifications' })
          setNotifications(data.notifications || [])
          setUnread(data.unread || 0)
        } catch (e) {
          setNotifications([])
          setUnread(0)
          setError(String(e?.message || e))
        }
      }

      async function loadStatus(initial = false) {
        setError('')
        try {
          const payload = await getStatus()
          setInfo(payload)
          if (initial) {
            setEndpoint(payload.defaultEndpoint || '')
            setCompanyId(payload.companyAdmins?.[0]?.id || '')
            setDeviceId(payload.ports?.[0]?.deviceIdHint || '')
            setDeviceName('我的 AI Passport')
          }
          if (payload.binding) await loadNotifications(true)
        } catch (e) { setError(String(e?.message || e)) }
      }
      React.useEffect(() => { void loadStatus(true) }, [])

      async function refreshNow() {
        if (busy) return
        setBusy('refresh'); setError(''); setNotice('')
        try {
          const payload = await getStatus()
          setInfo(payload)
          if (payload.binding) await loadNotifications(true)
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function copyText(text, key) {
        try {
          await navigator.clipboard.writeText(text)
          setCopied(key); setError('')
        } catch { setError('复制失败，请手动选择文本复制。') }
      }

      async function startProvisioner() {
        if (busy) return
        setBusy('ble-provisioner'); setError(''); setNotice('')
        try {
          const payload = await send({ action: 'start-ble-provisioner' })
          setProvisionerUrl(payload.url)
          setInfo({ ...info, ble: { ...(info?.ble || {}), active: true, result: null } })
          setNotice(t('wifi.active'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function scanNativeBle() {
        if (busy) return
        setBusy('native-ble-scan'); setError(''); setNotice(''); setBleOutcome(null)
        try {
          const payload = await send({ action: 'native-ble-scan', durationMs: 6000 })
          const devices = payload.devices || []
          setBleDevices(devices)
          setSelectedBleId(previous => devices.some(device => device.deviceId === previous) ? previous : (devices[0]?.deviceId || ''))
          if (!devices.length) setNotice(t('wifi.noDevices'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function configureNativeBle(event) {
        event?.preventDefault?.()
        if (busy || !selectedBleId || !wifiSsid.trim()) return
        setBusy('native-ble-provision'); setError(''); setNotice(''); setBleOutcome(null)
        try {
          const payload = await send({ action: 'native-ble-provision', deviceId: selectedBleId, ssid: wifiSsid.trim(), password: wifiPassword })
          setBleOutcome({ state: payload.state, ssid: payload.wifi?.ssid || wifiSsid.trim(), reason: payload.error || '' })
          if (payload.state === 'connected') { setNotice(t('wifi.nativeConnected').replace('{ssid}', payload.wifi?.ssid || wifiSsid.trim())); setWifiPassword('') }
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function generateCode(event) {
        event?.preventDefault?.()
        if (busy || !companyId) return
        setBusy('generate'); setError(''); setNotice('')
        try {
          const payload = await send({ action: 'create-enrollment-code', companyId, title: roleTitle, expiresInSec: 86400 })
          setGeneratedCode(payload)
          setEnrollmentCode(payload.code)
          setNotice(t('bind.generated'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function startEnrollment(event) {
        event?.preventDefault?.()
        if (busy || !endpoint.trim() || !enrollmentCode.trim() || !deviceId.trim()) return
        setBusy('start'); setError(''); setNotice('')
        try {
          const payload = await send({ action: 'start-enrollment', endpoint: endpoint.trim(), code: enrollmentCode.trim(), deviceId: deviceId.trim(), deviceName: deviceName.trim() || 'AI Passport' })
          setInfo({ ...info, pending: payload.pending, binding: info?.binding || null })
          setNotice(t('bind.started'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function cancelPending() {
        if (busy) return
        setBusy('cancel'); setError(''); setNotice('')
        try {
          await send({ action: 'cancel-enrollment' })
          setInfo(await getStatus())
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function clearBinding() {
        if (busy) return
        setBusy('clear'); setError(''); setNotice('')
        try {
          await send({ action: 'clear-binding' })
          setInfo(await getStatus())
          setNotifications([]); setUnread(0); setGeneratedCode(null); setEnrollmentCode('')
          setConfirmClear(false); setNotice(t('bind.cleared'))
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      async function fetchNotifications() {
        if (busy) return
        setBusy('notifications'); setError('')
        try { await loadNotifications(false) } finally { setBusy('') }
      }

      async function acknowledge(id) {
        if (busy) return
        setBusy(`ack:${id}`); setError('')
        try {
          await send({ action: 'ack-notification', id })
          await loadNotifications(true)
        } catch (e) { setError(String(e?.message || e)) } finally { setBusy('') }
      }

      const pending = info?.pending || null
      const pendingUrl = pending?.verificationUrl || ''
      React.useEffect(() => {
        if (!pendingUrl) return
        let stopped = false
        let timer = null
        const tick = async () => {
          try {
            const payload = await send({ action: 'poll-enrollment' })
            if (stopped) return
            if (payload.status === 'approved') {
              setError(''); setNotice(t('bind.approved')); setEnrollmentCode(''); setGeneratedCode(null)
              const fresh = await getStatus()
              if (stopped) return
              setInfo(fresh)
              await loadNotifications(true)
              return
            }
            if (payload.status === 'expired' || payload.status === 'idle') {
              const fresh = await getStatus()
              if (stopped) return
              setInfo(fresh); setError(t('bind.expired'))
              return
            }
            timer = setTimeout(tick, 1500)
          } catch (e) {
            if (!stopped) { setError(String(e?.message || e)); timer = setTimeout(tick, 3000) }
          }
        }
        timer = setTimeout(tick, 1200)
        return () => { stopped = true; clearTimeout(timer) }
      }, [pendingUrl])

      const ports = info?.ports || []
      const companyAdmins = info?.companyAdmins || []
      const binding = info?.binding || null

      const header = h('header', { className: 'ch-head' },
        h('span', { className: 'ch-badge', 'aria-hidden': true }, h(PassportIcon, { size: 28 })),
        h('div', { className: 'ch-title' }, h('h1', null, t('title')), h('p', null, t('subtitle'))),
        h('div', { className: 'ch-head-tools' },
          h('button', { type: 'button', className: 'ch-btn', disabled: !!busy, onClick: refreshNow },
            busy === 'refresh' ? t('refreshing') : t('refresh')),
          h(UpdateControl, { t, lastUpdate: info?.update })))

      const deviceCard = h('section', { className: 'ch-card' },
        h('h2', { style: { margin: '0 0 9px', fontSize: '18px' } }, t('device.title')),
        ports.length > 0
          ? h(React.Fragment, null,
            h('div', { className: 'ch-sub' }, t('device.found')),
            h('div', { className: 'ch-actions', style: { marginTop: '7px' } }, ports.map(port =>
              h('span', { key: port.path, className: 'ch-chip' }, h('code', null, port.path)))),
            h('div', { className: 'ch-sub', style: { marginTop: '8px' } }, t('device.idHint').replace('{id}', ports[0].deviceIdHint || '—')))
          : h('div', { className: 'ch-sub' }, t('device.none')),
        h('div', { className: 'ch-sub', style: { marginTop: '7px' } }, t('device.hint')),
        h('div', { className: 'ch-warn', role: 'note', style: { marginTop: '11px', marginBottom: 0 } }, t('device.usbOnly')))

      const bleResult = info?.ble?.result || null
      const resultMessage = bleResult
        ? (bleResult.state === 'connected'
          ? t('wifi.resultConnected').replace('{ssid}', bleResult.ssid || '—')
          : t('wifi.resultFailed').replace('{message}', bleResult.reason || bleResult.state))
        : t('wifi.never')
      const nativeSupported = info?.nativeBle?.supported !== false
      const nativeResult = bleOutcome || info?.nativeBle?.result || null
      const nativeMessage = nativeResult
        ? (nativeResult.state === 'connected'
          ? t('wifi.nativeConnected').replace('{ssid}', nativeResult.ssid || '—')
          : t('wifi.nativeFailed').replace('{message}', nativeResult.reason || nativeResult.state))
        : t('wifi.nativeNever')
      const wifiCard = h('section', { className: 'ch-card' },
        h('h2', { style: { margin: '0 0 5px', fontSize: '18px' } }, t('wifi.title')),
        h('p', { className: 'ch-sub', style: { margin: '0 0 9px' } }, t('wifi.intro')),
        h('ol', { className: 'ch-steps' },
          h('li', null, t('wifi.step1')), h('li', null, t('wifi.step2')), h('li', null, t('wifi.step3'))),
        !nativeSupported && h('div', { className: 'ch-warn', role: 'note' }, t('wifi.macOnly')),
        nativeSupported && h('div', { className: 'ch-actions' },
          h('button', { type: 'button', className: 'ch-btn primary', disabled: !!busy, onClick: scanNativeBle }, busy === 'native-ble-scan' ? t('wifi.scanning') : t('wifi.scan'))),
        nativeSupported && bleDevices.length > 0 && h('form', { className: 'ch-form', onSubmit: configureNativeBle, style: { marginTop: '12px' } },
          h('label', null, t('wifi.device'), h('select', { className: 'ch-input', value: selectedBleId, onChange: e => setSelectedBleId(e.target.value), disabled: !!busy },
            bleDevices.map(device => h('option', { key: device.deviceId, value: device.deviceId },
              t('wifi.deviceOption').replace('{name}', device.name).replace('{rssi}', String(device.rssi)).replace('{id}', device.deviceId.slice(0, 8)))))),
          h('label', null, t('wifi.ssid'), h('input', { className: 'ch-input', required: true, maxLength: 32, autoComplete: 'off', value: wifiSsid, placeholder: t('wifi.ssidPh'), onChange: e => setWifiSsid(e.target.value), disabled: !!busy })),
          h('label', null, t('wifi.password'), h('input', { className: 'ch-input', type: 'password', maxLength: 64, autoComplete: 'new-password', value: wifiPassword, placeholder: t('wifi.passwordPh'), onChange: e => setWifiPassword(e.target.value), disabled: !!busy })),
          h('div', { className: 'ch-actions' }, h('button', { type: 'submit', className: 'ch-btn primary', disabled: !!busy || !selectedBleId || !wifiSsid.trim() }, busy === 'native-ble-provision' ? t('wifi.connecting') : t('wifi.connect')))),
        h('div', { className: nativeResult?.state === 'connected' ? 'ch-notice' : (nativeResult ? 'ch-warn' : 'ch-sub'), role: 'status', style: { marginTop: '11px', marginBottom: 0 } }, nativeMessage),
        h('p', { className: 'ch-sub', style: { margin: '9px 0 0' } }, t('wifi.note')),
        h('details', { style: { marginTop: '10px' } },
          h('summary', { style: { cursor: 'pointer', fontSize: '12px', color: 'var(--dsw-alias-label-secondary)' } }, t('wifi.browserFallback')),
          h('p', { className: 'ch-sub', style: { marginTop: '9px' } }, t('wifi.introPage')),
          h('div', { className: 'ch-actions' },
            h('button', { type: 'button', className: 'ch-btn', disabled: !!busy, onClick: startProvisioner }, busy === 'ble-provisioner' ? t('wifi.launching') : t('wifi.launch')),
            provisionerUrl && h('a', { className: 'ch-btn primary', href: provisionerUrl, target: '_blank', rel: 'noopener noreferrer' }, t('wifi.open')),
            provisionerUrl && h('button', { type: 'button', className: 'ch-btn ghost', onClick: () => copyText(provisionerUrl, 'ble-link') }, copied === 'ble-link' ? t('wifi.copied') : t('wifi.copyLink'))),
          provisionerUrl && h('div', { className: 'ch-sub', style: { marginTop: '8px', overflowWrap: 'anywhere' } }, h('code', { className: 'ch-code-inline' }, provisionerUrl)),
          h('div', { className: bleResult?.state === 'connected' ? 'ch-notice' : 'ch-sub', role: 'status', style: { marginTop: '11px', marginBottom: 0 } }, resultMessage),
          h('details', { style: { marginTop: '10px' } },
            h('summary', { style: { cursor: 'pointer', fontSize: '12px', color: 'var(--dsw-alias-label-secondary)' } }, t('wifi.fallback')),
            h('div', { className: 'ch-actions', style: { marginTop: '8px' } },
              h('a', { className: 'ch-btn', href: info?.guideUrl, target: '_blank', rel: 'noopener noreferrer' }, t('wifi.guide')),
              h('button', { type: 'button', className: 'ch-btn ghost', onClick: () => copyText(info?.miniProgramUrl || '', 'mini') }, copied === 'mini' ? t('wifi.copied') : t('wifi.miniProgram'))))))

      const enrollForm = h('section', { className: 'ch-card' },
        h('h2', { style: { margin: '0 0 5px', fontSize: '18px' } }, t('bind.title')),
        h('p', { className: 'ch-sub', style: { margin: '0 0 8px' } }, t('bind.intro')),
        h('div', { className: 'ch-sub', style: { margin: '0 0 13px' } }, t('bind.appHint')),
        companyAdmins.length > 0
          ? h('form', { className: 'ch-form', onSubmit: generateCode, style: { marginBottom: '16px', paddingBottom: '16px', borderBottom: '1px solid var(--dsw-alias-border-l1)' } },
            h('label', null, t('bind.company'), h('select', { className: 'ch-input', value: companyId, onChange: e => setCompanyId(e.target.value), disabled: !!busy },
              companyAdmins.map(company => h('option', { key: company.id, value: company.id }, company.label)))),
            h('label', null, t('bind.role'), h('input', { className: 'ch-input', value: roleTitle, maxLength: 100, placeholder: t('bind.rolePh'), onChange: e => setRoleTitle(e.target.value), disabled: !!busy })),
            h('div', { className: 'ch-actions' }, h('button', { type: 'submit', className: 'ch-btn primary', disabled: !!busy }, busy === 'generate' ? t('bind.generating') : t('bind.generate'))))
          : h('div', { className: 'ch-warn', role: 'note' }, t('bind.noCompany')),
        generatedCode && h('div', { className: 'ch-notice', role: 'status', style: { marginBottom: '13px' } },
          h('div', null, t('bind.codeOnce')),
          h('div', { className: 'ch-actions', style: { marginTop: '7px' } },
            h('code', { className: 'ch-code', style: { fontSize: '16px', letterSpacing: '.06em', whiteSpace: 'normal', overflowWrap: 'anywhere' } }, generatedCode.code),
            h('button', { type: 'button', className: 'ch-btn ghost', onClick: () => copyText(generatedCode.code, 'code') }, copied === 'code' ? t('wifi.copied') : t('bind.copyCode'))),
          h('div', { className: 'ch-sub', style: { marginTop: '5px' } }, t('bind.expires').replace('{time}', fmt(generatedCode.expiresAt)))),
        h('form', { className: 'ch-form', onSubmit: startEnrollment },
          h('label', null, t('bind.endpoint'), h('input', { className: 'ch-input', type: 'url', required: true, value: endpoint, onChange: e => setEndpoint(e.target.value), disabled: !!busy })),
          h('label', null, t('bind.code'), h('input', { className: 'ch-input', required: true, autoComplete: 'off', value: enrollmentCode, placeholder: t('bind.codePh'), onChange: e => setEnrollmentCode(e.target.value), disabled: !!busy })),
          h('label', null, t('bind.deviceId'), h('input', { className: 'ch-input', required: true, value: deviceId, placeholder: 'ai-passport-…', onChange: e => setDeviceId(e.target.value), disabled: !!busy })),
          h('label', null, t('bind.deviceName'), h('input', { className: 'ch-input', required: true, maxLength: 80, value: deviceName, placeholder: t('bind.deviceNamePh'), onChange: e => setDeviceName(e.target.value), disabled: !!busy })),
          h('div', { className: 'ch-actions' }, h('button', { type: 'submit', className: 'ch-btn primary', disabled: !!busy || !endpoint.trim() || !enrollmentCode.trim() || !deviceId.trim() }, busy === 'start' ? t('bind.starting') : t('bind.start')))))

      const pendingCard = pending && h('section', { className: 'ch-card' },
        h('h2', { style: { margin: '0 0 6px', fontSize: '18px' } }, t('bind.pendingTitle')),
        h('p', { className: 'ch-sub' }, t('bind.pendingHint')),
        pending.userCode && h('div', { className: 'ch-sub', style: { margin: '8px 0' } }, t('bind.userCode').replace('{code}', pending.userCode)),
        h('div', { className: 'ch-actions' },
          h('a', { className: 'ch-btn primary', href: pending.verificationUrl, target: '_blank', rel: 'noopener noreferrer' }, t('bind.openAuth')),
          h('button', { type: 'button', className: 'ch-btn ghost', disabled: !!busy, onClick: cancelPending }, t('bind.cancel'))),
        h('div', { className: 'ch-sub', role: 'status', style: { marginTop: '10px' } }, t('bind.waiting')),
        h('div', { className: 'ch-sub', style: { marginTop: '4px' } }, `${binding?.deviceName || pending.deviceName} · ${pending.deviceId}`))

      const boundCard = h('section', { className: 'ch-card' },
        h('div', { className: 'ch-actions', style: { justifyContent: 'space-between', marginBottom: '9px' } },
          h('h2', { style: { margin: 0, fontSize: '18px' } }, t('bind.boundTitle')),
          h('span', { className: 'ch-badge good' }, t('panel'))),
        h('dl', { className: 'ch-kv' },
          h('dt', null, t('bind.person')), h('dd', null, binding?.person?.name || '—'),
          h('dt', null, t('bind.network')), h('dd', null, binding?.network?.name || '—'),
          h('dt', null, t('bind.device')), h('dd', null, `${binding?.deviceName || '—'} · ${binding?.deviceId || '—'}`),
          h('dt', null, t('bind.gateway')), h('dd', null, binding?.endpoint || '—')),
        h('div', { className: 'ch-sub', style: { marginBottom: '10px' } }, t('bind.clearHint')),
        confirmClear
          ? h('div', { className: 'ch-actions' },
            h('button', { type: 'button', className: 'ch-btn primary', disabled: !!busy, onClick: clearBinding }, t('bind.confirmClear')),
            h('button', { type: 'button', className: 'ch-btn ghost', disabled: !!busy, onClick: () => setConfirmClear(false) }, t('bind.cancel')))
          : h('div', { className: 'ch-actions' }, h('button', { type: 'button', className: 'ch-btn ghost', disabled: !!busy, onClick: () => setConfirmClear(true) }, t('bind.clear'))))

      const kindLabel = kind => {
        const key = `notif.kind.${kind}`
        const translated = t(key)
        return translated === key ? t('notif.kind.other') : translated
      }

      const notificationCards = notifications.map(item => h('article', { key: item.id, className: 'ch-notif' + (item.acked ? '' : ' unread') },
        h('div', { className: 'ch-context-head' },
          h('span', { className: 'ch-chip' }, kindLabel(item.kind)),
          h('span', { className: 'ch-notif-title' }, item.title),
          item.acked && h('span', { className: 'ch-chip' }, t('notif.acked'))),
        item.body && h('div', { className: 'ch-context-body', style: { marginTop: '4px' } }, item.body),
        h('div', { className: 'ch-sub', style: { marginTop: '7px' } }, `${t('notif.created')} ${fmt(item.createdAt)} · ${item.id}`),
        h('div', { className: 'ch-actions', style: { marginTop: '8px' } },
          item.acked
            ? h('span', { className: 'ch-badge good' }, t('notif.acked'))
            : h('button', { type: 'button', className: 'ch-btn primary', disabled: !!busy, onClick: () => acknowledge(item.id) }, busy === `ack:${item.id}` ? t('notif.acking') : t('notif.ack'))))) 

      const notificationSection = binding && h('section', null,
        h('div', { className: 'ch-actions', style: { marginBottom: '9px' } },
          h('h2', { style: { margin: 0, fontSize: '18px' } }, t('notif.title')),
          h('span', { className: 'ch-chip' }, t('notif.unread').replace('{n}', String(unread))),
          h('button', { type: 'button', className: 'ch-btn', style: { marginLeft: 'auto' }, disabled: !!busy, onClick: fetchNotifications }, busy === 'notifications' ? t('notif.loading') : t('notif.refresh'))),
        h('p', { className: 'ch-sub', style: { marginTop: 0 } }, t('notif.intro')),
        h('div', { className: 'ch-warn', role: 'note' }, t('notif.note')),
        notificationCards.length === 0 ? h('div', { className: 'ch-card ch-sub' }, t('notif.empty')) : notificationCards)

      return h('div', { className: 'ch-page' },
        h('style', null, CSS + '\n.ch-steps{margin:8px 0 12px;padding-left:22px;display:grid;gap:5px}.ch-steps li{font-size:13px}.ch-kv{display:grid;grid-template-columns:max-content minmax(0,1fr);gap:6px 14px;margin:11px 0;font-size:13px}.ch-kv dt{color:var(--dsw-alias-label-secondary)}.ch-kv dd{margin:0;overflow-wrap:anywhere}.ch-notif{padding:12px 14px;border:1px solid var(--dsw-alias-border-l1);border-radius:11px;background:var(--dsw-alias-bg-layer-1);margin-bottom:9px}.ch-notif.unread{border-color:color-mix(in srgb,#146ef5 45%,var(--dsw-alias-border-l1))}.ch-notif-title{font-weight:700;overflow-wrap:anywhere}@media (max-width:760px){.ch-kv{grid-template-columns:minmax(0,1fr)}.ch-kv dt{margin-top:5px}}'),
        h('div', { className: 'ch-inner' },
          header,
          error && h('div', { className: 'ch-error', role: 'alert' }, error),
          notice && h('div', { className: 'ch-notice', role: 'status' }, notice),
          info?.pluginVersion && info.pluginVersion !== clientVersion && h('div', { className: 'ch-warn', role: 'note' }, t('version.mismatch').replace('{client}', clientVersion).replace('{host}', info.pluginVersion)),
          !info && h('div', { className: 'ch-sub', role: 'status' }, t('loading')),
          info && h(HomeProfile, { t, info, send, getStatus }),
          info && deviceCard,
          info && wifiCard,
          info && (pending ? pendingCard : binding ? boundCard : enrollForm),
          notificationSection))
    }

    return {
      inject: ['slots', 'locale'],
      apply(ctx) {
        ctx.effect(() => ctx.locale.register(NS, { zh, en }), 'ai-passport: dictionaries')
        const t = ctx.locale.bind(NS)
        ctx.effect(() => ctx.slots.inject('sidebar.panellist', () => ctx.slots.register({
          name: 'sidebar.panellist', id: 'ai-passport', order: 14, locale: NS, label: () => t('panel'),
        }, PassportIcon)), 'ai-passport: sidebar entry')
        ctx.effect(() => ctx.slots.inject('main', () => ctx.slots.register({
          name: 'main', key: 'ai-passport', locale: NS,
        }, AiPassportPage)), 'ai-passport: main page')
      },
      _test: { HomeProfile, quantiseAvatar, previewCells, bytesToBase64 },
    }
  },
})
