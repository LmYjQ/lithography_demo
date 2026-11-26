(() => {
  const data = window.DEMO_DATA;
  if (!data) return;

  const $ = (selector) => document.querySelector(selector);
  const dag = $('#dag');
  const wafer = $('#wafer');
  const slider = $('#timeSlider');
  const playButton = $('#playButton');
  const nextStep = $('#nextStep');
  const stepStarts = new Map(data.events.filter(event =>
    event.category === 'step' && event.message.startsWith('RUNNING')
  ).map(event => [event.subject, event.time]));
  const eventTimes = [...new Set([...data.events.map(event => event.time), data.elapsedMs])].sort((a, b) => a - b);
  const renderMachine = window.createMachine($('#machineCanvas'), $('#machineActions'), data);
  const popover = $('#popover');
  let currentTime = 0;
  let playing = false;
  let animationFrame = null;
  let selectedRegion = null;

  const genericInfo = {
    plan: { label: '执行计划', simulated: '将固定的 Demo Recipe 展开为确定性的 Step 和依赖关系。', real: '生产 Compiler 还会应用设备能力、标定、Policy 和版本约束。', omitted: '未实现 Dynamic Routing、签名 Recipe、Plan Migration 和经过验证的设备模型。' },
    communication: { label: '设备通信', simulated: '基础模式使用内存 Controller；IPC Demo 通过 Unix Domain Socket 向独立 mock-device 进程发送行协议命令。', real: '生产设备通常使用 Controller IPC、Vendor API 或 Fieldbus Protocol，并提供 Telemetry 和硬件 Safety。', omitted: '未实现网络传输、生产协议帧、认证、时钟同步、Real-time Deadline 和 Safety PLC 行为。' },
    machine: { label: '设备 3D 剖视', simulated: '浏览器按 Event Journal 的时间插值，示意搬运、对准、扫描和处理。', real: '生产系统的动作、状态和 Frame 由实际控制器与传感器提供。', omitted: '几何、电子束、位移、速度和 Frame 路径均为示意，未接入物理仿真或设备 Telemetry。' },
    inspection: data.inspection.simulation
  };

  $('#recipeName').textContent = `${data.recipe.id} / 版本 ${data.recipe.version} / seed ${data.recipe.seed}`;
  slider.max = data.elapsedMs;
  wafer.style.gridTemplateColumns = `repeat(${data.recipe.columns}, 1fr)`;
  wafer.style.gridTemplateRows = `repeat(${data.recipe.rows}, 1fr)`;

  data.steps.forEach((step, index) => {
    const node = document.createElement('div');
    node.className = 'dag-step';
    node.dataset.step = step.id;
    node.innerHTML = `<span class="step-index">${String(index + 1).padStart(2, '0')}</span><button type="button" class="step-copy"><strong>${step.id}</strong><small>${step.resources.length ? step.resources.join(' + ') : '逻辑 Step'}</small></button><button class="mini-info" aria-label="说明 ${step.id}">i</button>`;
    node.querySelector('.mini-info').addEventListener('mouseenter', (event) => showPopover(event.currentTarget, step.simulation));
    node.querySelector('.mini-info').addEventListener('focus', (event) => showPopover(event.currentTarget, step.simulation));
    node.querySelector('.mini-info').addEventListener('mouseleave', hidePopover);
    node.querySelector('.mini-info').addEventListener('blur', hidePopover);
    const stepButton = node.querySelector('.step-copy');
    stepButton.disabled = !stepStarts.has(step.id);
    stepButton.title = '跳到此 Step 开始时刻';
    stepButton.addEventListener('click', () => seek(stepStarts.get(step.id)));
    dag.appendChild(node);
  });

  const regionByCoordinate = new Map(data.regions.map(region => [`${region.x},${region.y}`, region]));
  for (let y = 0; y < data.recipe.rows; y += 1) {
    for (let x = 0; x < data.recipe.columns; x += 1) {
      const region = regionByCoordinate.get(`${x},${y}`);
      const cell = document.createElement('button');
      cell.className = `die${region ? ' planned' : ''}`;
      cell.dataset.region = region?.id || '';
      cell.setAttribute('aria-label', region ? `${region.id}，Die ${x}, ${y}` : `未计划的 Die ${x}, ${y}`);
      if (region) cell.addEventListener('click', () => selectRegion(region.id));
      wafer.appendChild(cell);
    }
  }

  ['stage', 'ebeam', 'detector', 'gpu'].forEach(resource => {
    const element = document.createElement('div');
    element.className = 'resource';
    element.dataset.resource = resource;
    element.textContent = resource;
    $('#resources').appendChild(element);
  });

  function bindInfoTriggers(root = document) {
    root.querySelectorAll('.info-trigger:not([data-bound])').forEach(button => {
      button.dataset.bound = 'true';
      button.addEventListener('mouseenter', (event) => showPopover(event.currentTarget, genericInfo[event.currentTarget.dataset.info]));
      button.addEventListener('focus', (event) => showPopover(event.currentTarget, genericInfo[event.currentTarget.dataset.info]));
      button.addEventListener('mouseleave', hidePopover);
      button.addEventListener('blur', hidePopover);
    });
  }
  bindInfoTriggers();

  function showPopover(anchor, info) {
    popover.innerHTML = `<h4>${info.label}</h4><dl><div><dt>Demo 如何模拟</dt><dd>${info.simulated}</dd></div><div><dt>真实系统通常如何实现</dt><dd>${info.real}</dd></div><div><dt>Demo 有意省略</dt><dd>${info.omitted}</dd></div></dl>`;
    popover.hidden = false;
    const rect = anchor.getBoundingClientRect();
    const left = Math.min(rect.left, window.innerWidth - popover.offsetWidth - 15);
    const top = Math.min(rect.bottom + 8, window.innerHeight - popover.offsetHeight - 15);
    popover.style.left = `${Math.max(15, left)}px`;
    popover.style.top = `${Math.max(15, top)}px`;
  }
  function hidePopover() { popover.hidden = true; }

  function stateAt(step, time) {
    const events = data.events.filter(event => event.subject === step.id && event.time <= time && event.category === 'step');
    if (events.some(event => event.message.startsWith('COMPLETED'))) return 'completed';
    if (events.some(event => event.message.startsWith('RUNNING'))) return 'running';
    return 'pending';
  }

  function selectRegion(regionId) {
    selectedRegion = regionId;
    render();
  }

  function render() {
    currentTime = Number(slider.value);
    $('#clock').textContent = `${currentTime} ms`;
    $('#timeOutput').textContent = `${(currentTime / 1000).toFixed(1)} s`;
    const isComplete = currentTime >= data.elapsedMs;
    $('#jobState').textContent = isComplete ? '已完成' : currentTime === 0 ? '就绪' : '执行中';
    $('#statusDot').className = `status-dot ${isComplete ? 'complete' : currentTime === 0 ? '' : 'running'}`;

    const states = new Map(data.steps.map(step => [step.id, stateAt(step, currentTime)]));
    document.querySelectorAll('.dag-step').forEach(node => {
      node.classList.remove('running', 'completed', 'warning');
      node.classList.add(states.get(node.dataset.step));
      const warning = data.events.some(event => event.time <= currentTime && event.subject.includes(node.dataset.step.replace('scan_', 'CMD-')) && event.message.startsWith('STATUS_UNKNOWN'));
      if (warning && states.get(node.dataset.step) === 'running') node.classList.add('warning');
    });

    document.querySelectorAll('.die').forEach(cell => {
      cell.classList.remove('scanning', 'processed', 'defected', 'selected');
      if (!cell.dataset.region) return;
      const scanState = states.get(`scan_${cell.dataset.region}`);
      const processState = states.get(`process_${cell.dataset.region}`);
      if (scanState === 'running') cell.classList.add('scanning');
      if (processState === 'completed') cell.classList.add('processed');
      if (processState === 'completed' && data.inspection.defects.some(defect => defect.regionId === cell.dataset.region)) cell.classList.add('defected');
      if (selectedRegion === cell.dataset.region) cell.classList.add('selected');
    });

    const runningSteps = data.steps.filter(step => states.get(step.id) === 'running');
    const held = new Set(runningSteps.flatMap(step => step.resources));
    document.querySelectorAll('.resource').forEach(element => element.classList.toggle('held', held.has(element.dataset.resource)));
    const activeScan = runningSteps.find(step => step.type === 'scan');
    $('#stageState').textContent = activeScan ? `Die ${activeScan.regionId}` : '保持位置';
    $('#beamState').textContent = activeScan ? '开启 · 模拟' : '关闭';
    $('#detectorState').textContent = activeScan ? '采集中' : '空闲';
    const timeout = data.events.find(event => event.time <= currentTime && event.message.startsWith('STATUS_UNKNOWN'));
    const recovering = data.events.some(event => currentTime >= event.time && currentTime < event.time + 300 &&
      event.category === 'recovery' && event.message.startsWith('RECOVERING'));
    const linkState = recovering ? 'Engine 正在恢复并对账' : timeout && currentTime < timeout.time + 200 ? '查询超时 · 状态未知' : '正常';
    $('#linkState').textContent = linkState;
    renderMachine(currentTime, runningSteps, linkState);
    nextStep.disabled = isComplete;

    if (selectedRegion) {
      const scan = states.get(`scan_${selectedRegion}`);
      const process = states.get(`process_${selectedRegion}`);
      const frames = data.inspection.frames.filter(frame => frame.regionId === selectedRegion);
      const defects = data.inspection.defects.filter(defect => defect.regionId === selectedRegion);
      const frameText = scan === 'completed' ? `${frames.length} × 1024² Manifest` : '等待扫描';
      const defectText = process === 'completed' ? `检测到 ${defects.length} 个` : '等待处理';
      const defectRows = process === 'completed' && defects.length
        ? `<div class="defect-list">${defects.map(defect => `<span><b>${defect.id}</b> ${defect.frameId} · (${defect.x}, ${defect.y}) · ${(defect.confidence * 100).toFixed(1)}% · ${defect.sizeNm.toFixed(1)} nm</span>`).join('')}</div>`
        : '';
      $('#regionInspector').innerHTML = `<div class="inspector-title"><strong>${selectedRegion}</strong><button class="info-trigger" data-info="inspection" aria-label="说明模拟检测数据">i</button></div><div class="data-metrics"><span><b>Frame</b>${frameText}</span><span><b>缺陷</b>${defectText}</span><span><b>Seed</b>${data.inspection.seed}</span></div>${defectRows}`;
      bindInfoTriggers($('#regionInspector'));
      $('#waferSummary').textContent = `正在查看 ${selectedRegion} 的详细信息`;
    } else {
      $('#waferSummary').textContent = `${data.regions.length} 个计划区域 / ${data.recipe.rows * data.recipe.columns} 个 Die`;
    }

    const visibleEvents = data.events.filter(event => event.time <= currentTime).slice(-8);
    $('#eventWindow').innerHTML = visibleEvents.map(event => `<div class="event ${event.message.startsWith('STATUS_UNKNOWN') ? 'warning' : ''}"><time>${event.time} ms</time><span class="category">${event.category}</span><span>${event.subject}</span><span>${event.message}</span></div>`).join('') || '<div class="event"><span>拖动 Timeline，或者开始回放。</span></div>';
    $('#eventWindow').scrollTop = $('#eventWindow').scrollHeight;
  }

  function stop() {
    playing = false;
    cancelAnimationFrame(animationFrame);
    playButton.textContent = currentTime >= data.elapsedMs ? '重新回放' : currentTime > 0 ? '继续' : '开始回放';
  }

  function seek(time) {
    slider.value = time;
    render();
    stop();
  }

  playButton.addEventListener('click', () => {
    if (playing) { stop(); return; }
    if (currentTime >= data.elapsedMs) seek(0);
    const offset = currentTime;
    const started = performance.now();
    playing = true;
    playButton.textContent = '暂停';
    function tick(now) {
      const time = Math.min(offset + Math.round(now - started), data.elapsedMs);
      if (time - currentTime >= 32 || time === data.elapsedMs) {
        slider.value = time;
        render();
      }
      if (time >= data.elapsedMs) stop();
      else animationFrame = requestAnimationFrame(tick);
    }
    animationFrame = requestAnimationFrame(tick);
  });
  nextStep.addEventListener('click', () => {
    const next = eventTimes.find(time => time > currentTime);
    if (next !== undefined) seek(next);
  });
  slider.addEventListener('input', () => seek(Number(slider.value)));
  render();
})();
