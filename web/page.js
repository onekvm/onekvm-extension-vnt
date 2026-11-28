(() => {
  const runtime = window.OneKVMPluginUI.v1
  const { computed, defineComponent, h, onBeforeUnmount, onMounted, ref } = runtime.vue
  const { NAlert, NButton, NInput, NSelect, NSpin, NSwitch, NTag, useMessage } = runtime.naive
  const labels = runtime.i18n.createMessages({
    'zh-TW': { title: 'VNT', description: '用組網編號和服務端加入 VNT 虛擬區域網路。', status: '連線狀態', stopped: '服務未執行', ready: '已設定，等待組網', missing: '尚未填寫組網編號或服務端', offline: 'vnt2_cli 尚未啟動', network: '組網編號', servers: '服務端', settings: '連線設定', enabled: '啟用 VNT 用戶端', networkCode: '組網編號', password: '組網密碼（建議填寫）', server: '服務端（每行一個）', deviceName: '裝置名稱', deviceMode: '網卡模式', ip: '虛擬 IPv4（可選）', save: '儲存設定', saved: 'VNT 設定已儲存。', refresh: '重新整理' },
    zh: { title: 'VNT', description: '用组网编号和服务端加入 VNT 虚拟局域网。', status: '连接状态', stopped: '服务未运行', ready: '已配置，等待组网', missing: '尚未填写组网编号或服务端', offline: 'vnt2_cli 尚未启动', network: '组网编号', servers: '服务端', settings: '连接设置', enabled: '启用 VNT 客户端', networkCode: '组网编号', password: '组网密码（建议填写）', server: '服务端（每行一个）', deviceName: '设备名称', deviceMode: '网卡模式', ip: '虚拟 IPv4（可选）', save: '保存设置', saved: 'VNT 设置已保存。', refresh: '刷新' },
    en: { title: 'VNT', description: 'Join a VNT virtual LAN with a network code and server.', status: 'Connection status', stopped: 'Service is stopped', ready: 'Configured and waiting to join', missing: 'Network code or server is missing', offline: 'vnt2_cli is not running', network: 'Network code', servers: 'Servers', settings: 'Connection settings', enabled: 'Enable VNT client', networkCode: 'Network code', password: 'Password (recommended)', server: 'Servers (one per line)', deviceName: 'Device name', deviceMode: 'Device mode', ip: 'Virtual IPv4 (optional)', save: 'Save settings', saved: 'VNT settings saved.', refresh: 'Refresh' },
  })
  const namePattern = /^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$/
  const ipv4Pattern = /^(?:\d{1,3}\.){3}\d{1,3}$/
  const modeOptions = ['tun', 'tap', 'no'].map((value) => ({ label: value, value }))

  const Page = defineComponent({
    name: 'VntPage',
    props: { host: { type: Object, required: true } },
    setup(props) {
      const initial = props.host.extension.value.settings
      const serviceEnabled = ref(initial.service_enabled !== false)
      const networkCode = ref(String(initial.network_code || ''))
      const password = ref(String(initial.password || ''))
      const server = ref(String(initial.server || '101.35.230.139:6660').replace(/[,\s]+/g, '\n').trim())
      const deviceName = ref(String(initial.device_name || 'onekvm'))
      const deviceMode = ref(String(initial.device_mode || 'tun'))
      const ip = ref(String(initial.ip || ''))
      const status = ref({ ready: false, networkCode: '', deviceName: 'onekvm', deviceMode: 'tun', ip: '', servers: [] })
      const loading = ref(false)
      const busy = ref('')
      const error = ref('')
      const saved = ref('')
      const message = useMessage()
      let timer = null

      const snapshot = () => JSON.stringify([serviceEnabled.value, networkCode.value, password.value, server.value, deviceName.value, deviceMode.value, ip.value])
      saved.value = snapshot()
      const dirty = computed(() => snapshot() !== saved.value)
      const valid = computed(() => networkCode.value.length > 0 && networkCode.value.length <= 32 &&
        password.value.length <= 4096 &&
        server.value.trim().length > 0 && server.value.length <= 1024 &&
        namePattern.test(deviceName.value) &&
        ['tun', 'tap', 'no'].includes(deviceMode.value) &&
        (ip.value.length === 0 || ipv4Pattern.test(ip.value)))

      const unregister = props.host.registerSettings({
        dirty,
        valid,
        showHostActions: false,
        collect: () => ({
          service_enabled: serviceEnabled.value,
          network_code: networkCode.value,
          password: password.value,
          server: server.value.trim().split(/[\s,;]+/).filter(Boolean).join('\n'),
          device_name: deviceName.value,
          device_mode: deviceMode.value,
          ip: ip.value,
        }),
        reset: (settings) => {
          serviceEnabled.value = settings.service_enabled !== false
          networkCode.value = String(settings.network_code || '')
          password.value = String(settings.password || '')
          server.value = String(settings.server || '101.35.230.139:6660').replace(/[,\s]+/g, '\n').trim()
          deviceName.value = String(settings.device_name || 'onekvm')
          deviceMode.value = String(settings.device_mode || 'tun')
          ip.value = String(settings.ip || '')
          saved.value = snapshot()
        },
      })

      async function refresh(showSpinner = false) {
        if (loading.value) return
        loading.value = true
        if (showSpinner) busy.value = 'refresh'
        try {
          const next = await props.host.invoke('status')
          status.value = next && typeof next === 'object' && next.response ? next.response : (next || status.value)
          error.value = ''
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          loading.value = false
          if (busy.value === 'refresh') busy.value = ''
        }
      }

      async function saveSettings() {
        if (!valid.value || busy.value) return
        busy.value = 'save'
        try {
          if (await props.host.saveSettings()) {
            saved.value = snapshot()
            message.success(labels.saved)
            await refresh()
          }
        } finally {
          busy.value = ''
        }
      }

      onMounted(() => {
        void refresh(true)
        timer = window.setInterval(() => { void refresh(false) }, 4000)
      })
      onBeforeUnmount(() => {
        unregister()
        if (timer !== null) window.clearInterval(timer)
      })

      return () => h('section', { class: 'ok-page' }, [
        h('div', { class: 'ok-heading' }, [
          h('p', labels.description),
          h(NButton, { secondary: true, size: 'small', loading: busy.value === 'refresh', disabled: Boolean(busy.value && busy.value !== 'refresh'), onClick: () => refresh(true) }, { default: () => labels.refresh }),
        ]),
        error.value ? h(NAlert, { type: 'error', showIcon: false }, { default: () => error.value }) : null,
        h(NSpin, { show: loading.value && busy.value === 'refresh' }, { default: () => h('article', { class: 'ok-card ok-status' }, [
          h(NTag, { size: 'small', type: status.value.ready ? (status.value.running === false ? 'error' : 'success') : 'warning', bordered: false }, { default: () => status.value.ready ? (status.value.running === false ? labels.stopped : labels.ready) : labels.missing }),
          status.value.networkCode ? h('span', `${labels.network}: ${status.value.networkCode}`) : h('span', { class: 'ok-muted' }, labels.offline),
          Array.isArray(status.value.servers) && status.value.servers.length ? h('small', `${labels.servers}: ${status.value.servers.join(', ')}`) : null,
        ]) }),
        h('article', { class: 'ok-card' }, [
          h('strong', labels.settings),
          h('label', { class: 'ok-switch' }, [h('span', labels.enabled), h(NSwitch, { value: serviceEnabled.value, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { serviceEnabled.value = value } })]),
          h('div', { class: 'ok-grid' }, [
            h('label', [h('span', labels.networkCode), h(NInput, { value: networkCode.value, maxlength: 32, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { networkCode.value = value } })]),
            h('label', [h('span', labels.password), h(NInput, { value: password.value, type: 'password', showPasswordOn: 'click', maxlength: 4096, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { password.value = value } })]),
            h('label', { class: 'ok-span' }, [h('span', labels.server), h(NInput, { value: server.value, type: 'textarea', rows: 3, maxlength: 1024, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { server.value = value } })]),
            h('label', [h('span', labels.deviceName), h(NInput, { value: deviceName.value, maxlength: 128, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { deviceName.value = value } })]),
            h('label', [h('span', labels.deviceMode), h(NSelect, { value: deviceMode.value, options: modeOptions, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { deviceMode.value = value || 'tun' } })]),
            h('label', [h('span', labels.ip), h(NInput, { value: ip.value, maxlength: 15, disabled: Boolean(busy.value), 'onUpdate:value': (value) => { ip.value = value } })]),
          ]),
          h('div', { class: 'ok-save' }, [h(NButton, { type: 'primary', loading: busy.value === 'save', disabled: !dirty.value || !valid.value || Boolean(busy.value && busy.value !== 'save'), onClick: saveSettings }, { default: () => labels.save })]),
        ]),
      ])
    },
  })

  runtime.register('vnt', {
    apiVersion: 1,
    component: Page,
    styles: [`
      .ok-page { display: grid; gap: 10px; }
      .ok-heading { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
      .ok-heading p { margin: 0; color: var(--n-text-color-3, #888); font-size: 13px; line-height: 1.4; }
      .ok-card { display: grid; gap: 12px; padding: 14px; border: 1px solid var(--n-border-color, #444); border-radius: 8px; }
      .ok-card.ok-status { display: flex; flex-wrap: wrap; align-items: center; gap: 8px 16px; min-height: 36px; padding: 6px 12px; border-radius: 6px; }
      .ok-muted, .ok-card small { color: var(--n-text-color-3, #888); }
      .ok-grid { display: grid; grid-template-columns: minmax(0, 1fr); gap: 13px; }
      .ok-grid > label { display: grid; gap: 7px; min-width: 0; }
      .ok-span { grid-column: 1 / -1; }
      .ok-switch { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
      .ok-save { display: flex; justify-content: flex-end; }
      @media (min-width: 720px) { .ok-grid { grid-template-columns: repeat(2, minmax(0, 1fr)); } }
      @media (max-width: 719px) { .ok-heading { flex-direction: column; } }
    `],
  })
})()
