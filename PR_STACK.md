# GoldRush 2.0 PR Stack

本文件记录从示例策略到可提交 C++ 基线策略的串行实现栈。当前项目没有远端仓库，因此本轮先形成可审查、可回滚的本地 stacked branches/commits；不伪造远端 PR。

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

## 主线程审核门禁

每层 Luna 完成后，主线程必须：

1. 检查真实 worktree 路径、branch、HEAD、`git status`；
2. 对比该层基础分支的完整 `git diff --stat` 与 `git diff`；
3. 检查越界文件修改；
4. 独立复跑构建、测试、静态警告与必要基准；
5. 有问题时将具体要求退回原线程修正；
6. 审核通过才进入下一层；
7. 未经主线程审核不创建或合并 PR。
