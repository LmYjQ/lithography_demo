(() => {
  const colors = {
    base: ['#395264', '#263c4f', '#1a2b39'],
    steel: ['#a8c4d1', '#577d92', '#2c495d'],
    dark: ['#617c8d', '#394e60', '#253748'],
    cyan: ['#a8fbfb', '#4cbdcd', '#29849b'],
    orange: ['#ffdc91', '#edaa62', '#955732'],
    wafer: ['#a7bedc', '#6688ae', '#466581']
  };

  const mix = (from, to, progress) => from + (to - from) * progress;
  const clamp = value => Math.max(0, Math.min(1, value));

  window.createMachine = (canvas, actions, data) => {
    const ctx = canvas.getContext('2d');
    const regions = new Map(data.regions.map(region => [region.id, region]));
    const starts = new Map(data.events
      .filter(event => event.category === 'step' && event.message.startsWith('RUNNING'))
      .map(event => [event.subject, event.time]));
    const scans = data.steps.filter(step => step.type === 'scan' && starts.has(step.id))
      .sort((a, b) => starts.get(a.id) - starts.get(b.id));
    const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
    let angle = .51;
    let snapshot;
    let lastAction = '';

    function render(time, running, linkState) {
      snapshot = { time, running, linkState };
      const scan = running.find(step => step.type === 'scan');
      const process = running.find(step => step.type === 'process');
      const preparing = running.some(step => step.type === 'prepare');
      const aligning = running.some(step => step.type === 'align');
      const validating = running.some(step => step.type === 'validate');
      const finalizing = running.some(step => step.type === 'finalize');
      const complete = time >= data.elapsedMs;

      const texts = [];
      if (validating) texts.push(['Recipe 校验', '控制器检查字段并生成执行计划。']);
      if (preparing) texts.push(['Wafer 搬运', '机械臂把 Wafer 从上料位移到 Stage。']);
      if (aligning) texts.push(['Wafer 对准', 'Stage 微调位置，对齐坐标参考点。']);
      if (scan) texts.push([`扫描 ${scan.regionId}`, 'Stage 将目标 Die 移到电子束下，Detector 采集模拟 Frame。']);
      if (process) texts.push([`处理 ${process.regionId}`, '图像处理节点读取模拟 Frame Manifest 并生成缺陷记录。']);
      if (finalizing) texts.push(['结果汇总', '控制器汇总检测结果并提交任务记录。']);
      if (complete) texts.push(['任务完成', '在 Wafer Map 中选择 Die 查看 Frame 和缺陷。']);
      if (linkState !== '正常') texts.push(['命令链路', linkState]);
      if (!texts.length) texts.push(['设备待命', '等待执行计划中的下一个 Step。']);

      const action = JSON.stringify(texts);
      if (action !== lastAction) {
        actions.replaceChildren(...texts.map(([title, description]) => {
          const row = document.createElement('div');
          const heading = document.createElement('strong');
          const detail = document.createElement('p');
          heading.textContent = title;
          detail.textContent = description;
          row.append(heading, detail);
          return row;
        }));
        lastAction = action;
      }

      if (!ctx) return;
      const width = canvas.clientWidth;
      const height = canvas.clientHeight;
      if (!width || !height) return;
      const ratio = Math.min(devicePixelRatio || 1, 2);
      const pixelWidth = Math.round(width * ratio);
      const pixelHeight = Math.round(height * ratio);
      if (canvas.width !== pixelWidth || canvas.height !== pixelHeight) {
        canvas.width = pixelWidth;
        canvas.height = pixelHeight;
      }
      ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
      ctx.clearRect(0, 0, width, height);
      const scale = Math.min(width / 14, height / 8.3);
      const sin = Math.sin(angle);
      const cos = Math.cos(angle);
      const project = ([x, y, z]) => [
        width / 2 + scale * (x * cos - z * sin),
        height * .64 + scale * ((x * sin + z * cos) * .47 - y)
      ];
      const depth = ([x, y, z]) => (x * sin + z * cos) + y * .47;
      const shapes = [];

      function polygon(points, color, layer = null) {
        const averageDepth = points.reduce((sum, point) => sum + depth(point), 0) / points.length;
        shapes.push({ points, color, depth: layer ?? averageDepth });
      }

      // 在同一坐标系中投影设备模型、机械运动和扫描路径。
      function box(x, y, z, w, h, d, palette, topLayer = null) {
        const a = x - w / 2, b = x + w / 2, c = z - d / 2, e = z + d / 2;
        const top = y + h;
        polygon([[a, top, c], [b, top, c], [b, top, e], [a, top, e]], palette[0], topLayer);
        const side = sin > 0 ? b : a;
        polygon([[side, y, c], [side, y, e], [side, top, e], [side, top, c]], palette[1], topLayer === null ? null : topLayer + .001);
        polygon([[a, y, e], [b, y, e], [b, top, e], [a, top, e]], palette[2], topLayer === null ? null : topLayer + .002);
      }

      function disc(x, y, z, radius, height, palette) {
        const ring = Array.from({ length: 32 }, (_, index) => {
          const theta = index * Math.PI / 16;
          return [Math.cos(theta) * radius + x, Math.sin(theta) * radius + z];
        });
        for (let index = 0; index < ring.length; index += 1) {
          const [a, b] = ring[index];
          const [c, d] = ring[(index + 1) % ring.length];
          if (((a + c) / 2 - x) * sin + ((b + d) / 2 - z) * cos > 0) {
            polygon([[a, y, b], [c, y, d], [c, y + height, d], [a, y + height, b]], palette[1]);
          }
        }
        polygon(ring.map(([a, b]) => [a, y + height, b]), palette[0]);
      }

      function line(from, to, color, weight = 1, layer = null) {
        shapes.push({ points: [from, to], color, weight, depth: layer ?? (depth(from) + depth(to)) / 2 });
      }

      function drawLabel(text, point, dx, dy, highlight) {
        const [x, y] = project(point);
        ctx.font = '600 11px "Avenir Next", sans-serif';
        const labelWidth = ctx.measureText(text).width + 14;
        const left = Math.max(4, Math.min(width - labelWidth - 4, x + dx - labelWidth / 2));
        const top = Math.max(4, Math.min(height - 24, y + dy));
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(left + labelWidth / 2, top + 10);
        ctx.strokeStyle = highlight ? '#81e8f3' : '#6a8fa4';
        ctx.lineWidth = 1;
        ctx.stroke();
        ctx.fillStyle = highlight ? '#244b59' : '#152b3a';
        ctx.fillRect(left, top, labelWidth, 21);
        ctx.fillStyle = '#def0f7';
        ctx.fillText(text, left + 7, top + 14);
      }

      function phase(step, fallback = 1) {
        if (!step) return fallback;
        return reducedMotion.matches ? .55 : clamp((time - starts.get(step.id)) / Math.max(step.durationMs, 1));
      }

      function offset(step) {
        const region = regions.get(step?.regionId);
        return region ? [
          (region.x - (data.recipe.columns - 1) / 2) * -.24,
          (region.y - (data.recipe.rows - 1) / 2) * -.24
        ] : [0, 0];
      }

      const pastScans = scans.filter(step => starts.get(step.id) <= time);
      const target = pastScans.at(-1);
      const [targetX, targetZ] = offset(target);
      const [previousX, previousZ] = offset(pastScans.at(-2));
      const travel = clamp(phase(scan) * 5);
      const alignPhase = phase(running.find(step => step.type === 'align'));
      const alignShift = aligning ? Math.sin(alignPhase * 2 * Math.PI) * (1 - alignPhase) * .35 : 0;
      const stageX = (scan ? mix(previousX, targetX, travel) : targetX) + alignShift;
      const stageZ = 1 + (scan ? mix(previousZ, targetZ, travel) : targetZ);
      const load = phase(running.find(step => step.type === 'prepare'), validating ? 0 : 1);
      const waferX = load < 1 ? mix(-4.35, 0, load) : stageX;
      const waferZ = load < 1 ? mix(1.65, 1, load) : stageZ;
      const waferY = load < 1 ? .55 + Math.sin(load * Math.PI) * .65 : .69;
      const beamOn = scan && travel >= 1;

      for (let i = -7; i <= 7; i += 1) line([i, -.25, -4.5], [i, -.25, 4.5], '#254455', 1, -20);
      for (let i = -4; i <= 4; i += 1) line([-7, -.25, i], [7, -.25, i], '#254455', 1, -20);

      box(0, -.18, .55, 11.6, .36, 5.1, colors.base, -10);
      box(-4.35, .18, 1.65, 1.9, .34, 1.8, colors.dark);
      box(-4.3, .18, -.32, .85, .75, .8, preparing ? colors.cyan : colors.steel);
      const armEnd = [preparing ? waferX : -4.35, preparing ? waferY : .86, preparing ? waferZ : 1.05];
      const elbow = [mix(-4.3, armEnd[0], .48), 1.22, -.12];
      line([-4.3, .98, -.32], elbow, '#658aa0', 9);
      line(elbow, armEnd, preparing ? '#8ee1ed' : '#658aa0', 7);
      disc(elbow[0], elbow[1] - .08, elbow[2], .15, .16, colors.steel);
      box(armEnd[0], armEnd[1] - .08, armEnd[2], .42, .08, .36, colors.steel);

      box(0, .18, 1, 3.9, .13, 2.65, colors.dark);
      for (const railZ of [-.05, 2.05]) box(0, .31, railZ, 3.65, .09, .11, colors.steel);
      box(stageX, .40, stageZ, 2.58, .25, 2.06, aligning || scan ? colors.cyan : colors.steel);
      disc(waferX, waferY, waferZ, 1.03, .06, colors.wafer);
      const dieLayer = depth([waferX, waferY + .06, waferZ]) + 1.1;
      const scannedRegion = regions.get(scan?.regionId);
      for (let row = 0; row < data.recipe.rows; row += 1) {
        for (let col = 0; col < data.recipe.columns; col += 1) {
          const x = (col - (data.recipe.columns - 1) / 2) * .24;
          const z = (row - (data.recipe.rows - 1) / 2) * .24;
          if (Math.hypot(Math.abs(x) + .11, Math.abs(z) + .11) > 1.02) continue;
          const active = scannedRegion?.x === col && scannedRegion?.y === row;
          polygon([
            [waferX + x - .103, waferY + .063, waferZ + z - .103],
            [waferX + x + .103, waferY + .063, waferZ + z - .103],
            [waferX + x + .103, waferY + .063, waferZ + z + .103],
            [waferX + x - .103, waferY + .063, waferZ + z + .103]
          ], active ? '#aceff4' : '#708fac', dieLayer);
        }
      }

      box(0, .18, -1.46, .68, 3.78, .68, colors.steel);
      box(0, 3.57, -.17, .64, .39, 2.86, colors.steel);
      disc(0, 2.81, 1, .5, 1.11, colors.steel);
      disc(0, 2.56, 1, .29, .25, beamOn ? colors.cyan : colors.dark);
      box(1.07, 2.07, .89, .71, .5, .65, beamOn ? colors.cyan : colors.steel);
      if (aligning) {
        line([-.5, .78, 1], [.5, .78, 1], '#ffe6a3', 2, 5);
        line([0, .78, .5], [0, .78, 1.5], '#ffe6a3', 2, 5);
      }
      if (beamOn) {
        const sweep = (phase(scan) - .5) * .19;
        line([0, 2.56, 1], [sweep, waferY + .079, 1], 'rgba(111, 239, 255, .24)', 12, 5);
        line([0, 2.56, 1], [sweep, waferY + .079, 1], '#b4fbff', 2, 5);
        line([sweep, waferY + .079, 1], [.85, 2.13, .98], 'rgba(111, 239, 255, .65)', 1, 5);
      }

      box(4.1, .18, -.54, 1.6, 2.24, 1.39, colors.dark);
      for (let index = 0; index < 4; index += 1) {
        box(4.1, .47 + index * .43, .17, 1.35, .23, .14,
          process && phase(process) >= index / 4 ? colors.orange : colors.steel,
          depth([4.1, 2.42, .24]) + index * .01);
      }
      const consoleActive = validating || finalizing || complete;
      box(4.15, .18, 1.74, 1.36, .8, .91, colors.base);
      box(4.15, .96, 1.67, 1.24, .77, .22, consoleActive ? colors.cyan : colors.steel);
      if (process) {
        const cursor = phase(process);
        const pathStart = [1.46, 2.33, .89];
        const pathEnd = [3.45, 2.03, .16];
        line(pathStart, pathEnd, '#866c53', 1);
        for (let index = 0; index < 3; index += 1) {
          const pos = (cursor * 2 + index / 3) % 1;
          box(mix(pathStart[0], pathEnd[0], pos), mix(pathStart[1], pathEnd[1], pos),
            mix(pathStart[2], pathEnd[2], pos), .16, .14, .14, colors.orange);
        }
      }

      shapes.sort((a, b) => a.depth - b.depth);
      for (const shape of shapes) {
        ctx.beginPath();
        shape.points.forEach((point, index) => {
          const [x, y] = project(point);
          if (index === 0) ctx.moveTo(x, y);
          else ctx.lineTo(x, y);
        });
        if (shape.weight) {
          ctx.strokeStyle = shape.color;
          ctx.lineWidth = shape.weight;
          ctx.stroke();
        } else {
          ctx.closePath();
          ctx.fillStyle = shape.color;
          ctx.fill();
        }
      }

      drawLabel('机械臂 / 上料位', [-4.35, .72, 1.65], -10, 27, preparing);
      drawLabel(scan ? `Stage · ${scan.regionId}` : 'Stage / Wafer', [stageX, .68, stageZ + .8], -2, 28, Boolean(scan || aligning));
      drawLabel('Electron Beam', [0, 3.9, .9], -26, -31, Boolean(beamOn));
      drawLabel('Detector', [1.07, 2.54, .89], 26, -20, Boolean(beamOn));
      drawLabel(process ? `GPU · ${process.regionId}` : 'GPU', [4.1, 2.4, -.54], 14, -22, Boolean(process));
      if (width >= 410) drawLabel('控制器', [4.15, 1.3, 1.8], 20, 19, consoleActive);
    }

    const redraw = () => {
      if (snapshot) render(snapshot.time, snapshot.running, snapshot.linkState);
    };
    new ResizeObserver(redraw).observe(canvas);
    reducedMotion.addEventListener('change', redraw);
    document.querySelector('#rotateMachine').addEventListener('click', () => {
      angle = angle === .51 ? -.37 : .51;
      redraw();
    });
    return render;
  };
})();
