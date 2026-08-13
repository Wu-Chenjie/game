# PR-03 性能与验证记录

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

以下为 `tests/benchmark_player 64` 的本地记录；该程序分别混合典型、随机高动态、
双敌人高动态输入，并报告平均值、P90、P99、最大值及 checksum：

```text
samples=64 avg_ms=7.64129 p90_ms=9.74017 p99_ms=10.0027 max_ms=15.3649
kind0_avg_ms=6.16725
kind1_avg_ms=7.13341
kind2_avg_ms=9.69341
```

硬规则动作、分割点、执行顺序仍按完整枚举语义评估；唯一合并的是严格重复的
`k=0/6` `order` 候选。
