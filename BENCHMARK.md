# PR-04 有限候选搜索性能与验证记录

## 有限候选搜索

- 每个角色分别为 0..6 步生成固定宽度 32 的确定性路径束；每层先保留不同
  终点，再按金币、未知视野、区域引导、中央偏好和安全风险补足候选。
- 对 `k=0..6` 的互补路径做两角色笛卡尔组合，仍通过
  `evaluate_candidate` 完整复评执行顺序、己方碰撞、可见金币/炸弹/NPC 和
  敌方 hard/soft timing；没有用启发式分数替代最终规则检查。
- 纯探索评分保留两名角色的最小视野推进；净金币和损失优先级仍更高，因此
  单角色可达明显高价值金币时仍允许 `k=0/6`。
- 所有经济与战略分数完全相同时，优先更多成功移动，再进入固定的
  `k/order/actions` 确定性 tie-break。

## 热循环改动

- `Simulation` 不再携带或复制 `17×17` 动态盘面，只保留最多 `S=6` 个
  `(row, col, value)` 变更条目；重复修改同一格复用同一条目。
- 剩余金币 future tie-break 由每候选全图扫描改为预计算终点邻域值加
  `O(S)` 变更修正。
- `k=0` 与 `k=6` 时两个 `order` 的结果严格相同，只保留一个代表候选。
- 可见敌人先后手：我方先手场景硬占当前敌格；我方后手场景允许进入原格，
  对敌可达、金币竞争和终点占用使用封顶软风险。若硬场景路径未触碰当前敌格，
  后手场景从同一精确状态派生软风险，避免重复动作模拟；触碰时仍完整模拟双场景。

## 可重复命令

```sh
make clean && make && make test
make benchmark
make fuzz
make sanitize-test
make sanitize-fuzz
```

`make fuzz` 使用固定种子生成 10,000 个有效输入，执行两遍共 20,000 次真实
`moveDecision`，逐项比较两遍 `GameOutput` 的字节并校验合法性；同时覆盖边界、
墙、迷雾、金币、炸弹、快照、回合重置、0..7 个可重叠 NPC 与 0..2 个非重叠敌人。

`make sanitize-fuzz` 同样执行完整 10,000 输入双遍，使用 ASAN+UBSAN。

## 最近 release 基准

以下为 `tests/benchmark_player 128` 的本地记录；该程序分别混合典型、随机高动态、
双敌人高动态输入，并报告平均值、P90、P99、最大值及 checksum：

```text
samples=128 avg_ms=0.855178 p90_ms=1.22871 p99_ms=1.83021 max_ms=2.11158 checksum=15493138445843763678
kind0_avg_ms=0.715903
kind1_avg_ms=0.864013
kind2_avg_ms=0.988723
```

基准每个样本都调用真实 `moveDecision`，没有缩短动作长度或跳过候选联合复评。
固定种子输入和输出 checksum 可用于同一构建环境下的重复验证。

## PR-05 快照区域吞吐引导

- 区域热度把 `gold_generated` 与 `gold_collected` 视为已经证明的持续吞吐，
  把 `gold_remaining` 视为尚未采集的机会；三项均为正贡献。
- 热度按区域面积归一到 `13x4` 参考面积，避免 `9x9` 中央区只因面积更大
  获得无界优势。输入与结果均使用整数、截断到规则字段范围，并最终封顶为
  `[-4000, 4000]`。
- `occupants` 只产生最多 8 人、每人 40 分的有界竞争折扣。高生成且高采集的
  区域即使拥挤仍保持正信号；低生成、低剩余且拥挤的区域不会压过高吞吐区域。
- 同一快照信号以较弱权重进入 miner 终点评分、完整权重进入 explorer 终点
  评分。最终联合候选仍依次比较净金币、损失、当前可见剩余金币和战略分数，
  因而区域引导不会盖过六步内可见高价值金币及炸弹、NPC、敌方风险。

新增单测覆盖：高生成加高采集的正热度、低机会拥挤区与高吞吐区比较、同等
快照从中央移到右侧后的实际方向变化、miner/explorer 双角色区域响应，以及
相反方向六步可达金币的优先级。

本地 128 样本真实调用基准：

```text
samples=128 avg_ms=0.758004 p90_ms=0.935416 p99_ms=1.17063 max_ms=1.36821 checksum=14095277107284684584
kind0_avg_ms=0.635975
kind1_avg_ms=0.786752
kind2_avg_ms=0.853506
```

固定种子 10,000 输入双遍在 release 与 ASAN+UBSAN 构建均通过：

```text
fuzz_inputs=10000 passes=2 checksum=10821944429679084779 npc_overlap_pairs=2043
```

## PR-06 选择性视野购买

- 视野选择是规划完成后的独立后处理，只写 `vp`；相同历史和输入下的
  `actions`、`k`、`order` 与禁用视野的规划结果逐项一致。
- 信息值只统计当前仍为迷雾、但落入两名角色下一回合扩大视野并集的格子，
  两个视野的重叠只计一次。历史未知地形同时提供地形与动态信息，计 2 分；
  已知地形但本轮动态金币未刷新，计 1 分。半径 4 分值减半径 3 分值得到
  VP2 独有外环增量。
- 当前无可见金币时，前 100 回合只要半径 3 有新增价值就优先购买低成本
  VP1；中后期仅在半径 4 总信息值与独有外环都覆盖额外费用门槛时购买
  VP2，否则回退 VP1。可见金币为 1..5 时，购买阈值随可见金币及临近终局
  单调提高。
- 当前可见金币总额达到 6、持币不足、扩大视野没有任何新增信息，或
  `round=499` 时不购买。策略没有地图、对手或固定周期特判。
- 扩大视野刷新后的信息不会立即陈旧：任意购买后至少等待 5 个完整中间回合，
  第 6 回合才允许重新评估。每局记录估算视野费用并封顶 250 金币；同一回合
  的重复调用复用已缓存的 `vp`，既保持字节确定性，也不重复扣减预算。冷却与
  预算随持久状态在新对局信号处清零。
- fuzz 与 benchmark 的合法性校验相应接受 API 定义的 `vp=0..2`。

新增单测覆盖早期信息荒 VP1、中后期已探索地形的动态刷新 VP2、低额金币
VP1、高额金币/全盘当前可见/最后一轮不购买、两角色视野并集去重、三类输入
的规划字段不变、连续信息荒冷却、冷却后重购、同轮缓存、预算/持币限制、
跨局状态清零，以及重复历史序列的确定性和合法性。

本地 128 样本真实调用基准：

```text
samples=128 avg_ms=0.798706 p90_ms=1.07279 p99_ms=1.48254 max_ms=1.59567 checksum=14095277107284684584
kind0_avg_ms=0.673522
kind1_avg_ms=0.838883
kind2_avg_ms=0.885738
```

固定种子 10,000 输入双遍在 release 与完整 ASAN+UBSAN 构建均通过：

```text
fuzz_inputs=10000 passes=2 checksum=10821944429679084779 npc_overlap_pairs=2043
```

## PR-07 双角色安全行动分配

- 联合候选的比较层级仍为净金币、实际损失、未来金币、战略分数，因此行动
  分配偏好不能覆盖任何 `final_gold`、`total_loss` 或 `future_value` 差异。
- 模拟统计分别记录两名角色的成功移动步数。只有两名角色都成功移动，且整条
  联合路线没有炸弹、3 个以上 NPC、陈旧危险、可见/软记忆敌方路径风险、敌方
  终点风险或敌格碰撞尝试时，战略分数才获得有界共享行动值。
- 共享行动值取两名角色成功步数的最小值，交换 actor 0/1 后完全相同。它只在
  安全且经济评价相同的候选间优先 `k=1..5`，没有硬禁 `k=0/6`，也没有固定
  目标分布、地图或对手特判。

新增单测覆盖双方安全探索、双方各有可达金币、单角色六步高值金币、另一角色
被墙封闭、另一角色仅有炸弹/3 NPC/可见敌方风险、角色位置与持币交换对称，
并保留 PR-06 对 `actions/k/order` 与视野后处理独立性的既有测试。

本地 128 样本真实调用基准：

```text
samples=128 avg_ms=0.912688 p90_ms=1.46617 p99_ms=1.87808 max_ms=2.21738 checksum=9195465908743224000
kind0_avg_ms=0.786261
kind1_avg_ms=0.932635
kind2_avg_ms=1.0217
```

固定种子 10,000 输入双遍在 release 与完整 ASAN+UBSAN 构建均通过；release
输出为：

```text
fuzz_inputs=10000 passes=2 checksum=16236171803143555225 npc_overlap_pairs=2043
```

## PR-08 自适应区域承诺

- 快照收益把生成、采集、剩余金币和 `enter + leave`、occupants 竞争折扣统一
  换算为 52 格参考面积的整数密度；转换次数最多计 24 次、occupants 最多计
  8 人，最终热度保持在 `[-4000, 4000]`。
- 快照到达时确定当前承诺区域。相邻快照若挑战者领先不超过 160 热度则继续
  原承诺，超过后才切换；被承诺区域不会获得额外经济价值，其他正区域只在
  战略评分中承受最多 160 的有界折扣。
- 区域快照置信度从本轮 100% 线性衰减到第 10 轮后的 20% 下界；区域内当前
  可见或历史动态信息的新鲜度映射到 `[50%, 100%]`，两者共同折扣区域信号。
- 区域信号同时进入每层路径束相对起点的进展评分和最终端点评分。中间进展
  项最多为 `+/-48000` 束排序分，最终候选仍先比较净金币、损失、未来可见
  金币，最后才比较战略分；没有改动 PR-07 分配、PR-06 视野或敌方风险规则。
- 同一区域统计放在中央、上、下、左、右时，单测均验证路线距离向对应区域
  缩短；另覆盖单位面积等价、流动/拥挤折扣、快照和动态信息老化、滞回保持
  与切换、六步反方向高价值金币优先以及既有炸弹/NPC/敌方回归。

本地 128 样本真实调用基准：

```text
samples=128 avg_ms=0.667098 p90_ms=0.758709 p99_ms=0.794916 max_ms=0.82 checksum=9715532210396849002
kind0_avg_ms=0.555654
kind1_avg_ms=0.697417
kind2_avg_ms=0.750155
```

固定种子 10,000 输入双遍在 release 与完整 ASAN+UBSAN 构建均通过：

```text
fuzz_inputs=10000 passes=2 checksum=1375986178542659111 npc_overlap_pairs=2043
```

## PR-10 最终候选硬化

- 审计发现非法己方单位坐标会在模型判定无效之前进入 `observe_input`：它既可能
  用极端坐标参与位移差计算，也可能改写下一合法回合要使用的持久状态。入口现
  在先验证两名己方单位均位于 `17x17` 内且位置不重叠；空指针或无效布局直接
  返回固定全停输出，且不更新回合、地图、快照或视野预算。
- 新增单测以完整 `PersistentState` 字节比较证明非法调用不污染状态，并用
  `INT_MAX` 持币/金币/快照计数、7 个重叠 NPC 和最后一轮输入验证饱和、合法性
  与同轮字节确定性。既有测试继续覆盖 null、同轮重复、轮数回退、round 0
  清零、快照边界、连续历史重放和视野预算缓存。
- 合法输入上的 release fuzz checksum 仍为
  `1375986178542659111`，说明本次入口硬化没有改变 PR-08 策略输出。
- `make final-check` 固化了 clean、严格共享库、单测、benchmark、10,000 输入
  双遍 fuzz、完整 ASAN+UBSAN，以及 `moveDecision`/16 MiB 产物门禁。当前 macOS
  严格产物为 51,032 字节并通过 ABI 门禁；该大小不是 Linux ELF 证据。

本分支一次 128 样本 release 记录如下；微秒级本机调度会产生波动，验收仍以
主线程同环境复跑和官方 Linux 数据为准：

```text
samples=128 avg_ms=0.71804 p90_ms=0.81575 p99_ms=0.946917 max_ms=1.00625 checksum=9715532210396849002
kind0_avg_ms=0.600007
kind1_avg_ms=0.750341
kind2_avg_ms=0.805813
```

最终冠军来源仍为已验收 PR-08；PR-09 实验没有通过实战门禁，未进入本候选。
主线程从 PR-10 提交及最终本地合并分别重跑 `make final-check`，单测、固定种子
release 双遍 fuzz、完整 ASAN+UBSAN、ABI 与体积门禁均通过。最终干净 worktree
记录为：

```text
samples=128 avg_ms=0.771975 p90_ms=0.96725 p99_ms=1.1825 max_ms=1.21242 checksum=9715532210396849002
fuzz_inputs=10000 passes=2 checksum=1375986178542659111 npc_overlap_pairs=2043
```

官方 Linux GCC 14.3.1 干净复建记录：

```text
samples=128 avg_ms=1.03756 p90_ms=1.22305 p99_ms=1.23445 max_ms=1.24935 checksum=9715532210396849002
ELF bytes=33960 abi=moveDecision
SHA-256=d4175dc3f04d8485b436ad3157ce004660481fccd17daf4fc7fa0eb1d682c44f
```

下载产物的格式、大小、导出符号与 SHA-256 均和服务器一致。42 局、21,000 回合
真实日志回放中，PR-10 全部输出合法，且 `actions/k/order/vp` 与 PR-08 逐回合
完全一致。最终强手复赛 9 局为 0:9，平均己方 1305.3、对手 1923.7、净负分
618.3；由于 PR-10 对合法输入无策略差异，该随机样本不构成硬化层回滚依据。

额外分层公测矩阵选择约第 10/20/40/60/79/99 名并覆盖三图，共 4:14（样本
胜率 22.22%），平均己方 1459.2、对手 1738.9、净负分 279.7。分地图结果为
地图 1 `3:3`、地图 2 `1:5`、地图 3 `0:6`，后两图仍是最明确的残余弱点。

## PR-11 延迟分布与热点证据

PR-11 只增加测量，不修改 `player.cpp` 的策略、输出或接口。基准在同一
translation unit 中调用已经存在的 `observe_input`、`make_model_with_memory`、
`generate_actor_paths`、联合 `evaluate_candidate` 循环和视野后处理；每次内部
测量前复制 `g_state`，测量后恢复真实 `moveDecision` 产生的状态，并逐字节比较
输出。这样可以把输入观察/模型构建、双角色路径束、联合候选复评和视野后处理
分开观察，但不能把各阶段时间解释成严格的因果剖析。

```sh
make clean && make && make test
make benchmark
```

`make benchmark` 使用每个早/中/晚桶 384 个稳态样本、64 个显式 warmup，三种
kind 各 128 个样本，总计 1,152 个被计入分布的真实 `moveDecision` 调用。早期、
中期、晚期分别固定代表回合 32、220、460，保持策略阶段稳定；每个样本仍生成
不同的确定性地图、金币、障碍、敌方/NPC 输入。warmup 和每种 kind 的 fresh-state
cold-start 单独报告，不混入稳态 P90。输出单位是纳秒，包含 `avg/p50/p90/p95/p99/max`、
合法性计数和机器可读的一行 `SUMMARY`。

一次 macOS release 原始记录（`g++ -O2 -Wall -Wextra -Werror`）如下：

```text
CONFIG samples_per_bucket=384 warmup_samples=64 measured_samples=1152 buckets=early,middle,late kinds=0,1,2
COLD bucket=early kind=0 ns=725375
COLD bucket=early kind=1 ns=818792
COLD bucket=early kind=2 ns=927375
COLD bucket=middle kind=0 ns=601250
COLD bucket=middle kind=1 ns=725583
COLD bucket=middle kind=2 ns=789750
COLD bucket=late kind=0 ns=589500
COLD bucket=late kind=1 ns=778084
COLD bucket=late kind=2 ns=840083
DIST bucket=early kind=all samples=384 avg_ns=723888 p50_ns=748708 p90_ns=821167 p95_ns=843417 p99_ns=886250 max_ns=1013084
DIST bucket=middle kind=all samples=384 avg_ns=722799 p50_ns=755583 p90_ns=823041 p95_ns=840958 p99_ns=901792 max_ns=1483500
DIST bucket=late kind=all samples=384 avg_ns=720846 p50_ns=754167 p90_ns=816083 p95_ns=830375 p99_ns=923250 max_ns=1212125
HOT_SUMMARY bucket=early phase=observe samples=384 avg_ns=402 p50_ns=375 p90_ns=417 p95_ns=500 p99_ns=625 max_ns=1625
HOT_SUMMARY bucket=early phase=model samples=384 avg_ns=187148 p50_ns=184833 p90_ns=194125 p95_ns=198208 p99_ns=243708 max_ns=353208
HOT_SUMMARY bucket=early phase=paths_both samples=384 avg_ns=192396 p50_ns=189583 p90_ns=213667 p95_ns=221042 p99_ns=253417 max_ns=291708
HOT_SUMMARY bucket=early phase=joint_candidates samples=384 avg_ns=319483 p50_ns=317583 p90_ns=408167 p95_ns=413792 p99_ns=438459 max_ns=480458
HOT_SUMMARY bucket=early phase=vision_postprocess samples=384 avg_ns=23 p50_ns=0 p90_ns=42 p95_ns=42 p99_ns=125 max_ns=2834
SUMMARY samples=1152 avg_ns=722511 p50_ns=753833 p90_ns=820000 p95_ns=839791 p99_ns=901792 max_ns=1483500
checksum=16988285497767996352 illegal_outputs=0 hot_mismatches=0
```

同一构建立即重复一次，checksum 仍为 `16988285497767996352`，且两次均为
`illegal_outputs=0 hot_mismatches=0`。两次总平均分别为 722,511 ns 和 723,379 ns，
P90 分别为 820,000 ns 和 822,083 ns；P99 为 901,792 ns 和 941,417 ns。微秒级
调度、频率和系统负载会影响尾部，故后续比较必须固定机器、编译器、输入种子和
warmup 口径；该基准只建立可重复门槛，不声称消除噪声。

在上述原始记录中，早期桶热点 P90 约为：模型构建 194,125 ns、双角色路径束
213,667 ns、联合候选复评 408,167 ns、视野后处理 42 ns；输入观察约 417 ns。
三类主要规划阶段的平均值约为模型 187 us、路径束 192 us、联合复评 319 us，
因此联合复评和路径束是优先剖析对象；这是强关联证据，不是对整体延迟的因果
分解。视野后处理在该输入族中通常命中同轮缓存，不能据此推断所有平台输入的
视野开销。

## 先后手与平台延迟观察

主线程最终 27 局、13,500 回合日志显示：己方整局 P90 约 1.12--1.37 ms，
对手约 0.00019--0.0239 ms；己方在这批日志中为 `0/13,500` 先手。先后手与
P90 低值之间存在很强关联，且先手样本的结果优势很大，但当前日志同时混有
地图、对手、输入内容和平台调度差异，不能单凭相关性断言因果。日志时间字段
以纳秒为单位，文档中的毫秒/微秒均为单位换算，不能把时间量级误读成收益或胜率。
下一步需要平台控制先后手、地图、对手和同一候选的 A/B 试验验证。

PR-12 的行为等价门槛建议为：在相同输入族和平台条件下，P90 至少降低 35%，
并保持 checksum、合法性和平台收益不退化。若仍未跨过对手延迟阈值，PR-13
才考虑有界策略简化；PR-11 本身不做任何性能或策略优化。

## PR-12 行为等价性能优化

PR-12 只优化合法输入下的计算路径，不改变候选宽度、候选集合、评分、tie-break、
先后手混合、视野、区域、经济或持久化规则。实现包含四类等价变换：将纯几何的
视野重叠/中心距离移到进程内只读缓存；对隐藏格邻域使用与原距离判定完全相同的
有界循环，并在整图可见时跳过必为零的陈旧提示；按原 row-major 顺序保存当前正
金币格，供路径束上界只遍历可能非零的格；在整图可见且无相应风险时使用专用执行
路径，逐项保留边界、碰撞、拾取、炸弹与动态格更新语义。纯几何
`g_geometry_cache` 是进程内惰性初始化的只读缓存，会跨调用、跨局复用，但只保存
与局面无关的几何数据，不包含任何局面或策略状态；其余临时索引仍仅服务当前模型。

主线程在同一 macOS、编译器、输入族和 `384/64` benchmark 口径下独立复核：PR-11
三次总 P90 为 `808625/802125/809625 ns`，PR-12 三次总 P90 为
`509125/507667/511625 ns`，另一次 `make final-check` 的总 P90 为 `501958 ns`。

```text
PR11_P90_NS=808625,802125,809625
PR12_P90_NS=509125,507667,511625
PR12_FINAL_CHECK_P90_NS=501958
checksum=16988285497767996352 illegal_outputs=0 hot_mismatches=0
```

三次中位数为 PR-11 `808625 ns`、PR-12 `509125 ns`，降幅为
`(808625-509125)/808625 = 37.0382%`，超过 35% 门槛。
一次完整阶段摘要为：早/中/晚模型 P90 `20,625/23,292/23,666 ns`，路径束 P90
`113,000/114,541/115,750 ns`，联合候选 P90 `376,375/376,792/378,375 ns`。

行为证据：release fuzz 两遍 checksum 仍为 `1375986178542659111`；PR-11
benchmark checksum 仍为 `16988285497767996352`；`illegal_outputs=0`、
`hot_mismatches=0`。候选与 PR-11 基线共享库对 8,000 个确定性随机多回合输入逐字节
输出比较无差异。`make final-check` 的 release 单测、10,000 输入双遍 fuzz、
ASAN+UBSAN、ABI 与体积门禁均通过。

### 服务器 GCC 14.3.1 对照

主线程在赛事服务器 GCC 14.3.1 环境中使用同一 benchmark 口径独立复核，PR-11
三次总 P90 为 `1266549/1254778/1259428 ns`，PR-12 三次总 P90 为
`871733/867143/869723 ns`；六次 checksum 均为
`16988285497767996352`，且 `illegal_outputs=0`、`hot_mismatches=0`。两组三次
中位数分别为 `1259428 ns` 与 `869723 ns`，服务器降幅为
`(1259428-869723)/1259428 = 30.9430%`，未达到 35% 目标。

更重要的是，PR-12 服务器中位数 `869723 ns` 仍远高于已观测对手 P90
`0.00019--0.02392 ms`（`190--23920 ns`）。因此 PR-12 只能作为行为等价的
提速基础，不能作为最终参赛候选；该服务器证据明确触发 PR-13 的有界策略简化。
主线程已清理服务器临时目录并退出服务器会话。

## PR-13 极速直连规划器（候选，默认关闭）

PR-13 新增严格取值为 `0/1` 的编译开关 `GOLDRUSH_FAST_PLANNER`，默认值为 `0`。
宏为 `0` 时完全保留 PR-12 的 Model、双角色路径束和联合候选规划；宏为 `1` 时
`moveDecision` 仍使用同一 ABI、同一观察/视野/预算/跨局重置流程，但在观察之后走
独立的极速直连规划器，不调用 `make_model_with_memory`、`generate_actor_paths` 或
`evaluate_candidate`。在每次决策中，它先按当前可见、可在六步内到达、且不落入已知
墙/炸弹/可见敌人/三个以上 NPC 的金币格为两个角色独立选择确定性目标，不做事前
目标去重；没有目标时按回合与角色固定方向做探索。随后枚举 `k=0..6` 和两个执行顺序，共最多 14 个候选，
每个候选严格模拟两个角色合计六个贪心动作，动作优先缩短目标曼哈顿距离，遇到风险
或队友占位则尝试固定顺序的其他方向，最后等待。评分顺序为已估算拾取金币、成功
移动步数、目标距离进展、靠近三三分割点、执行顺序和字典序；候选使用固定小数组，
不分配堆内存、不计时、不随机、不访问网络。金币目标的估值先按到达该格的
Manhattan 距离计算最多访问次数：首次到达占用距离步数，余步按固定离开/返回两步
一访，最多模拟 `S` 次 `pickup_amount` 并递减剩余量；候选执行时再用至多 12 个访问
格的小日志共享地保留剩余量，防止重复拾取被重复计算。两个角色即使选中同一目标，
也由候选中的实际顺序、队友碰撞和共享剩余量决定是否有收益。

复杂度上界可审计：目标扫描最多 `2*17*17` 个格点；候选最多 `14*6` 个动作；每步
动作最多检查 4 个方向、最多 12 个金币访问日志，NPC 检查最多 7 个槽位。该路径
不构建约 10,304 个联合束候选。安全策略只承诺已知墙、当前炸弹、当前可见敌人、
三个以上当前 NPC 和队友占位不主动进入；迷雾格允许作为探索步，仍可能在未知动态上
承担信息不完全风险。

可重复命令：

```sh
make final-check                 # 默认宏 0，PR-12 回滚路径
make fast-final-check             # 宏 1 的严格构建、单测、fuzz、sanitizer、ABI
make fast-benchmark               # 384/64，早/中/晚各 384 个稳态样本
```

`make fast-benchmark` 的 benchmark translation unit 在 fast 模式下将真实公开
`moveDecision` 调用作为 hot replay，输出仍逐字节与被测公开调用比较，因此
`hot_mismatches` 有实际含义；已废弃的重型 Model/path/joint 槽位报告为零。以下是同一
macOS 工作站、同一构建和 `384/64` 口径下连续三次原始总分布（单位 ns）：

```text
run1 SUMMARY samples=1152 avg_ns=3436 p50_ns=3167 p90_ns=5916 p95_ns=6208 p99_ns=6917 max_ns=82792
run1 checksum=14644239313100291992 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY samples=1152 avg_ns=2273 p50_ns=1833 p90_ns=3209 p95_ns=3375 p99_ns=3958 max_ns=33083
run2 checksum=14644239313100291992 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY samples=1152 avg_ns=2285 p50_ns=1833 p90_ns=3250 p95_ns=3458 p99_ns=4250 max_ns=31375
run3 checksum=14644239313100291992 illegal_outputs=0 hot_mismatches=0
```

三次均满足本任务门槛 `P90<=12000 ns`、`P99<=20000 ns`，checksum 稳定且无非法
输出/热回放不一致。`make fast-final-check` 还通过了 fast 单测、固定种子 10,000
输入双遍 fuzz（checksum `15318515965758964936`）、ASAN+UBSAN 和 `moveDecision` ABI
门禁；fast 公共入口专项单测还直接追踪五类风险目标、近 6 金小堆/稍远大堆的实际拾取
（总收集严格超过小堆上限），以及 actor0 被墙封锁时 actor1 仍能获取共享金币；默认宏
0 的 `make final-check` 也通过。服务器与平台 A/B 结果见下节；PR-13 未改变默认宏，
不能据此宣称总胜率提升。未知迷雾动态、金币路径绕墙能力和区域快照利用仍明显弱于
PR-12，是后续优化的残余风险。

### 官方服务器与平台 A/B 结果

主线程在官方服务器 GCC 14.3.1 上对 `GOLDRUSH_FAST_PLANNER=1` 做了三次同口径
benchmark。三次 SUMMARY 的 P90 为 `6960/4770/4760 ns`，P99 为
`7860/5620/5590 ns`；三次 checksum 均为 `14644239313100291992`，且每次
`illegal_outputs=0`、`hot_mismatches=0`。对应 Linux x86-64 ELF 为 20,560 字节，
仅导出唯一 `moveDecision`，SHA-256 为
`60298a35b46bfa4b3dac821f2deeb3b5cd8dbe9e42219b5a1679170b3e1b9ca1`。

固定同一批 6 个对手、3 张地图的 18 局平台 A/B（game ID `295060`--`295077`）结果：

```text
PR10 baseline: 4/18
PR13 Fast:     3/18
PR13 Fast by map: m1=1/6, m2=1/6, m3=1/6
```

PR13 Fast 的三场胜利全部来自 `player270/Alpha牛`，即 Alpha 牛的三张地图各胜一场；
其余 15 局均负。该结果不支持总胜率提升，也不支持把 fast planner 设为默认。

平台逐局延迟中，我方 P50 约为 `4340--4750 ns`、P90 约为 `6000--6430 ns`。
9,000 个逐回合样本中，我方 `cost` 更低 1,524 轮，实际先手 1,529 轮，二者一致
8,995/9,000 轮；这说明逐回合 cost 几乎精确决定先后手，整局 P90 只是粗粒度代理。
对 Alpha 牛三局，我方先手分别为 `446/424/379` 轮并全部获胜；对 `player300`，
尽管我方整局 P90 更低，但对方 P50 仅 `1810--2060 ns`，我方先手仅
`91/95/79` 轮，三局全部失败；其余对手中我方先手极少或为 0。

结论：PR13 Fast 保留为可回滚的延迟/先后手机制实验路径，默认仍使用宏 0 的 PR12
完整规划器，不能作为最终参赛候选。后续优化目标应从整局 P90 转向 P50/逐回合 cost，
同时恢复和验证策略质量，再进行受控平台 A/B。

## PR-14 无状态 Turbo 规划器（实验，默认关闭）

PR-14 基于 PR-13 已合入提交 `b485e222e8615a39fa12463b64b4721928d684e8`，新增严格
取值为 `0/1` 的 `GOLDRUSH_TURBO_PLANNER`。默认值为 `0`；当它与
`GOLDRUSH_FAST_PLANNER=1` 同时启用时，编译会明确失败。宏为 `1` 时，公开
`moveDecision` 直接进入完全无状态路径：只读取当前 `GameInput`，不调用
`observe_input`、`make_model_with_memory`、`generate_actor_paths`、
`evaluate_candidate` 或 `choose_vision_purchase`，不读写 `g_state`，不分配堆内存、
不计时、不随机、不做 IO/网络访问，且 `vp` 固定为 0。

实现先以一个 row-major 网格扫描同时为两个角色选择六步内可达、且不被当前可见三个以上
NPC 或可见敌人占据的金币目标；
金币评分按实际 `pickup_amount` 对有限次重复访问估值，远处大堆因此可胜过近处六金小堆。
随后根据两个目标的价值决定固定分割点，以一条确定性、固定数组、至多六步的贪心路线
执行；共享访问日志避免两个角色对同一金币重复计收益。每个动作都会检查边界、已知墙、
当前炸弹、可见敌人、当前可见三个以上 NPC 以及队友当前占位。没有金币目标时使用
输入中的快照区域（按 `RegionStat.id` 映射）或分散的固定区域 waypoint；未知雾格仍允许探索。
算法不声称绕过
未知雾格的动态风险，也不声称平台胜率提升。

新增 Makefile 入口：

```sh
make turbo-final-check
make turbo-benchmark       # 384/64，早/中/晚各 384 个稳态样本
make turbo-fuzz
```

`turbo-final-check` 覆盖 Turbo 严格共享库、单测、benchmark、固定种子 10,000 输入
双遍 fuzz、ASAN+UBSAN、唯一 `moveDecision` ABI 与 16 MiB 体积门禁。Turbo 公共质量
语料输出 `QUALITY_SUMMARY`，至少统计合法输出、已知风险违规、即时模拟拾金与成功移动，
并用专项案例覆盖墙/炸弹/可见敌人/3+ NPC/队友五类风险、远大堆优于近六金小堆、
actor0 被封锁时 actor1 仍采金、共享目标不重复计收益、snapshot 区域 id 重排、以及
nullptr/越界/重叠单位无效入口的合法确定性 fallback。

同一 macOS 工作站、同一 `384/64` 口径、最终一阶 Turbo 路径连续三次原始摘要如下；
三次均满足 `P90<=2000 ns`、`P99<=3500 ns`，checksum 稳定，且没有非法输出或热回放
不一致：

```text
run1 SUMMARY samples=1152 avg_ns=1041 p50_ns=875 p90_ns=1958 p95_ns=2125 p99_ns=2334 max_ns=2542
run1 checksum=18148319124739633229 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY samples=1152 avg_ns=760 p50_ns=667 p90_ns=1417 p95_ns=1459 p99_ns=1625 max_ns=1709
run2 checksum=18148319124739633229 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY samples=1152 avg_ns=605 p50_ns=541 p90_ns=1125 p95_ns=1208 p99_ns=1333 max_ns=1417
run3 checksum=18148319124739633229 illegal_outputs=0 hot_mismatches=0
```

Turbo 单测质量摘要为：

```text
QUALITY_SUMMARY cases=9 legal=9 known_risk_violations=0 simulated_collected=480 successful_moves=51
```

Turbo 固定种子 fuzz 双遍 checksum 为 `6687440984626009241`；上述摘要及完整 sanitizer
运行均通过。官方服务器与平台 A/B 结果见下节；本地 benchmark 不单独用于宣称胜率或
先手比例，宏 0/PR-13 仍保留为回滚路径。

### PR-14 官方服务器与平台 A/B 验收

主线程在官方服务器 GCC 14.3.1 上对 `GOLDRUSH_TURBO_PLANNER=1` 做了三次同口径
benchmark。三次 SUMMARY 的 P50 为 `460/490/450 ns`，P90 为 `1310/1430/1250 ns`，
P99 为 `1610/1730/1440 ns`；三次 checksum 均为
`18148319124739633229`，且每次 `illegal_outputs=0`、`hot_mismatches=0`。对应
Linux x86-64 ELF 为 15,928 字节，仅导出唯一 `moveDecision`，SHA-256 为
`3c78426e693e4a1e3e5f67647b1f7dd4a27cf520fe376f0496b7db08f5d20ad0`。

固定同一批 6 个对手、3 张地图的 18 局平台 A/B 结果如下；`296993` 不属于我方本批，
因此不计入样本：

```text
game IDs: 296984-296992, 296994-297002
PR10 baseline: 4/18
PR13 Fast:     3/18
PR14 Turbo:    10/18 = 55.6%
PR14 by map:   m1=3/6, m2=3/6, m3=4/6
```

按对手统计：

```text
player270 Alpha牛: 3/3
player7:           3/3
player123:         1/3
player300:         3/3
player224:         0/3
player151:         0/3
```

平台逐局延迟中，我方 P50 为 `990--1280 ns`，P90 为 `1320--1610 ns`。9,000 个逐回合
样本中，我方 cost 更低 5,133 轮，实际先手 5,163 轮，二者一致 `8969/9000`；这再次
验证 cost/P50 与先后手高度一致。Alpha 牛三局我方先手均为 `500/500` 并全部获胜；
player7 三局先手为 `449/445/457` 并全胜；player123 三局先手为 `292/246/318`，
仅地图3获胜；player300 三局先手为 `492/484/474` 并全胜；player224 与 player151
几乎全为后手，合计 `0/6`。

结论：在相同固定对手样本中，PR14 Turbo 相对 PR10 与 PR13 Fast 均显示实战收益，达到
PR14 实战验收，作为下一依赖栈的候选基础；但样本仅 18 局，不能外推正式新地图或总体
长期胜率，当前仍默认关闭。主要残余风险是无长期地图记忆、零视野购买、绕墙能力较弱，
以及无法反超约 `0.18--0.28 us` 的极快对手。

## PR-15 Turbo 可见窗口扫描

PR-14 Turbo 的正式 vp=0 输入中，`grid` 的非雾动态格只出现在两个己方角色当前
半径 2 方形视野的并集。PR-15 将 Turbo 目标发现从 17x17 全盘扫描缩为两个截断矩形
的并集扫描；重叠格只处理一次，目标评分、行列 tie-break、NPC/敌人过滤与后续路线
安全检查保持不变。生产路径没有保留全盘参考热路径。

因此，下面的等价承诺只适用于合法 vp=0 宿主输入。合成的“视野外仍有可见金币”输入
不在等价承诺内；Turbo benchmark 在 Turbo 条件下将历史全盘合成输入归一到合法视野，
默认/Fast benchmark 不做此归一化。

Turbo 单测包含固定种子 20,000 条合法 vp=0 输入，逐条将两个 TurboTarget 与测试内
17x17 全盘参考扫描比较，并用参考目标重放给定目标后的规划，比较真实公开
`GameOutput` 的完整字节；双遍 checksum 必须一致：

```text
TURBO_WINDOW_EQUIV inputs=20000 passes=2 checksum=15345505160056744096
```

同一 macOS `384/64` Turbo benchmark 连续三次：

```text
run1 SUMMARY samples=1152 avg_ns=249 p50_ns=250 p90_ns=375 p95_ns=458 p99_ns=542 max_ns=667
run1 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY samples=1152 avg_ns=225 p50_ns=208 p90_ns=375 p95_ns=417 p99_ns=500 max_ns=625
run2 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY samples=1152 avg_ns=200 p50_ns=167 p90_ns=333 p95_ns=375 p99_ns=459 max_ns=584
run3 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
```

三次均满足 P50<=350 ns、P90<=900 ns、P99<=1500 ns，且没有非法输出或热回放不一致。

## PR-15 主线程验收、服务器与平台证据

主线程在真实 worktree 完成 branch、HEAD、merge-base、完整 diff、越界文件和 clean 状态
复核，`git diff --check` 通过。默认 `make final-check`、Fast `make fast-final-check`、
Turbo `make turbo-final-check` 均通过；Turbo 20,000 条合法 vp=0 等价测试为：

```text
TURBO_WINDOW_EQUIV inputs=20000 passes=2 checksum=15345505160056744096
```

主线程本地同一 `384/64` Turbo benchmark 三次原始结果：

```text
run1 SUMMARY avg_ns=169 p50_ns=166 p90_ns=250 p95_ns=292 p99_ns=375 max_ns=2333
run1 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY avg_ns=157 p50_ns=166 p90_ns=250 p95_ns=292 p99_ns=334 max_ns=417
run2 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY avg_ns=160 p50_ns=125 p90_ns=250 p95_ns=292 p99_ns=334 max_ns=459
run3 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
```

官方服务器 GCC 14.3.1 三次 Turbo benchmark：

```text
run1 SUMMARY avg_ns=208 p50_ns=160 p90_ns=380 p95_ns=420 p99_ns=530 max_ns=700
run1 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY avg_ns=205 p50_ns=160 p90_ns=370 p95_ns=420 p99_ns=500 max_ns=680
run2 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY avg_ns=220 p50_ns=160 p90_ns=380 p95_ns=440 p99_ns=530 max_ns=13801
run3 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
```

Linux x86-64 ELF 为 15,928 bytes，仅导出 `moveDecision`，SHA-256 为
`e22d3438c0b8b51e026f7e292c2f89880e6244384932f108c88c5fb85332de96`。

固定矩阵为 game `299246-299254`、`299256-299264`，`299255` 不属于本栈。PR15 胜负
为 `9/18`；地图 1/2/3 均为 `3/6`，对手分解为 player270 `3/3`、player7 `3/3`、
player123 `3/3`、player224 `0/3`、player151 `0/3`、player300 `0/3`。

9,000 回合聚合：我方 P50/P90=`990/1340 ns`，对手 P50/P90=`950/7670 ns`；我方
cost 更低 `4243` 轮、实际先手 `4286` 轮，cost/order 一致 `8957/9000`。逐局证据中，
慢于我方的三组为 `9/9`，快于我方的三组为 `0/9`，支持逐回合 cost 决定顺序；整局 P90
只能作为代理指标。

PR14 对照为 `10/18`。由于 PR15 在合法 vp=0 输入上与 PR14 逐输入严格等价，本批
`9/18` 不能单独判定策略质量退化。PR15 平台约为 `0.88--1.14 us` P50、`1.16--1.44 us`
P90，虽较 PR14 略低，仍抢不过 player224/151 以及多数 player300 回合，说明平台存在
benchmark 未反映的固定/调用开销；真实地图随机性和局间样本仍是残余风险。

PR15 已发布远端 Draft PR #14，远端未合并；PR17 仍待主线程发布。

## PR-17 模拟赛发布冻结

PR-17 只做发布默认值、构建矩阵和说明，不改变 PR-15 Turbo 的目标评分、动作、
安全逻辑、常量或输出。源码未显式传宏时 Turbo 默认值为 `1`；普通 `make`、
`make final-check` 通过 Makefile 显式构建 `Turbo=1/Fast=0` 的 `player.so`。
Turbo 是无持久状态路径，固定 `vp=0`。Fast 命令显式传
`-DGOLDRUSH_TURBO_PLANNER=0 -DGOLDRUSH_FAST_PLANNER=1`，legacy 命令显式传
`-DGOLDRUSH_TURBO_PLANNER=0 -DGOLDRUSH_FAST_PLANNER=0`；两宏同时为 1 和非法值
均必须编译失败。可验证目标为：

```sh
make final-check          # 发布默认 Turbo，产出 player.so
make turbo-final-check    # 显式 Turbo
make fast-final-check     # 显式 Fast
make legacy-final-check   # 显式 legacy
make macro-check          # 默认/显式四路及冲突/非法宏矩阵
```

PR-15 已验收固定矩阵为 6 个对手、3 张地图、18 局，战绩 `9/18`；9,000 回合
`cost/order` 一致 `8957/9000`。该矩阵是冻结版本的已知平台证据，不是新增胜率
证据；默认 Turbo 是发布决策。提交只需要生成的 `player.so`，命令中不得写凭据、
服务器 IP 或 token。PR-16 热路径实验拒绝，未进入发布构建。
