# GoldRush 2.0 PR Stack

本文件记录从示例策略到可提交 C++ 策略的串行实现栈。PR-01 至
PR-03 已形成可审查、可回滚的远端 Draft PR；后续实战优化继续以
已验收栈为基础，未经主线程审核不提交比赛阶段版本、不合并 PR。

## 基线

- 基础分支：`main`
- 基线内容：官方示例接口与代码、规则说明、`STRATEGY.md`
- 总体验收：`make clean && make`、测试程序全部通过、`player.so` ABI 可加载、输出始终合法、基准耗时远低于 300ms。

## PR-01 `stack/01-core-planner`

基础：`main`

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`（新建）
- `Makefile`（仅添加测试/检查目标）

边界：

- 确定性 6 步联合搜索；
- 动态枚举 `k` 与 `order`；
- 精确模拟己方碰撞、障碍、可见金币重复拾取、可见炸弹、当前 NPC 踩踏；
- 合法、确定性兜底；
- 不实现跨回合记忆、区域快照、敌方预测或视野购买。

验收：

- C++17 `-Wall -Wextra -Werror` 构建通过；
- 单元测试覆盖重复拾取、当前步碰撞后继续、动态步数分配、角色执行顺序、炸弹和踩踏；
- 所有输出字段合法；
- 不修改所有权范围外文件。

## PR-02 `stack/02-persistent-intel`

基础：已验收的 `stack/01-core-planner`

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- 可新增 `tests/test_scenarios.cpp`
- `Makefile`（仅测试目标需要时）

边界：

- 跨回合静态/动态地图记忆；
- `round==0` 对局重置；
- 未知格探索和最终视野覆盖价值；
- 五区域快照热度；
- 采矿者/探索者动态分工；
- 仍默认 `vp=0`；不实现敌方先后手概率模型。

验收：

- 继承并通过 PR-01 全部测试；
- 新测试证明跨回合记忆、对局重置、区域引导和探索去重有效；
- 无越界、未初始化状态或跨局污染；
- 不修改所有权范围外文件。

## PR-03 `stack/03-adversarial-hardening`

基础：已验收的 `stack/02-persistent-intel`

文件所有权：

- `player.cpp`
- `tests/**`
- `Makefile`
- 可新增 `BENCHMARK.md`

边界：

- 可见敌方竞争与阻挡的保守模拟；
- 无直接先后手输入时的鲁棒混合估值；
- 随机/性质测试：输出合法、状态不越界、确定性；
- 延迟基准和最终构建/ABI 检查；
- 不启用未知费用的自动视野购买，不使用多线程或联网。

验收：

- 继承并通过前两层全部测试；
- 固定种子随机测试至少 10,000 个输入；
- `make clean && make && make test` 通过；
- `player.so` 导出 `moveDecision`；
- 典型与随机基准决策耗时留有数量级安全余量；
- 不修改所有权范围外文件。

## 公测实战门禁（提交 `03006af`）

- Linux 编译机：GCC 14.3.1，产物 29,200 字节，导出 `moveDecision`；
- 官方实测耗时：本队 P90 约 13.9 ms，榜首样本约 0.21--0.34 us；
- 对公测第 13 名：三图首轮 3:0，地图 3 追加九局后累计 10:0；
- 对公测第 2--4 名：每位覆盖地图 1/2/3，合计 0:9；
- 逐回合日志显示本队持续后手，且无即时金币时存在较高停留率；
- 结论：PR-03 仅作为可运行基线，暂不提交模拟赛。

## PR-04 `stack/04-fast-candidate-search`

基础：已验收的 `stack/03-adversarial-hardening`（`03006af`）

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `tests/benchmark_player.cpp`
- `BENCHMARK.md`
- `Makefile`（仅测试或基准目标需要时）

边界：

- 用确定性的有限候选/束搜索替代全量 `5^6 * 7 * 2` 穷举；
- 候选必须覆盖可见金币、未知视野、区域引导、安全移动和己方协同；
- 无收益完全相同时优先有效移动，避免由字典序造成无意义停留；
- 保留 PR-03 的地图记忆、敌方时序、炸弹/NPC/碰撞和 ABI 语义；
- 不加入视野购买、线程、地图编号特判、对手特判或联网行为。

验收：

- 继承并通过现有单测、固定种子双遍模糊测试和 sanitizer；
- 新增测试证明确定性、候选合法、可见高价值金币可达时会采集、纯探索
  场景不会无理由全停；
- 本机 128 样本平均耗时不高于 1.5 ms，P99 不高于 4 ms；
- Linux 编译机重新构建并核对 ABI、大小和基准；
- 不修改所有权范围外文件。

## PR-04 实战门禁（提交 `378858b`）

- 官方 P90：约 20 ms 降至 1.22 ms；
- 九局强手 A/B：仍为 0:9，平均净负分由约 1,023 降至 867；
- 平均采集量：1,419 提升至 1,578；显式停留率：29.3% 降至 5.8%；
- 中央区单位占用仅由 45.5% 升至 46.6%，仍明显低于官方公开强基线
  RaptorLake/SkyLake 的约 80%；
- 结论：PR-04 作为独立性能层保留，暂不提交模拟赛；PR-05 只处理区域
  吞吐引导，不混入 `k`、视野购买或风险模型变更。

## PR-05 `stack/05-region-throughput`

基础：已验收的 `stack/04-fast-candidate-search`（`378858b`）

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `BENCHMARK.md`

边界：

- 将快照区域信号从“剩余金币减拥挤/已采集”改为“生成、采集与剩余共同
  表示吞吐机会，occupants 仅作有界竞争折扣”；
- 区域信号必须由快照自适应获得，不得按地图编号、对手或固定中央区特判；
- 正高吞吐区域同时影响采矿者和探索者终点，但当前可见金币、炸弹、NPC、
  敌方和净金币优先级仍高于区域引导；
- 不改有限路径束宽度、`k` 候选集合、`vp`、敌方时序或持币避险。

验收：

- 单元测试覆盖：高生成高采集区域仍为正信号；低生成但拥挤区域不应胜出；
  将热区从中央换到任意外围区域时方向随快照变化；当前可见高价值金币仍优先；
- 继承并通过单测、release 双遍 fuzz、sanitizer 与 ABI/大小检查；
- 本机 128 样本平均不高于 1.5 ms、P99 不高于 4 ms；
- 4,500 个真实输入回放全部合法，且不得显著恶化停留率或耗时；
- Linux 编译机复建后进行相同强手九局矩阵；仅在净负分或胜率有稳定改善时
  保留，否则回滚 PR-05，不创建后续依赖栈。

## PR-05 实战门禁（提交 `4db9959`）

- 本机主线程复测：平均 0.890 ms，P99 1.855 ms；release 与
  ASAN+UBSAN 的 10,000 输入双遍 fuzz 均通过；
- 4,500 个 PR-04 强手真实输入回放全部合法，平均 0.691 ms、P99 0.954 ms；
- Linux GCC 14.3.1：平均 1.143 ms、P99 1.537 ms，ELF 29,664 字节，
  ABI 与回传 SHA-256 一致；
- 同三位强手、三张地图九局仍为 0:9，但平均己方得分 1,086 提升至 1,176，
  平均净负分 867 降至 768，平均拾取量 1,578 提升至 1,650；
- 中央驻留率 46.6% 提升至 46.9%，等待动作率 5.76% 上升至 6.77%，
  场上平均焚毁金币 652 上升至 707；
- 结论：满足净负分改善门槛，作为独立自适应快照层保留；等待率、焚毁量和
  仍无强手胜局列为后续风险，暂不提交模拟赛。

### PR-05 扩展对手样本

- 另选当时公测榜约第 5、10、20、35、50、80、90、100 名且未参加原九局
  矩阵的八个对手，每位覆盖地图 1/2/3，共 24 局；
- 结果为 0 胜 24 负，平均己方 1,080.6、对方 2,032.8，平均净负分 952.2；
- 地图 1/2/3 分别 0:8，平均净负分 932.1、1,194.5、729.9；地图 2 是当前
  最明显弱项；
- 榜单胜率与本队单局难度不单调，因此后续各层必须保持同对手、同地图 A/B，
  不能用名次替代直接结果。该样本确认 PR-05 对公测中游也没有竞争胜率。

## PR-06 `stack/06-selective-vision`

基础：已验收的 `stack/05-region-throughput`（`4db9959`）

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `tests/fuzz_player.cpp`（仅将 `vp` 合法性断言从固定 0 改为 `0..2`）
- `tests/benchmark_player.cpp`（仅将 `vp` 合法性断言从固定 0 改为 `0..2`）
- `BENCHMARK.md`

边界：

- 只根据当前可见金币、持币、持久地图中的未知格、扩大视野预计新增覆盖和
  剩余轮数选择 `vp=0/1/2`；
- 7×7、9×9 费用使用公开日志确认的 2、3 金币，效果只为下一回合一轮；
- 可见金币为零且扩大范围能提供新信息时积极购买；低额可见金币允许保守
  购买；高额可见金币、没有新增覆盖或最后一轮不购买；
- 不使用固定地图、对手、榜单身份或联网信息，不通过固定周期模拟购买率；
- 不改动作、`k`、`order` 的候选生成与评分，不改区域热度、敌方时序、风险
  权重或状态重置。
- fuzz 与 benchmark 的输入生成、样本数、计时和 checksum 口径不得改变；测试
  基础设施只解除旧的 `vp==0` 假设。

验收：

- 单测证明零可见金币且存在新覆盖时会购买、中后期信息荒优先 9×9、低额机会
  可选择 7×7、高额机会/无新覆盖/最后一轮保持 0；
- 同一输入除 `vp` 外的 `actions/k/order` 与 PR-05 一致；
- 继承并通过单测、release 双遍 fuzz、完整 sanitizer、ABI/大小和性能门槛；
- 4,500 个真实输入回放合法，购买率与预期费用可解释；
- Linux 复建后执行同一强手九局矩阵，以扣除视野费用后的平台最终得分比较；
  仅在平均净负分或胜率改善且没有明显性能退化时保留，否则回滚 PR-06。

## PR-06 实战门禁（提交 `3b528e0`）

- Luna 初版 `ba1e07d` 在 4,500 回合回放中购买率 54.33%、估算费用约
  787.8 金币/局，主线程拒绝；原线程追加 `3b528e0`，加入同轮缓存、6 回合
  信息刷新间隔与每局 250 金币预算；
- 修正后 4,500 回合全部合法，`actions/k/order` 与 PR-05 差异为 0，购买率
  13.64%、估算费用 199.4 金币/局，平均 0.719 ms、P99 1.364 ms；
- 主线程严格构建、单测、release 10,000 输入双遍 fuzz、完整 ASAN+UBSAN
  fuzz 均通过；本机平均 0.863 ms、P99 1.770 ms；
- Linux GCC 14.3.1 平均 1.168 ms、P99 1.738 ms，ELF 33,880 字节，ABI 与
  回传 SHA-256 一致；
- 同三位强手、三图各重复两轮，共 18 局。PR-05 平均净负分 730.3，PR-06
  为 699.7，改善 30.6 分；两者均 0:18；
- PR-06 18 局真实平均费用 199.1，购买率 13.62%，接近 61 场公开强基线的
  15.32%；地图 2 平均改善 169 分，地图 1/3 分别恶化 6/71 分；
- 结论：满足全局平均净负分改善门槛，作为独立视野层保留；改善幅度小、分地图
  不稳定且仍无强手胜局，暂不提交模拟赛。

## PR-07 `stack/07-balanced-allocation`

基础：PR-06 实战门禁后的已验收候选；若 PR-06 被回滚，则以 PR-05
`4db9959` 为基础。

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `BENCHMARK.md`

边界：

- 只调整 `k=0..6` 联合候选的分配偏好：两角色都有安全且有价值的动作时，
  通过边际收益与机会成本优先 `k=1..5`；
- 不硬禁 `k=0/6`。单角色六步内可取得明显高价值金币，或另一角色只有碰撞、
  炸弹、踩踏、敌方高风险动作时，仍允许极端分配；
- 不改每角色束宽、动作模拟、区域热度、视野策略、敌方时序、持久状态或 ABI；
- 不使用固定地图、对手或目标购买率。

验收：

- 单测覆盖双侧安全探索时非极端分配、双侧各有金币时均能行动、六步高价值
  金币仍允许极端分配、另一侧全危险时不强迫移动；
- PR-06/当前候选的金币、碰撞、炸弹、NPC、敌方时序测试全部保持通过；
- release 双遍 fuzz、完整 sanitizer、ABI、大小和既有性能门槛通过；
- 4,500 回合回放中 `k=0/6` 显著下降且等待率不恶化；Linux 复建后用同一九局
  强手矩阵验收，仅在平均净负分或胜率改善时保留，否则回滚。

## PR-07 实战门禁（提交 `548c18e`）

- 主线程核对独立 worktree、分支、父提交、完整 diff 与文件范围；仅修改
  `player.cpp`、`tests/test_player.cpp` 和 `BENCHMARK.md`，无越界修改；
- 33 局、16,500 回合真实日志回放全部合法。相对 PR-06，`k=0/6` 从
  45.02% 降至 25.27%，双角色均成功移动从 46.62% 升至 71.92%，等待动作
  从 0.42% 降至 0.18%；无可见金币时极端分配从 38.15% 降至 1.18%；
- PR-06 视野输出逐回合完全一致；严格构建、全部单测、release 10,000 输入
  双遍 fuzz 与完整 ASAN+UBSAN 均通过；
- Linux GCC 14.3.1 平均 1.113 ms、P99 1.662 ms，ELF 33,888 字节，ABI 与
  回传 SHA-256 一致；
- 同三位强手、三图各重复两轮，共 18 局，战绩 0:18；平均己方 1255.8、
  对手 1830.0、净负分 574.2。相对 PR-06 同条件净负分 699.7，改善 125.5；
- 同此前八名分层对手、三图共 24 局，战绩 2:22、胜率 8.33%；平均己方
  1249.7、对手 2014.0、净负分 764.3。相对 PR-05 的 0:24、净负分 952.2，
  改善 187.9；地图 2 仍最弱，平均净负分 990.9；
- 结论：回放分配指标、强手矩阵和分层矩阵均达到保留门槛。保留 PR-07，远端
  仅创建 Draft PR #7；未合并远端 PR，暂不提交模拟赛。

## PR-08 `stack/08-adaptive-region-commitment`

基础：PR-07 实战门禁后的已验收候选。

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `BENCHMARK.md`

边界：

- 只增强快照的在线区域承诺：使用单位面积生成、采集、剩余、`enter/leave`、
  occupants、快照年龄与当前动态信息陈旧度形成自适应收益密度；
- 区域信号同时影响路径束的中间进展和最终端点，并使用有界滞回避免每次快照
  在相近区域间振荡；最终联合复评的净金币、损失与可见金币优先级不变；
- 不能固定偏爱中央区，不能按地图或对手特判；同样统计移到任意外围区域时
  策略方向必须随之移动；
- 不改 `k` 规则、视野购买、敌方时序、风险权重、状态重置或 ABI。

验收：

- 单测覆盖单位面积归一、流入/流出与拥挤折扣、快照老化、外围热区对称性、
  滞回稳定性、当前高价值金币覆盖区域信号；
- release 双遍 fuzz、完整 sanitizer、ABI、大小和性能门槛通过；
- 真实回放要求中央/最高收益区域驻留与拾取效率至少一项提升，等待率不显著
  恶化；同一九局强手矩阵仅在平均净负分或胜率改善时保留，否则回滚。

## PR-08 实战门禁（提交 `546a335`）

- 主线程核对独立 worktree、分支、父提交、完整 diff 与文件范围；仅修改
  `player.cpp`、`tests/test_player.cpp` 和 `BENCHMARK.md`，无越界修改；
- 42 局、21,000 回合日志回放全部合法，视野购买逐回合不变；聚焦 4,500
  回合中规划改变 14.69%，`k` 改变 1.89%，`order` 与 `vp` 均未改变；
- 回放中央终点占比由 45.73% 微升至 45.96%，但按新密度公式的最高收益区
  终点占比由 28.76% 降至 28.54%，区域直接指标并未形成强改善；
- 严格构建、全部单测、release 10,000 输入双遍 fuzz 与完整 ASAN+UBSAN
  均通过；主线程本机平均 0.905 ms、P99 1.992 ms；
- Linux GCC 14.3.1 平均 1.186 ms、P99 1.815 ms，ELF 33,888 字节，ABI 与
  回传 SHA-256 一致；
- 同三位强手、三图各重复两轮，共 18 局，战绩 0:18；平均己方 1403.1、
  对手 1888.6、净负分 485.4。相对 PR-07 同条件净负分 574.2，改善 88.7；
- 对局日志中每局拾取由 1767.2 升至 1851.2、烧毁金币由 547.7 降至 506.5；
  两轮净负分都优于各自 PR-07 样本，但最高收益区驻留下降且仍无强手胜局；
- 结论：满足预设净负分改善门槛，作为有界区域层保留；远端仅创建 Draft PR
  #8，未合并远端 PR，后续层继续保留独立回滚门禁。

## PR-09 `stack/09-opponent-risk-calibration`

基础：PR-08 实战门禁后的已验收候选。

文件所有权：

- `player.cpp`
- `tests/test_player.cpp`
- `BENCHMARK.md`

边界：

- 只校准可见敌方的竞争、端点占用与先后手混合风险；使用跨回合可见位置的
  无身份最小匹配、观测年龄和实际争夺结果形成有界在线置信度；
- 当前敌格硬碰撞安全约束、最坏场景合法性和敌方记忆衰减必须保留；在线证据
  不足时回到既有保守混合，不允许乐观地忽略可达敌人；
- 不改束宽、`k`、视野、区域统计、炸弹/NPC 规则、状态重置或 ABI；不使用
  对手身份、榜单、固定先后手或联网信息。

验收：

- 单测覆盖连续可见敌人匹配、交叉时的无身份处理、观测缺失回退、置信度上下
  界、硬碰撞不被软化、旧记忆衰减和跨局清零；
- release 双遍 fuzz、完整 sanitizer、ABI、大小和性能门槛通过；
- 4,500 回合回放须保持全部合法并降低不必要避让或提升可见金币争夺；同一九局
  强手矩阵仅在平均净负分或胜率改善时保留，否则回滚。

## PR-09 实战门禁（实验提交 `9ac242b`，已回滚）

- Luna 在独立 worktree 完成匿名敌方最小匹配、歧义回退、移动/对手净金币
  正差分证据、有界风险与先后手混合；主线程核对 base、完整 diff、clean 状态
  和三文件范围，未发现越界，且未 push、未创建 PR；
- 严格构建、全部单测、release 10,000 输入双遍 fuzz 与完整 ASAN+UBSAN
  均通过；主线程本机平均 0.888 ms、P99 1.810 ms；
- Linux GCC 14.3.1 平均 1.262 ms、P99 1.788 ms，ELF 37,984 字节，ABI 与
  回传 SHA-256 一致；
- 4,500 回合强手日志回放全部合法，视野不变；仅 11 回合（0.24%）改变规划。
  进入当前敌格且在敌方先动场景多获金币的代理回合只从 140 增到 141，收益
  信号过弱，不足以抵消 506 行持久状态复杂度；
- 同三位强手、三图九局战绩 0:9，平均己方 1303.8、对手 1852.2、净负分
  548.4；PR-08 对应首轮净负分 460.3、两轮均值 485.4，PR-09 未改善胜率或
  净负分；
- 结论：失败于预设实战门槛，整层回滚。实验分支与提交仅保留在本地审计，
  不合入主栈、不 push、不创建 PR；PR-10 继续以已验收 PR-08 为基础。

## PR-10 `stack/10-submission-candidate`

基础：PR-09 门禁后由所有已验收、未回滚层组成的冠军候选。

文件所有权：

- `player.cpp`（只允许最终硬化，不加入新的策略启发式）
- `tests/**`
- `Makefile`
- `BENCHMARK.md`
- `README.md`
- `STRATEGY.md`
- `PR_STACK.md`

边界：

- 不再引入新的评分信号；只处理已发现的合法性、溢出、跨局污染、确定性、
  构建可复现性和文档一致性问题；
- 固化官方 Linux 构建命令、ABI/体积/SHA-256 证据与最终候选来源；
- 由主线程比较各层同条件实战结果，选择已验收候选，不把被回滚实验重新混入。

验收：

- 从干净 worktree 完整运行严格构建、全部单测、release 10,000 输入双遍 fuzz、
  ASAN+UBSAN 全量测试、真实日志回放与性能基准；
- 官方 Linux GCC 14.3.1 干净复建，下载产物哈希一致且导出 `moveDecision`；
- 至少重复同三位强手三图九局门禁；若方差使冠军判断不清，再追加同条件重复局，
  以平台最终净金币、胜率和延迟共同决定；
- 所有 Draft PR 的 base/head/commit 与依赖链一致，远端不自动合并；
- 主线程确认最终候选后才提交模拟赛，并保存游戏 ID、结果与日志作为最终证据。

### PR-10 候选固化状态

- 精确来源为已验收 PR-08 冠军栈；PR-09 的 `9ac242b` 仅留在本地实验分支，
  没有合入、push 或创建 PR；PR-10 不含其在线风险状态与评分。
- 审计确认一个可复现的硬化问题：越界/重叠己方单位输入会先写持久状态、后由
  模型返回兜底。PR-10 将单位布局验证前移，非法输入现在固定全停且状态字节
  不变；固定种子合法输入 fuzz checksum 与 PR-08 完全一致。
- 构建入口统一为 `make final-check`，覆盖 clean 严格共享库、全部单测、
  benchmark、release 10,000 输入双遍 fuzz、完整 ASAN+UBSAN、ABI 与 16 MiB
  大小门禁。
- 当前远端 PR #1--#8 均为开放 Draft，依赖关系依次为
  `main -> PR01 -> PR02 -> ... -> PR08`，没有任何远端合并；PR-09 没有远端 PR。
  PR-10 在 Luna 阶段只保留本地提交，等待主线程真实 diff 与复测审核。

### PR-10 主线程最终验收

- 主线程核对独立 worktree、分支、精确父提交、merge-base、clean 状态、完整
  diff 和七个授权文件，确认没有混入 PR-09 或范围外修改；Luna 提交为
  `cd20db6`，随后才推送并创建远端 Draft PR #9，base 为 PR-08，未合并远端 PR。
- PR-10 分支与最终合并后的全新 detached worktree 均通过 `make final-check`；
  最终本机平均 0.772 ms、P99 1.183 ms，release 与 sanitizer fuzz checksum
  都为 `1375986178542659111`。
- 官方 Linux GCC 14.3.1 干净复建平均 1.038 ms、P99 1.234 ms，ELF 33,960
  字节，只导出 `moveDecision`；回传 SHA-256 与服务器一致。
- 42 局、21,000 回合回放全部合法，PR-10 与 PR-08 的 `actions/k/order/vp`
  零差异，证明入口硬化没有改变合法输入策略。
- 强手复赛 game ID `282883`--`282891` 共 9 局，0:9，平均己方 1305.3、
  对手 1923.7、净负分 618.3；合法策略与 PR-08 完全相同，因此保留安全修复。
- 分层对手矩阵 game ID `282941`--`282960`（平台序号中有空缺）共 18 局，
  选择约第 10/20/40/60/79/99 名并覆盖三图，战绩 4:14、样本胜率 22.22%；
  地图 1/2/3 分别为 3:3、1:5、0:6，日志均已保存用于后续优化。
- 主线程确认最终候选后已向开放的模拟赛 stage 5 提交 Linux ELF，接口返回成功；
  提交后平台尚未生成模拟赛对局，因此当前没有模拟赛 game ID 或胜率可报告。

## PR-11 `stack/11-latency-evidence`

基础：PR-10 最终验收提交 `b2610302efd0009ec1ce6f63cf57b391432b8dbb`。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr11-latency-evidence`。

分支：`codex/pr-11-latency-evidence`。

文件所有权仅限 `tests/benchmark_player.cpp`、`Makefile`、`BENCHMARK.md` 和
`PR_STACK.md`；不修改 `player.cpp`、`game_api.h`、其他测试或策略文件，不基于
也不混入 PR-09 实验。

边界：把原 128 样本粗基准升级为带显式 warmup/cold-start 的 P50/P90/P95/P99/max
分布，按 kind 与早/中/晚代表回合分桶；在 benchmark translation unit 中只读地
测量输入观察、模型构建、双角色路径束、联合候选复评和视野后处理；输出稳定
checksum 和一行机器可读摘要。PR-11 不做性能/策略优化，不提交平台，不创建或
合并远端 PR。

主线程新发现：最终 27 局、13,500 回合日志中，己方整局 P90 约 1.12--1.37 ms，
对手约 0.00019--0.0239 ms；己方为 `0/13,500` 先手。先后手与 P90 低值存在强
关联，但日志以纳秒计时且混有地图、对手、输入和调度差异，当前只记录关联，
待平台控制变量 A/B 验证，不夸大为因果结论。

### PR-11 Luna 结果（待主线程审核）

- `make clean && make && make test`、`make benchmark`、重复 benchmark、`git diff --check`
  均应独立复跑；最终必须 `make clean`。
- 基准默认每早/中/晚桶 384 个稳态样本、64 个 warmup，总计 1,152 个测量样本，
  每种 kind 128 个；每个桶的 cold-start 单独报告。早/中/晚代表回合为 32/220/460。
- 一次原始 macOS release 记录的总分布为：平均 722,511 ns、P50 753,833 ns、
  P90 820,000 ns、P95 839,791 ns、P99 901,792 ns、max 1,483,500 ns；
  checksum `16988285497767996352`，`illegal_outputs=0`，`hot_mismatches=0`。
- 立即重复运行 checksum 不变；总平均 722,511/723,379 ns、P90 820,000/822,083 ns、
  P99 901,792/941,417 ns，作为本机调度噪声证据。热点早期桶 P90 约为观察 417 ns、
  模型 194,125 ns、路径束 213,667 ns、联合复评 408,167 ns、视野后处理 42 ns；
  该分解用于定位关联，不构成严格因果分解。
- PR-12 行为等价门槛：相同输入族/平台下 P90 至少降低 35%；若仍未跨过对手阈值，
  PR-13 才做有界策略简化。PR-11 不改变输出。

## 全栈串行与回滚协议

- PR-06 至 PR-10 都修改 `player.cpp`，因此严格串行；当前层实战门禁完成后才创建
  Draft PR 或回滚，并启动下一层 Luna worktree。
- 每个实现层使用新的独立 Luna 线程与独立 worktree；主线程提供确定的基础提交、
  文件所有权、边界和验收命令。Luna 只能提交本地分支，不能 push 或创建 PR。
- 主线程必须检查真实 worktree、branch、HEAD、merge-base、`git status`、完整 diff
  与越界文件，并独立重跑本地、Linux、日志回放和实战门禁。
- 某层失败只回滚该层，不推翻之前已验收层；失败原因、测试证据和残余风险仍写入
  本文。全部预定层完成或被明确回滚后，才执行 PR-10 的最终回归与模拟赛提交。

## 主线程审核门禁

每层 Luna 完成后，主线程必须：

1. 检查真实 worktree 路径、branch、HEAD、`git status`；
2. 对比该层基础分支的完整 `git diff --stat` 与 `git diff`；
3. 检查越界文件修改；
4. 独立复跑构建、测试、静态警告与必要基准；
5. 有问题时将具体要求退回原线程修正；
6. 审核通过才进入下一层；
7. 未经主线程审核不创建或合并 PR。

## PR-12 `codex/pr-12-equivalent-speed`

基础：PR-11 合入后的精确提交
`15b8b1489d92bf636a38a605b0517c4aa2daf43a`；不基于或混入 PR-09。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr12-equivalent-speed`。

文件所有权仅限 `player.cpp`、`BENCHMARK.md`、`PR_STACK.md` 和必要的
`tests/test_player.cpp` 等价性/边界测试；本次未修改测试文件、Makefile、
`game_api.h` 或其他策略文件。Luna 未 push、创建或合并远端 PR，也未提交平台。

边界：只做合法输入行为等价的 P90 性能优化，不改变 `PATH_BEAM_WIDTH`、
`PATH_DIVERSE_ENDPOINTS`、候选集合、评分、tie-break、敌方时序混合、视野、
区域、经济或重置规则。具体优化为纯几何缓存、精确有界邻域循环、row-major
金币位置索引和风险条件已证明为空时的专用执行路径；没有新增策略信号。

主线程审核证据：

- 实际 worktree、分支和基础提交正确；完整 diff 仅含授权的 `player.cpp`、
  `BENCHMARK.md`、`PR_STACK.md`，`git diff --check` 通过。
- 主线程独立重跑 PR-11 三次总 P90 为
  `808625/802125/809625 ns`，PR-12 三次总 P90 为
  `509125/507667/511625 ns`，另一次 `make final-check` 总 P90 为
  `501958 ns`；两组三次中位数分别为 `808625 ns` 和 `509125 ns`，
  降幅为 `37.0382%`，超过 35% 门槛。三次 checksum 均为
  `16988285497767996352`，且 `illegal_outputs=0`、`hot_mismatches=0`。
- release fuzz checksum `1375986178542659111` 保持不变；完整
  `make final-check`（严格构建、单测、benchmark、release 双遍 fuzz、
  ASAN+UBSAN、ABI/大小）通过。
- 主线程将 PR-11 基线共享库与候选共享库放入同一确定性比较器，独立重跑
  100 局、每局 80 回合共 8,000 个输入，`GameOutput` 逐字节完全一致；这覆盖
  可见/迷雾、金币/炸弹、敌方/NPC、快照和持久多回合状态。
- 主线程随后在赛事服务器 GCC 14.3.1 环境中独立复核：PR-11 三次 P90 为
  `1266549/1254778/1259428 ns`，PR-12 三次 P90 为
  `871733/867143/869723 ns`；两组三次中位数为 `1259428 ns` 和 `869723 ns`，
  服务器降幅为 `30.9430%`，未达到 35% 目标。六次 checksum 均为
  `16988285497767996352`，且 `illegal_outputs=0`、`hot_mismatches=0`。
- 服务器 PR-12 中位数 `869723 ns` 仍远高于已观测对手 P90
  `0.00019--0.02392 ms`（`190--23920 ns`）。因此 PR-12 仅作为行为等价提速
  基础，不作为最终参赛候选；该服务器结果明确触发 PR-13 有界策略简化。主线程
  已清理服务器临时目录并退出会话。
- 未修改 `tests/test_player.cpp`：现有单测已覆盖相应边界，新增的共享库随机
  等价回放作为临时审核证据，不改变仓库测试口径。

残余风险：纯几何 `g_geometry_cache` 是进程内惰性初始化的只读缓存，会跨调用、跨局
复用，但只保存与局面无关的几何数据，不包含任何局面或策略状态；它与原有全局
`g_state` 都假定入口串行。若赛事宿主并发调用 `moveDecision`，缓存初始化和原有
持久状态都可能发生数据竞争；PR-12 未引入线程安全机制，也未增加局面跨局污染。
平台真实先后手/地图分布仍可能与本地 benchmark 不同，需由主线程按既有平台门禁
复核；PR-12 本身不提交新的实战策略。

## PR-13 `codex/pr-13-ultrafast-planner`（待主线程审核）

基础：PR-12 主线程验收合入提交
`47b58fbdd80b6dfec3f2108311d730110fbaf41e`。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr13-ultrafast-planner`。

文件所有权仅限 `player.cpp`、`tests/test_player.cpp`、`tests/benchmark_player.cpp`、
`Makefile`、`BENCHMARK.md` 和 `PR_STACK.md`；不得修改 `game_api.h` 或其他文件，
不得连接赛事服务器，不得 push、创建或合并远端 PR。

设计边界：新增严格 `GOLDRUSH_FAST_PLANNER=0/1` 编译开关，默认 `0` 保留 PR-12
完整规划器作为回滚路径；`1` 走不构建 Model/路径束/联合候选的固定小数组直连规划器。
直连规划器让两个角色独立选择金币/探索目标，不做事前目标去重；目标估值按到达
Manhattan 距离后的余步，以固定离开/返回两步一访，至多重复应用 `pickup_amount`
并递减剩余量。随后枚举 7 个分割点与 2 个执行顺序，每个候选最多 6 步，固定评分和
tie-break；已知墙、炸弹、可见敌人、三个
以上 NPC、队友占位均不得主动进入，无目标仍必须产生确定性探索动作。保留单一
`moveDecision` ABI、原视野购买/预算与跨局重置语义。

主线程审核门禁：

- 检查真实 worktree、branch、HEAD、精确基础提交、merge-base、clean 状态、完整 diff
  和越界文件；
- 独立运行 `git diff --check`、默认 `make final-check`、`make fast-final-check`；
- fast `make fast-benchmark` 使用同一 `384/64` 口径连续三次，三次总 P90 均不得超过
  12,000 ns、P99 均不得超过 20,000 ns，且 checksum 稳定、illegal/hot mismatch 为零；
- 复核 fast 单测、双遍 10,000 输入 fuzz、ASAN+UBSAN、默认宏 0 回归和 ABI；
- fast 公共入口测试直接追踪墙/炸弹/敌人/3+ NPC/队友五类风险，验证实际金币拾取
  严格超过近处 6 金小堆上限，
  并覆盖 actor0 不可达而 actor1 可达同一金币；
- 在主线程服务器/平台 A/B 中仅作为实验候选；不设为默认、不宣称总胜率提升；如实战
  收益或安全性不足，仅回滚 PR-13，不影响 PR-12 回滚路径。

Luna 本地修正结果：分支 `codex/pr-13-ultrafast-planner`，父提交为
`b2a67cd5b302b4596bcf505c1aaee3972c3c3dfc`，实际
修改文件为 `player.cpp`、`tests/test_player.cpp`、`tests/benchmark_player.cpp`、
`Makefile`、`BENCHMARK.md`、`PR_STACK.md`，未触及 `game_api.h` 或其他范围外文件。
默认宏 0 与 fast 宏 1 的完整门禁均通过。fast 连续三次原始总摘要为：

```text
run1 avg=3436 p50=3167 p90=5916 p95=6208 p99=6917 max=82792 checksum=14644239313100291992 illegal=0 hot=0
run2 avg=2273 p50=1833 p90=3209 p95=3375 p99=3958 max=33083 checksum=14644239313100291992 illegal=0 hot=0
run3 avg=2285 p50=1833 p90=3250 p95=3458 p99=4250 max=31375 checksum=14644239313100291992 illegal=0 hot=0
```

fast fuzz 双遍 checksum 为 `15318515965758964936`，fast benchmark checksum 为
`14644239313100291992`；
fast 产物大小为 33,968 字节，导出唯一 `moveDecision`。上述是 Luna worktree 证据；
主线程服务器与平台 A/B 结果见下节，PR-13 仍不能作为最终参赛候选。

### PR-13 主线程官方服务器与平台 A/B 结果

官方服务器 GCC 14.3.1 三次 fast SUMMARY：P90 为 `6960/4770/4760 ns`，P99 为
`7860/5620/5590 ns`；三次 checksum 均为 `14644239313100291992`，且
`illegal_outputs=0`、`hot_mismatches=0`。Linux x86-64 ELF 大小为 20,560 字节，
仅导出唯一 `moveDecision`，SHA-256：
`60298a35b46bfa4b3dac821f2deeb3b5cd8dbe9e42219b5a1679170b3e1b9ca1`。

固定同批 6 对手 × 3 地图的 18 局平台 A/B，game ID `295060`--`295077`：

- PR10 基线：`4/18`；PR13 Fast：`3/18`；PR13 Fast 分地图为
  `m1=1/6`、`m2=1/6`、`m3=1/6`；三胜仅来自 `player270/Alpha牛` 的三张地图，
  其余 15 局负。
- 我方平台 P50 为 `4340--4750 ns`，P90 为 `6000--6430 ns`。
- 9,000 个逐回合样本中，我方 cost 更低 1,524 轮，实际先手 1,529 轮，二者一致
  `8995/9000`；逐回合 cost 几乎精确决定先后手，整局 P90 只是粗代理。
- 对 Alpha 牛三局，我方先手 `446/424/379` 轮并全胜；对 player300，尽管我方 P90
  更低，但对方 P50 为 `1810--2060 ns`，我方先手仅 `91/95/79` 轮并全负；其余
  对手我方先手极少或为 0。

主线程结论：PR13 Fast 是延迟/先手机制证据和可回滚实验路径，不支持总胜率提升，
不设为默认，也不作为最终参赛候选。后续应优化 P50/逐回合 cost，并恢复策略质量后
再进行受控 A/B；默认保留宏 0 的 PR12 完整规划器。

## PR-14 `codex/pr-14-stateless-turbo`（待主线程审核）

基础：PR-13 主线程本地合入提交
`b485e222e8615a39fa12463b64b4721928d684e8`。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr14-stateless-turbo`。

文件所有权仅限 `player.cpp`、`tests/test_player.cpp`、`tests/benchmark_player.cpp`、
`Makefile`、`BENCHMARK.md` 和 `PR_STACK.md`；不得修改 `game_api.h` 或其他文件，
不得连接赛事服务器/平台，不得 push、创建或合并远端 PR。

设计边界：新增严格 `GOLDRUSH_TURBO_PLANNER=0/1`，默认 `0`，并与
`GOLDRUSH_FAST_PLANNER=1` 互斥报错。Turbo=1 时公开 `moveDecision` 直接进入
完全无状态路径：不调用 `observe_input`、`make_model_with_memory`、
`generate_actor_paths`、`evaluate_candidate`、`choose_vision_purchase`，不读写
`g_state`，不堆分配、不计时、不随机、不 IO/网络，`vp=0`。它单次扫描当前输入网格
同时选两个角色的六步内金币目标，排除当前可见 3+ NPC/敌人占据的目标，按有限重复拾金估值决定分割点，使用固定数组和共享
访问日志做一条贪心路线；目标缺失时按输入快照或分散 waypoint 探索。每次移动检查
边界、已知墙/炸弹、可见敌人、3+ NPC 和队友占位，未知雾格允许探索。

主线程审核门禁：

- 检查真实 worktree、branch、HEAD、精确 base/merge-base、clean 状态、完整 diff 和
  越界文件；确认默认宏 0 与现有 fast=1 行为未改变；确认 FAST/TURBO 同时启用会失败；
- 独立运行 `git diff --check`、`make final-check`、`make fast-final-check` 和
  `make turbo-final-check`；Turbo 另运行固定种子 10,000 输入双遍 fuzz、ASAN+UBSAN、
  唯一 `moveDecision` ABI 与 `<16 MiB` 门禁；
- `make turbo-benchmark` 使用相同 `384/64` 输入族连续三次，三次总 P90 均 `<=2000 ns`、
  P99 均 `<=3500 ns`，checksum 稳定，`illegal_outputs=0`、`hot_mismatches=0`；
- `QUALITY_SUMMARY` 必须统计合法率、已知风险违规、即时模拟拾金/移动，并覆盖五类
  风险、远大堆胜过近六金、NPC 阻塞高价值目标时选择安全金币、actor0 封锁时 actor1
  采金和共享目标不重复计收益；专项单测覆盖 snapshot `RegionStat.id` 重排及
  nullptr/越界/重叠单位的合法确定性 fallback；
- 仅在主线程重新审查及服务器/受控平台 A/B 后决定是否进入下一依赖栈；不据本地
  benchmark 或质量语料宣称平台胜率提升，默认宏 0/PR-13 始终可回滚。

Luna 本地实现与证据：分支 `codex/pr-14-stateless-turbo`，HEAD/提交由主线程
审核时核对；修改文件为上述六个授权文件，未触及 `game_api.h` 或范围外文件。
Turbo 质量摘要为：

```text
QUALITY_SUMMARY cases=9 legal=9 known_risk_violations=0 simulated_collected=480 successful_moves=51
```

最终一阶 Turbo 路径在同一 macOS `384/64` benchmark 的三次原始总摘要为：

```text
run1 avg=1041 p50=875 p90=1958 p95=2125 p99=2334 max=2542 checksum=18148319124739633229 illegal=0 hot=0
run2 avg=760 p50=667 p90=1417 p95=1459 p99=1625 max=1709 checksum=18148319124739633229 illegal=0 hot=0
run3 avg=605 p50=541 p90=1125 p95=1208 p99=1333 max=1417 checksum=18148319124739633229 illegal=0 hot=0
```

Turbo fuzz 双遍 checksum 为 `6687440984626009241`。以上为 Luna worktree 的本地证据；
官方服务器构建、产物哈希、P50/逐回合 cost 与对手 A/B 由主线程独立完成。

### PR-14 主线程官方服务器与平台 A/B 验收

官方服务器 GCC 14.3.1 三次 Turbo SUMMARY：

```text
P50=460/490/450 ns
P90=1310/1430/1250 ns
P99=1610/1730/1440 ns
checksum=18148319124739633229
illegal_outputs=0 hot_mismatches=0
```

Linux x86-64 ELF 产物大小为 15,928 字节，仅导出唯一 `moveDecision`，SHA-256 为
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
样本中，我方 cost 更低 5,133 轮，实际先手 5,163 轮，二者一致 `8969/9000`。

先手分解如下：Alpha 牛三局均为 `500/500` 并全胜；player7 三局为 `449/445/457`
并全胜；player123 三局为 `292/246/318`，仅地图3获胜；player300 三局为
`492/484/474` 并全胜；player224 与 player151 几乎全为后手，合计 `0/6`。

结论：在相同固定对手样本中，PR14 Turbo 相对 PR10 与 PR13 Fast 均显示实战收益，达到
PR14 实战验收，作为下一依赖栈的候选基础；但样本仅 18 局，不能外推正式新地图或总体
长期胜率，当前仍默认关闭。主要残余风险是无长期地图记忆、零视野购买、绕墙能力较弱，
以及无法反超约 `0.18--0.28 us` 的极快对手。

## PR-15 `codex/pr-15-visible-window-scan`（主线程审核通过，待发布）

基础：PR-14 Turbo 主线程合入提交
`7d60e244e7a682cc7cb3f7afcf39c8ade88fd926`。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr15-visible-window-scan`。

文件所有权仅限 `player.cpp`、`tests/test_player.cpp`、`tests/benchmark_player.cpp`、
`Makefile`、`BENCHMARK.md` 和 `PR_STACK.md`；不得修改 `game_api.h` 或其他文件，不得
连接赛事服务器/平台、push、创建或合并远端 PR。

### 目标与边界

PR-14 Turbo 在正式 vp=0 宿主输入上始终不购买视野。根据 API 的当前视野约束，
`GameInput.grid` 中的非雾动态格只可能位于两个己方角色半径 2 方形视野的并集。PR-15
将 `turbo_find_targets` 的 17x17 全盘扫描改为两个截断半径 2 矩形的并集扫描：第一个
矩形完整处理，第二个矩形只处理第一矩形外的格子，不引入 289 字节标记数组。目标评分、
行列 tie-break、敌人/3+ NPC 过滤、两个角色共享可见知识和后续所有安全检查不变。

为支持等价验证，目标给定后的 Turbo 规划抽取为 `turbo_plan_from_targets`；生产路径
不保留全盘参考热路径。非法/合成的“视野外仍有可见金币”输入不属于行为等价承诺，
但入口仍返回合法、确定且安全的输出。Turbo benchmark 仅在 Turbo 编译条件下把历史
全盘合成输入归一为合法 vp=0 视野；默认/Fast benchmark 输入与 checksum 不改。

### 主线程审核门禁

- 检查真实 worktree、branch、HEAD、精确 base/merge-base、clean 状态、完整 diff 和
  越界文件；确认默认宏 0、Fast 宏 1 与 Turbo 路由边界未被改变；
- 独立运行 `git diff --check`、默认 `make final-check`、Fast `make fast-final-check`、
  Turbo `make turbo-final-check`；Turbo 另运行固定种子 20,000 条合法 vp=0 输入双遍
  公共输出等价、目标字段参考扫描、ASAN+UBSAN、唯一 `moveDecision` ABI 与体积门禁；
- 同一 `384/64` Turbo benchmark 连续三次，要求每次 P50<=350 ns、P90<=900 ns、
  P99<=1500 ns，checksum 稳定，`illegal_outputs=0`、`hot_mismatches=0`；
- 测试语料覆盖边角、重叠/不重叠视野、金币、NPC、敌人，并如实保留视野外动态格限制。

### Luna 本地实现与证据

分支、HEAD/提交由主线程审核时核对；修改文件仅为上述六个授权文件。Turbo 单测质量
摘要为：

```text
QUALITY_SUMMARY cases=9 legal=9 known_risk_violations=0 simulated_collected=488 successful_moves=51
TURBO_WINDOW_EQUIV inputs=20000 passes=2 checksum=15345505160056744096
```

同一 macOS `384/64` Turbo benchmark 连续三次原始摘要如下；三次满足本栈门禁：

```text
run1 SUMMARY samples=1152 avg_ns=249 p50_ns=250 p90_ns=375 p95_ns=458 p99_ns=542 max_ns=667
run1 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY samples=1152 avg_ns=225 p50_ns=208 p90_ns=375 p95_ns=417 p99_ns=500 max_ns=625
run2 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY samples=1152 avg_ns=200 p50_ns=167 p90_ns=333 p95_ns=375 p99_ns=459 max_ns=584
run3 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
```

### 主线程独立验收与平台结果

主线程在真实 worktree 复核 branch、HEAD、merge-base、完整 diff、越界文件和 clean 状态；
`git diff --check` 通过。默认 `make final-check`、Fast `make fast-final-check`、Turbo
`make turbo-final-check` 均通过；Turbo 20,000 条合法 vp=0 等价测试为：

```text
TURBO_WINDOW_EQUIV inputs=20000 passes=2 checksum=15345505160056744096
```

主线程本地同一 `384/64` Turbo benchmark 三次原始结果为：

```text
run1 SUMMARY avg_ns=169 p50_ns=166 p90_ns=250 p95_ns=292 p99_ns=375 max_ns=2333
run1 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run2 SUMMARY avg_ns=157 p50_ns=166 p90_ns=250 p95_ns=292 p99_ns=334 max_ns=417
run2 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
run3 SUMMARY avg_ns=160 p50_ns=125 p90_ns=250 p95_ns=292 p99_ns=334 max_ns=459
run3 checksum=8828971852757025577 illegal_outputs=0 hot_mismatches=0
```

官方服务器 GCC 14.3.1 三次 Turbo 结果为：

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

固定矩阵使用 game `299246-299254`、`299256-299264`；`299255` 不属于本栈。PR15
胜负为 `9/18`，地图 1/2/3 分别为 `3/6、3/6、3/6`，按对手为：

```text
player270: 3/3
player7:   3/3
player123: 3/3
player224: 0/3
player151: 0/3
player300: 0/3
```

9,000 回合聚合：我方 P50/P90 为 `990/1340 ns`，对手为 `950/7670 ns`；我方 cost
更低 `4243` 轮、实际先手 `4286` 轮，cost/order 一致 `8957/9000`。逐局证据中，
慢于我方的三组为 `9/9`，快于我方的三组为 `0/9`，支持逐回合 cost 决定先后手；整局
P90 仅作为代理指标。

PR14 对照为 `10/18`，但 PR15 在合法 vp=0 输入上已通过逐输入严格等价验证，因此
本批 `9/18` 不能判定策略质量退化。平台上 PR15 我方约为 `0.88--1.14 us` P50、
`1.16--1.44 us` P90，虽略快于 PR14，仍抢不过 player224/151 以及多数 player300
回合，说明平台存在 benchmark 未反映的固定/调用开销。真实地图随机性与局间样本仍是
残余风险。

PR15 已发布远端 Draft PR #14，远端未合并；PR17 仍待主线程发布。

## PR-17 `codex/pr-17-sim-release`（模拟赛发布冻结）

基础：PR-15 主线程验收合入提交 `ea1821485bddf3cf69ce8593a03785de905e6a4f`。

Luna 独立 worktree：`/Users/wuchenjie/.codex/worktrees/pr17-sim-release`；文件所有权
仅限 `player.cpp`、`Makefile`、`README.md`、`STRATEGY.md`、`BENCHMARK.md`、
`PR_STACK.md`。不得修改 `game_api.h`、`tests/**`，不得连接平台、push、创建或合并
PR。PR-16 热路径实验已拒绝，不得带入本栈。

### 发布边界

- 普通 `make`/`make final-check` 的 `player.so` 默认是 PR-15 Turbo：
  `GOLDRUSH_TURBO_PLANNER=1`、`GOLDRUSH_FAST_PLANNER=0`；Turbo 保持 `vp=0`、无
  持久状态、既有动作/安全/评分/常量/输出不变。
- `turbo-*` 显式传 Turbo=1/Fast=0；`fast-*` 显式传 Turbo=0/Fast=1；新增
  `legacy-*` 显式传 Turbo=0/Fast=0。唯一 `moveDecision` 与 16 MiB 门禁继续有效。
- `macro-check` 验证默认、显式 Turbo、legacy、Fast 成功，Fast+Turbo 冲突及非法宏
  值失败；`default-turbo-equivalence` 验证普通 `player.so` 与无宏/显式 Turbo 产物
  checksum 完全一致。

### 冻结证据与验收

PR-15 已验收固定平台矩阵为 6 对手×3 地图、共 18 局，战绩 `9/18`；9,000 回合
`cost/order` 一致 `8957/9000`。该证据用于冻结版本说明，不构成新胜率证据；默认
Turbo 是发布决策。主线程必须重新检查真实 worktree、base/merge-base、clean、完整
diff、越界文件和 `git diff --check`，并运行 `make final-check`、`make turbo-final-check`、
`make fast-final-check`、`make legacy-final-check`（时间不足时至少前三者并补充 legacy
严格编译/单测/fuzz/sanitizer 证据）。
