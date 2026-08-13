# GoldRush 2.0 最终候选

本仓库的提交候选是 `player.cpp`，入口为：

```cpp
extern "C" GameOutput moveDecision(const GameInput* input);
```

当前冠军候选由已验收 PR-01 至 PR-08 组成。PR-09 的在线对手风险实验未通过
实战门禁，已整层回滚，不在当前源码中。PR-10 只做提交硬化，不增加策略评分
信号。远端 PR #1--#9 均为开放 Draft，保持依赖链但尚未合并。

## 构建与验证

本地完整提交前验证：

```sh
make final-check
```

它会从清理状态依次执行严格共享库构建、全部单测、128 样本 benchmark、固定
种子 10,000 输入双遍 release fuzz、ASAN+UBSAN 全量单测/fuzz，以及最终
`moveDecision` ABI 与 16 MiB 大小上限检查。单独目标包括：

```sh
make strict-build
make check
make benchmark
make fuzz
make sanitize
make artifact-check
make clean
```

官方 Linux GCC 14.3.1 验证所用构建命令为：

```sh
g++ -std=c++17 -O2 -march=native -fPIC -Wall -Wextra -Werror \
  -shared -o player.so player.cpp
```

提交物只有生成的 `player.so`，不得把测试可执行文件、日志、凭据或其他本地
产物加入仓库。产物必须导出 `moveDecision` 且小于 16 MiB。

## 当前证据

- PR-08 在 42 局、21,000 回合真实日志回放中输出全部合法；聚焦强手日志的
  4,500 回合里，视野购买逐回合不变。
- 同三位强手、三张地图、两轮共 18 局，PR-08 为 0:18，平均己方 1403.1、
  对手 1888.6、净负分 485.4；虽然仍无胜局，但比 PR-07 同条件改善 88.7。
- PR-08 的 Linux GCC 14.3.1 复建平均 1.186 ms、P99 1.815 ms，ELF
  33,888 字节，并已核对导出符号与下载产物 SHA-256 一致。
- PR-09 九局净负分恶化到 548.4，因此没有混入最终候选。
- PR-10 合法输入与 PR-08 在 42 局、21,000 回合回放中逐字段完全一致，且
  全部输出合法；最终干净 worktree 的单测、release fuzz 和 ASAN+UBSAN 均通过。
- PR-10 官方 Linux GCC 14.3.1 复建平均 1.038 ms、P99 1.234 ms，ELF
  33,960 字节，唯一导出入口与回传 SHA-256 均已核对。
- 分层公测矩阵选择约第 10/20/40/60/79/99 名并覆盖三图，共 4 胜 14 负，
  样本胜率 22.22%；地图 1/2/3 分别为 3:3、1:5、0:6。

主线程已向当前开放的模拟赛阶段提交该最终 Linux 候选；提交成功后平台尚未
生成模拟赛对局。本文不存放任何账号、口令、token 或服务器信息。

## 接口合法性

- `actions[0..5]` 每项属于 `[0,4]`；
- `k` 属于 `[0,6]`，`order` 属于 `{0,1}`，`vp` 属于 `{0,1,2}`；
- 空指针、越界或重叠的己方单位布局返回固定全停兜底，且不污染跨回合状态；
- 每局在 `round==0`、轮数回退或其他可靠新局信号处清空持久状态。

完整规则假设、策略解释、性能记录和逐层门禁分别见 `STRATEGY.md`、
`BENCHMARK.md` 与 `PR_STACK.md`。
