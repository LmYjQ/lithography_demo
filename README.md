# Recipe Engine Demo

这是一个使用 C++20 实现的本地 Recipe 执行与电子束检测流程 Demo，重点展示工作流正确性、状态恢复和模拟边界，不模拟真实电子束物理过程。

## 已实现能力

- 解析并校验精简版 Recipe YAML；
- 将 Recipe 编译为 DAG；
- 按依赖关系和独占资源进行调度；
- 使用异步、幂等的 Mock Device 命令；
- 将 Checkpoint、Event Journal、Frame Manifest 和缺陷结果保存到 SQLite；
- 演示 `STATUS_UNKNOWN` 后查询同一 `commandId`，避免重复扫描；
- 生成由固定 `seed` 驱动的可复现模拟检测数据；
- 通过浏览器回放 DAG、Wafer Map、设备状态、Timeline 和缺陷结果；
- 可选使用独立 `mock-device` 进程和 Unix Domain Socket 演示真实 IPC 边界。

## 运行方式

```bash
make test       # 编译并运行单元测试与恢复测试
make run        # 使用同进程 Mock Device 运行一次任务
make run-ipc    # 启动独立 mock-device 进程并通过 Unix Domain Socket 运行
make serve      # 生成回放数据并在 8080 端口启动页面
make serve-recovery # 执行进程恢复演示并启动回放页面
```

运行 `make serve` 后访问 `http://localhost:8080`。页面回放的是 C++ Engine 生成的真实 Event Journal，并不是在 JavaScript 中重新实现了一套 Scheduler。

将鼠标悬停在任意 `i` 标记上，或使用键盘将焦点移到该标记，可以查看三类说明：Demo 如何模拟、真实系统通常如何实现、Demo 有意省略了什么。

## 模拟边界

这是架构 Demo，不是电子束物理仿真器：

- 定时器替代设备运动、数据采集和算法计算耗时；
- Mock Device 命令表替代真实设备控制器；
- Frame Manifest 只有元数据，不包含真实图像像素；
- 缺陷记录由伪随机生成器产生，不代表真实检测精度；
- SQLite 替代生产数据库、对象存储和 MES 数据链路。

每个编译后的 Step 都携带 `SimulationInfo`，统一描述模拟方式、真实实现和被省略的复杂度。这些信息由 C++ 核心导出给页面，避免 CLI、测试、页面和文档出现不同口径。

## 执行与恢复

Engine 会把 Step Checkpoint 和 Event Journal 持久化到 SQLite。一次性通信超时会产生 `STATUS_UNKNOWN`；Engine 随后使用相同的 `commandId` 再次查询，而不是盲目重发可能已经执行的物理动作。

测试还会模拟扫描执行期间 Engine 崩溃：新的 Engine 实例读取 Checkpoint，并与仍然存在的 Mock Device 命令状态对账。已经提交的扫描不会重复，在途扫描会重新挂接。

基础恢复测试中的 Mock Device 与 Engine 位于同一测试进程，只是在接口层模拟独立设备。`make run-ipc` 则会启动独立 OS 进程，使设备命令表真正脱离 Engine 生命周期。

## 确定性模拟数据

每个计划区域会生成 12 个 Frame Manifest，以及若干模拟缺陷记录。Recipe 中的 `seed` 保证 Frame checksum、缺陷坐标、confidence 和名义尺寸可复现。

数据保存在以下 SQLite 表中：

- `inspection_runs`
- `inspection_frames`
- `inspection_defects`

在页面选择一个 Wafer Die 并移动 Timeline：扫描完成后显示 Frame Manifest 数量，处理完成后显示缺陷列表。

这不是物理或图像质量仿真。Demo 不包含像素数据、光学模型、传感器噪声、标定、配准、经过验证的检测算法，也不能提供有意义的 false-positive 或 false-negative 指标。`defectProbability` 只是对每个模拟 Frame 执行一次 Bernoulli 抽样。

## 独立 Mock Device IPC

`make run-ipc` 会启动独立的 `build/mock-device` 进程，并通过 Unix Domain Socket 连接 Recipe Engine。设备进程持有命令表，因此 Engine 进程消失不会清除已经接受的设备命令。

精简行协议支持：

- `START`：提交扫描命令；
- `QUERY`：查询命令状态；
- `INJECT_TIMEOUT`：注入一次查询超时；
- `COUNT`：检查命令提交次数。

演示结束时三个命令的提交次数均应为 1，证明 R03 对账恢复没有造成重复扫描。

Unix Domain Socket 是真实的本机 IPC，但通信适配器仍然是模拟实现。它没有实现厂商协议、网络传输、认证、Safety PLC、硬实时 Deadline 或时钟同步。

## 页面展示

页面顶部的 3D 剖视图和 Wafer Map 共用 Event Journal。可以暂停、拖动时间轴、点击「下一事件」，或点击执行计划里的 Step 名称跳到该动作的起点。点击「切换视角」可以从另一个角度观察 Stage 和 Detector。

| Step | 3D 画面 |
| --- | --- |
| `validate` | 控制器亮起，校验 Recipe。 |
| `prepare` | 搬运机械臂把 Wafer 从上料位送到 Stage。 |
| `align` | Stage 微调，可见坐标参考线。 |
| `scan_Rxx` | Stage 把目标 Die 移到电子束下，Detector 点亮。 |
| `process_Rxx` | 橙色方块表示 Frame 数据流，GPU 节点逐级点亮。可以和下一个区域的扫描同时看到。 |
| `finalize` | 控制器汇总结果，Wafer Map 可查阅缺陷。 |

动作位置按事件时间插值。机械尺寸、电子束路径、搬运轨迹和数据流都是示意。将鼠标悬停在 3D 标题旁的「i」上，或用键盘聚焦，可查看模拟边界。

- DAG Step 状态和每个 Step 的模拟边界说明；
- 与扫描、处理状态联动的 Wafer Map；
- 逻辑设备遥测和资源占用；
- 可拖动的 Timeline，以及注入的 `STATUS_UNKNOWN` 事件；
- Frame Manifest、缺陷坐标、confidence 和尺寸；
- 桌面、双列和单列响应式布局。

内置 YAML Parser 只支持仓库中的 Demo Schema。生产实现应使用成熟 Parser，并增加 Schema、单位、标定、权限和设备能力校验。

## 恢复演示与验收

运行 `make serve-recovery`，打开 [本地控制台](http://localhost:8080)，点击「开始回放」，或拖动 Timeline 到以下位置：

| 模拟时间 | 可以观察到的现象 |
| --- | --- |
| 1.9 s | R01 开始处理，同时 R02 开始扫描，两者占用不同资源。 |
| 2.9 s | R03 的查询触发 `STATUS_UNKNOWN`。 |
| 3.0 s | Engine 在故障注入点退出。启动新的 Engine 进程后，Timeline 显示 `RECOVERING` 与 `RECONCILED`。 |
| 结束 | 选择 Wafer 上的 Die 查看缺陷，在终端核对三个扫描命令均只提交一次。 |

故障注入在预设逻辑时刻提交 Checkpoint，然后调用 `_Exit` 结束 Engine。独立 Mock Device 在两次 Engine 运行之间保留命令表，并根据传入的模拟时钟计算扫描状态。这个场景覆盖预设故障点与进程重启。页面将重启前后的 SQLite 事件合并回放。

`make run-recovery` 只运行终端演示。`make test-e2e` 检查恢复事件、任务完成状态和扫描提交次数。`make test-sanitize` 使用 AddressSanitizer 和 UndefinedBehaviorSanitizer 运行核心测试。
