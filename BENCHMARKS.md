# CatChess V3.1-pro 评测与构建基准记录

## 1. 构建可追溯信息

- 源码仓库 `catchess-go` 构建 commit：`82ecee073a7639994353245422ea4fe697627771`（工作树干净：`True`）
- 源文件 `cpp/v5_shared.cpp`，权重头 `sparse_tree_v3pro32x460_weights.h`（SHA256 `a35a485a0aacab1663cac7f8b85679742b5a7545704f123ae9565132a7c3bad8`）
- 编译器：`g++.exe (GCC) 16.2.0`
- 编译耗时：19.93 秒
- 额外宏：`V31_VOTE_FIX2`、`V31_PLAN_ROOT_REORDER`；默认开启 `V31_PLAN` / `V31_PLAN_STATS`
- `ENGINE_BUILD_ID`：`CatChess-V3.1-pro`（因此 UCI `id name CatChess-V3.1-pro`）
- 完整解析后的编译宏列表见 `CatChess-V3.1-pro.exe.manifest.json` 中 `definesResolved` 字段
- 产物 SHA-256：`6e1c8693fe64a596934207ecb9190d23f939057194b2094e2682210513f0210c`（大小 21,806,080 B）

## 2. 硬件与测试纪律

- 机器：4 物理核 / 8 逻辑核，16 GB 内存。
- 限时对局测试统一使用 `--jobs 1`、双方 `--threads 2`（共 4 个搜索线程在 4 物理核上运行），并在对局期间不并行编译或训练。`match_timed.py` 自动拒绝超订并写入 `"ratingValid": true`、`"jobs": 1`、`oversubscribed: false` 以及双方二进制完整 SHA256。
- 裁判规则：使用修复后的 `scripts/match_timed.py`（与 `xq_board.py`/`xq_rules.py` 统一几何），内嵌合法性校验（非法着法判负）、每步看门狗超时判负、`isready` 位置栅栏同步以及统一的单方长将/长捉循环裁决。
- 本发布版全部 7 场验证对局（168 局）中，`illegal_move`、`timeout`、`engine_error`、`position_desync` 次数均为 **0**。

## 3. 标准回归明细（verify_strict.json）

- `perft3 = 79666`，`perft4 = 3290240`
- 一步杀 `mateHit = 25/25`
- 确定性战术（1T `go nodes 50000`，每题前 `ucinewgame` 隔离 TT 与在线修正表）：`pikaAvoid = 46/61`，`pikaExactBest = 15/61`，`pikaAvoidStrict = 36/61`
- 静态一致性：`{'positions': 87, 'maxAbsCp': 0}`
- 峰值内存：`299.76` MiB
- 对比参考：V3-pro 发布版在同一 1T 50k 节点口径下测得 `pikaAvoid = 49/61`、`pikaAvoidStrict = 39/61`、`pikaExactBest = 27/61`。

## 4. 干净对局完整汇总（100ms/步，2 线程，jobs=1）

开局快照文件：`match/openings_clean_setA_snapshot12.json`（SHA 记录于每场 JSON）、`match/openings_clean_setB_snapshot12.json`。

| 标签 | 开局集 | B 胜/和/负 | B 得分率 | 配对 bootstrap 95% CI | 终止原因分布 |
|---|---|---:|---:|---|---|
| `s1_mclean_vs_cyc` | `openings_clean_setA_snapshot12.json` | 11/8/5 | 62.5% | [0.5, 0.75] | `{"threefold": 2, "plycap": 6, "mate/stalemate": 16}` |
| `s1_mclean_vs_planro` | `openings_clean_setA_snapshot12.json` | 5/12/7 | 45.83% | [0.3542, 0.5833] | `{"mate/stalemate": 10, "plycap": 9, "threefold": 3, "perpetual_check": 2}` |
| `s1_v3pro_vs_mclean` | `openings_clean_setA_snapshot12.json` | 7/8/9 | 45.83% | [0.2917, 0.625] | `{"mate/stalemate": 15, "plycap": 5, "perpetual_check": 1, "threefold": 3}` |
| `setA_v3pro_vs_fix_vote2_r` | `openings_clean_setA_snapshot12.json` | 9/9/6 | 56.25% | [0.375, 0.75] | `{"threefold": 3, "mate/stalemate": 14, "plycap": 6, "perpetual_chase": 1}` |
| `setA_v3pro_vs_old_votefix_newref` | `openings_clean_setA_snapshot12.json` | 4/11/9 | 39.58% | [0.25, 0.5417] | `{"plycap": 7, "mate/stalemate": 12, "threefold": 4, "perpetual_chase": 1}` |
| `setB_v3pro_vs_fix2_cyc` | `openings_clean_setB_snapshot12.json` | 6/6/12 | 37.5% | [0.25, 0.5] | `{"mate/stalemate": 17, "perpetual_check": 1, "plycap": 4, "threefold": 2}` |
| `setB_v3pro_vs_mclean_cyc` | `openings_clean_setB_snapshot12.json` | 7/8/9 | 45.83% | [0.2917, 0.6042] | `{"threefold": 3, "mate/stalemate": 16, "plycap": 5}` |

## 5. 复现对局命令示例

```powershell
python scripts\match_timed.py `
  --a <V3-pro发布版.exe> --b .\CatChess-V3.1-pro.exe `
  --openings .\match\openings_clean_setA_snapshot12.json `
  --movetime 100 --jobs 1 `
  --a-args "--threads 2" --b-args "--threads 2" `
  --tag reproduce_v31_vs_v3pro --out reproduce.json
```
